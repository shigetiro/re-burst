// SPDX-License-Identifier: GPL-3.0-or-later
// Pioneer 2's set rows as the game's readers take them on the host (step 16b's E3, preburst_set_rows). The disc's set
// files hold rows at the console's stride, each ending in a 4-byte slot for its object's or enemy's pointer
// (FloorObjectSetRow 0x44, EnemySetRecord 0x48), which the host's rows widen to 0x48 and 0x50. Each layout's object
// and enemy files from gsl_set_object.gsl and gsl_set_enemy.gsl, as a quest's set records (QuestDatRecord) hold them,
// are read by the game's quest package readers, TLobby::handle_msg_type1 and handle_msg_type2, which step them into
// host rows, swap and number them, and keep them in ARAM by floor; arrive_floor_population reads them back as the
// floor's live rows. The counts are the console's, and each row is the console's fields with the game's numbering,
// flags 0 and its pointer NULL. Each room's decoration rows (the root map_*d.dat files) are stepped as
// load_map_decoration_rows steps them, then swapped, with the console's fields. One case is not a whole number of host
// rows (map_city00_00o.dat); one is a whole number of host rows that are not the file's (map_city00_00e.dat). Skipped
// (77) without the disc.
#include "types.h"
#include "pso/map/FloorMapSelection.h"
#include "pso/map/FloorPopulation.h"
#include "pso/map/FloorWaveEvents.h"
#include "pso/map/MapSetData.h"
#include "pso/map/TSetManager.h"
#include "pso/network/TLobby.h"
#include "pso/quest/QuestFloorDesignation.h"
#include "pso/system/memory.h"
#include "pso/system/scene/TScene.h"
#include <dolphin/ar.h>
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <dolphin/os/OSArena.h>

#include "disc_image.hpp"
#include "preburst_import.hpp"
#include "preburst_seam.h"

#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/os.h>
#include <sonar/sonar.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// The quest's set records the package readers walk (QuestFloorDesignation.cpp:26).
extern u8* quest_dat_buffer;

namespace {

using preburst_import::Order;

int failures = 0;
std::string where;

void fail(const std::string& what) {
    ++failures;
    std::printf("preburst_set_rows: %s: %s\n", where.c_str(), what.c_str());
}

// The fields of each row, before its pointer, and the console's strides.
constexpr size_t object_fields = offsetof(FloorObjectSetRow, placement) + sizeof(ObjectSetData);
constexpr size_t enemy_fields = offsetof(EnemySetRecord, placement) + sizeof(EnemyPlacement);
constexpr size_t console_object_row = 0x44;
constexpr size_t console_enemy_row = 0x48;
static_assert(object_fields + 4 == console_object_row, "FloorObjectSetRow's fields are not the console's");
static_assert(enemy_fields + 4 == console_enemy_row, "EnemySetRecord's fields are not the console's");
static_assert(sizeof(FloorObjectSetRow) == 0x48 && sizeof(EnemySetRecord) == 0x50, "the host's rows changed");

struct Totals {
    size_t layouts = 0;
    size_t object_rows = 0;
    size_t enemy_rows = 0;
    size_t decoration_files = 0;
    size_t decoration_rows = 0;
    size_t partial_host_rows = 0; // files whose size is not a whole number of host rows
    size_t whole_host_rows = 0;   // files whose size is a whole number of host rows too
};
Totals totals;

void count_sizes(size_t size, size_t host_row) {
    if (size % host_row != 0)
        ++totals.partial_host_rows;
    else if (size != 0)
        ++totals.whole_host_rows;
}

// A file's rows as the test steps them: each console row's fields, the host row's tail zero. Written apart from
// preburst_set_rows_step, so the readers' rows are checked against the console's bytes.
template <class Row>
std::vector<Row> expected_rows(const std::vector<uint8_t>& file, size_t fields, size_t console_row) {
    const size_t count = file.size() / console_row;
    std::vector<Row> rows(count);
    for (size_t i = 0; i < count; ++i) {
        std::memset(&rows[i], 0, sizeof(Row));
        std::memcpy(&rows[i], file.data() + i * console_row, fields);
    }
    return rows;
}

// The game's numbering of the rows (assign_object_ids and reserve_enemy_set_actor_ids, MapSetData.cpp:708-743), from
// the counters' values before the readers ran.
void number_objects(std::vector<FloorObjectSetRow>& rows, s32 area, s32& object_id, s32& set_id) {
    for (FloorObjectSetRow& row : rows) {
        row.flags = 0;
        row.placement.entity_id = static_cast<u16>(object_id++ + 0x4000);
        row.placement.set_index = static_cast<s16>(set_id++);
        const s32 extra = find_floor_object_factory(area, &row.type);
        if (extra >= 0) {
            set_id += extra;
            object_id += extra;
        }
    }
}

void number_enemies(std::vector<EnemySetRecord>& rows, s32 area, s32& enemy_id, s32& actor_id) {
    for (EnemySetRecord& row : rows) {
        row.flags = 0;
        row.placement.id = static_cast<u16>(enemy_id++ + 0x1000);
        row.placement.enemy_index = static_cast<s16>(actor_id++);
        if (row.placement.child_count > 0) {
            actor_id += row.placement.child_count;
            enemy_id += row.placement.child_count;
        } else {
            const s32 children = get_enemy_factory_child_count(area, &row.type);
            if (children > 0) {
                actor_id += children;
                enemy_id += children;
                row.placement.child_count = static_cast<s16>(children);
            }
        }
    }
}

// The rows that are set (type != -1), as the readers count them for the floor.
template <class Row>
s32 set_rows(const std::vector<Row>& rows) {
    s32 n = 0;
    for (const Row& row : rows)
        n += row.type != -1 ? 1 : 0;
    return n;
}

// A quest's set records: the objects, the enemies, then the end, each record's rows the console's bytes.
std::vector<u8> quest_records(s32 floor, const std::vector<uint8_t>& objects, const std::vector<uint8_t>& enemies) {
    std::vector<u8> out;
    auto record = [&](s32 type, const std::vector<uint8_t>& rows) {
        QuestDatRecord header{};
        header.type = type;
        header.next_offset = static_cast<s32>(sizeof header + rows.size());
        header.floor = floor;
        header.size = static_cast<s32>(rows.size());
        const size_t at = out.size();
        out.resize(at + sizeof header + rows.size());
        std::memcpy(out.data() + at, &header, sizeof header);
        if (!rows.empty())
            std::memcpy(out.data() + at + sizeof header, rows.data(), rows.size());
    };
    record(1, objects);
    record(2, enemies);
    record(0, {});
    return out;
}

template <class Row>
void compare_rows(const char* kind, const Row* live, s32 live_count, const std::vector<Row>& expected, s32 count) {
    if (live_count != count) {
        fail(std::string(kind) + ": the floor holds " + std::to_string(live_count) + " rows, not " +
             std::to_string(count));
        return;
    }
    if (count > 0 && live == nullptr) {
        fail(std::string(kind) + ": the floor's rows are missing");
        return;
    }
    for (s32 i = 0; i < count; ++i) {
        if (std::memcmp(&live[i], &expected[static_cast<size_t>(i)], sizeof(Row)) != 0) {
            fail(std::string(kind) + ": row " + std::to_string(i) + " differs");
            return;
        }
    }
}

// One layout's object and enemy files through the quest package readers on `floor`, read back as the floor's rows.
void check_layout(s32 floor, const std::vector<uint8_t>& objects, const std::vector<uint8_t>& enemies) {
    std::vector<FloorObjectSetRow> want_objects =
        expected_rows<FloorObjectSetRow>(objects, object_fields, console_object_row);
    std::vector<EnemySetRecord> want_enemies = expected_rows<EnemySetRecord>(enemies, enemy_fields, console_enemy_row);
    const s32 area = static_cast<s32>(get_floor_area(floor));
    s32 object_id = map_object_id_counter, set_id = map_set_object_id_counter;
    s32 enemy_id = map_set_enemy_id_counter, actor_id = next_enemy_set_actor_id;
    number_objects(want_objects, area, object_id, set_id);
    number_enemies(want_enemies, area, enemy_id, actor_id);

    std::vector<u8> quest = quest_records(floor, objects, enemies);
    const std::vector<u8> sent = quest;
    quest_dat_buffer = quest.data();
    if (TLobby::handle_msg_type1(floor) != 1)
        fail("handle_msg_type1 finds no object record");
    if (TLobby::handle_msg_type2(floor) != 1)
        fail("handle_msg_type2 finds no enemy record");
    quest_dat_buffer = nullptr;
    if (quest != sent)
        fail("the readers changed the quest's bytes");

    const s32 objects_count = static_cast<s32>(objects.size() / console_object_row);
    const s32 enemies_count = static_cast<s32>(enemies.size() / console_enemy_row);
    if (floor_object_set_counts[floor] != objects_count)
        fail("floor_object_set_counts is " + std::to_string(floor_object_set_counts[floor]) + ", not " +
             std::to_string(objects_count));
    if (floor_enemy_set_counts[floor] != enemies_count)
        fail("floor_enemy_set_counts is " + std::to_string(floor_enemy_set_counts[floor]) + ", not " +
             std::to_string(enemies_count));
    if (floor_enemy_group_table[floor].object_count != set_rows(want_objects) ||
        floor_enemy_group_table[floor].enemy_count != set_rows(want_enemies))
        fail("the floor's saved rows are not the set rows");
    if (map_object_id_counter != object_id || map_set_object_id_counter != set_id ||
        map_set_enemy_id_counter != enemy_id || next_enemy_set_actor_id != actor_id)
        fail("the numbering's counters are not the game's");

    // The floor's rows from ARAM, as arriving on it reads them; their flags are the saved rows' where the ids agree.
    current_floor_index = floor;
    arrive_floor_population();
    const s32 object_set = floor_enemy_group_table[floor].object_count;
    const s32 enemy_set = floor_enemy_group_table[floor].enemy_count;
    compare_rows("objects", current_floor_object_set_rows, current_floor_object_set_count, want_objects, object_set);
    compare_rows("enemies", current_floor_enemy_set_rows, current_floor_enemy_set_count, want_enemies, enemy_set);
    if (current_floor_object_set_rows != nullptr)
        safe_free(current_floor_object_set_rows);
    if (current_floor_enemy_set_rows != nullptr)
        safe_free(current_floor_enemy_set_rows);
    current_floor_object_set_rows = nullptr;
    current_floor_enemy_set_rows = nullptr;
    current_floor_object_set_count = 0;
    current_floor_enemy_set_count = 0;

    totals.object_rows += static_cast<size_t>(objects_count);
    totals.enemy_rows += static_cast<size_t>(enemies_count);
    count_sizes(objects.size(), sizeof(FloorObjectSetRow));
    count_sizes(enemies.size(), sizeof(EnemySetRecord));
    ++totals.layouts;
}

// A room's decoration rows, stepped and swapped as load_map_decoration_rows takes them (TSetManager.cpp:1223-1257).
void check_decorations(const std::vector<uint8_t>& file) {
    if (file.size() % console_object_row != 0) {
        fail("not a whole number of the console's rows");
        return;
    }
    const s32 count = static_cast<s32>(file.size() / console_object_row);
    std::vector<FloorObjectSetRow> rows(static_cast<size_t>(count));
    std::memset(rows.data(), 0xA5, rows.size() * sizeof(FloorObjectSetRow));
    preburst_set_rows_step(rows.data(), file.data(), count, static_cast<int32_t>(object_fields),
                           static_cast<int32_t>(sizeof(FloorObjectSetRow)));
    for (FloorObjectSetRow& row : rows)
        swap_object_row_endian(&row);
    const std::vector<FloorObjectSetRow> want =
        expected_rows<FloorObjectSetRow>(file, object_fields, console_object_row);
    for (s32 i = 0; i < count; ++i) {
        if (std::memcmp(&rows[static_cast<size_t>(i)], &want[static_cast<size_t>(i)], sizeof(FloorObjectSetRow)) != 0) {
            fail("row " + std::to_string(i) + " differs");
            return;
        }
    }
    totals.decoration_rows += static_cast<size_t>(count);
    count_sizes(file.size(), sizeof(FloorObjectSetRow));
    ++totals.decoration_files;
}

const std::string* find_path(const std::vector<std::string>& paths, const char* name) {
    for (const std::string& path : paths) {
        const size_t slash = path.rfind('/');
        const std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
        if (base == name)
            return &path;
    }
    return nullptr;
}

bool read_archive(const preburst_test::DiscImage& disc, const std::vector<std::string>& paths, const char* name,
                  preburst_import::Gsl& gsl) {
    where = name;
    const std::string* path = find_path(paths, name);
    std::vector<uint8_t> file;
    std::string why;
    if (path == nullptr || !disc.read(path->c_str(), file)) {
        fail("the disc's archive cannot be read");
        return false;
    }
    if (!preburst_import::read_gsl(file.data(), file.size(), Order::console, gsl, why)) {
        fail("the archive cannot be read: " + why);
        return false;
    }
    return true;
}

const preburst_import::GslMember* member(const preburst_import::Gsl& gsl, const std::string& name) {
    for (const preburst_import::GslMember& m : gsl.members)
        if (std::strcmp(reinterpret_cast<const char*>(m.name), name.c_str()) == 0)
            return &m;
    return nullptr;
}

std::vector<uint8_t> bytes_of(const preburst_import::GslMember& m) { return {m.data.begin(), m.data.end()}; }

// Pioneer 2's layouts: the object file of each, its enemy file named alike, on the floor the test gives it.
struct Layout {
    const char* objects;
    const char* enemies;
    s32 floor;
};
constexpr Layout layouts[] = {
    {"map_city00_00o.dat", "map_city00_00e.dat", 0},
    {"map_city00_00o_c1.dat", "map_city00_00e_c1.dat", 1},
    {"map_city00_00o_d.dat", "map_city00_00e_d.dat", 2},
};

void check_disc(const preburst_test::DiscImage& disc) {
    const std::vector<std::string> paths = disc.files();
    preburst_import::Gsl objects, enemies;
    if (!read_archive(disc, paths, "gsl_set_object.gsl", objects) ||
        !read_archive(disc, paths, "gsl_set_enemy.gsl", enemies))
        return;
    map_object_id_counter = map_set_object_id_counter = 0;
    map_set_enemy_id_counter = next_enemy_set_actor_id = 0;
    for (const Layout& layout : layouts) {
        where = layout.objects;
        const preburst_import::GslMember* o = member(objects, layout.objects);
        const preburst_import::GslMember* e = member(enemies, layout.enemies);
        if (o == nullptr || e == nullptr) {
            fail("the layout's files are not in the archives");
            continue;
        }
        if (o->decoded_size != 0 || e->decoded_size != 0) {
            fail("a layout's file is compressed");
            continue;
        }
        check_layout(layout.floor, bytes_of(*o), bytes_of(*e));
    }
    // The trap: the first layout's enemies are a whole number of host rows, 18, that are 20 of the console's; its
    // objects are not a whole number of host rows.
    const preburst_import::GslMember* e = member(enemies, "map_city00_00e.dat");
    const preburst_import::GslMember* o = member(objects, "map_city00_00o.dat");
    if (e == nullptr || e->data.size() % sizeof(EnemySetRecord) != 0 ||
        e->data.size() / sizeof(EnemySetRecord) == e->data.size() / console_enemy_row)
        fail("map_city00_00e.dat is not the case of whole host rows that are not the file's");
    if (o == nullptr || o->data.size() % sizeof(FloorObjectSetRow) == 0)
        fail("map_city00_00o.dat is not the case of a part of a host row");

    for (const std::string& path : paths) {
        const size_t slash = path.rfind('/');
        if (slash != std::string::npos && slash != 0)
            continue; // the root's files only
        const std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
        const bool decoration =
            base.rfind("map_", 0) == 0 && base.size() > 5 && base.compare(base.size() - 5, 5, "d.dat") == 0;
        if (!decoration)
            continue;
        where = base;
        std::vector<uint8_t> file;
        if (!disc.read(path.c_str(), file)) {
            fail("the disc's file cannot be read");
            continue;
        }
        check_decorations(file);
    }
}

} // namespace

int preburst_check_set_rows(const char* dir) {
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_set_rows: %s: skipped\n", why.c_str());
        return 77;
    }
    sl_init_desc init{};
    init.log_level = SL_LOG_OFF;
    init.flags = SL_INIT_NO_LOG_FILE;
    if (sl_init(&init) != SL_OK)
        fail("sl_init");
    // Deterministic, so an ARAM transfer's callback runs where the game posts it, and aram_transfer_sync and
    // aram_read_sync see it run before they would wait for a frame.
    sl_os_desc os{};
    os.deterministic = 1;
    if (sl_os_start(&os) != SL_OK)
        fail("sl_os_start");
    sl_os_thread_desc main_thread{};
    main_thread.name = "main";
    sl_os_thread self{};
    if (sl_os_thread_attach(&main_thread, &self) != SL_OK)
        fail("sl_os_thread_attach");
    sl_dolphin_sdk_desc sdk{};
    if (sl_dolphin_sdk_init(&sdk) != SL_OK)
        fail("sl_dolphin_sdk_init");
    if (failures == 0) {
        OSInit();
        void* lo = OSGetArenaLo();
        u8* hi = static_cast<u8*>(OSGetArenaHi());
        u8* start = static_cast<u8*>(OSInitAlloc(lo, hi, 1));
        init_system_heap_and_global_allocator(start, static_cast<s32>(hi - start));
        static u32 aram_blocks[16];
        ARInit(aram_blocks, 16);
        ARQInit();
        // The floors' ARAM and saved rows, as the scene's init makes them (OfflineGameScene.cpp:218).
        alloc_item_drop_memory_pool();
        init_item_drop_tables();
        check_disc(disc);
    }
    // The name of the last file checked lies in the game's heap, which goes with the SDK: freed before it.
    std::string().swap(where);
    sl_dolphin_sdk_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    sl_shutdown();
    std::printf("preburst_set_rows: %zu layouts, %zu object and %zu enemy rows through the quest readers and ARAM; "
                "%zu decoration files, %zu rows; %zu files a part of a host row, %zu whole host rows\n",
                totals.layouts, totals.object_rows, totals.enemy_rows, totals.decoration_files, totals.decoration_rows,
                totals.partial_host_rows, totals.whole_host_rows);
    if (totals.layouts == 0 || totals.decoration_files == 0)
        fail("nothing was checked");
    if (failures != 0)
        std::printf("preburst_set_rows: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
