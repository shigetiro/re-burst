// SPDX-License-Identifier: GPL-3.0-or-later
// The converters of the game's relocatable trees: a file's data and relocation table read into slots, the tree laid out
// again at the host's sizes by sonarlib's schema walker (sonar/import_walk.h) with the structures
// importer/preburst.schema describes, and the copy written in the game's own form in the host's order. Each pointer of
// the copy is then a pointer-wide offset, and its slot a step of the same table, which the game's relocators add the
// base to (MallocLoadFilePrc.cpp:1307-1339). Each file then holds what the game's code reads in place, as its own types
// lay it out on the host.
#include "preburst_import.hpp"

#include "preburst.schema.h"

#include <sonar/endian.h>
#include <sonar/import_walk.h>

#include <algorithm>

namespace preburst_import {

namespace {

// The console's tools put each object of the game's relocatable data on a word, as the relocation steps count words,
// and end the data on 32 bytes, where its relocation table begins: zeros up to either are padding.
constexpr uint32_t object_alignment = 4;
constexpr uint32_t data_end_alignment = 32;

std::string hex(uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof text, "0x%llX", static_cast<unsigned long long>(value));
    return text;
}

// A tree laid out at the host's sizes: its bytes, the offsets of its pointers, ascending, and its root's.
struct Walked {
    Bytes data;
    std::vector<uint64_t> slots;
    uint64_t root = 0;
};

// The tree the size bytes of data hold, its slots and root read from the console's table, laid out from root. false,
// with error set, when the walk fails: the schema does not reach every slot, a pointer no slot lists, bytes no object
// covers, and the walk's other checks.
bool walk(const uint8_t* data, size_t size, const Relocatable& table, const sl_schema_target& root, Walked& out,
          std::string& error) {
    // read_inline and read_split refuse a slot past the data, and the data of a file the game reads is far below 4 GB.
    if (size > UINT32_MAX) {
        error = "more data than the console's 32-bit pointers reach";
        return false;
    }
    std::vector<uint32_t> slots;
    slots.reserve(table.slots.size());
    for (const uint64_t slot : table.slots)
        slots.push_back(static_cast<uint32_t>(slot));
    sl_schema_walk_desc desc{};
    desc.console = data;
    desc.console_size = size;
    desc.slots = slots.data();
    desc.slot_count = slots.size();
    desc.root = table.trailer.root_offset;
    desc.root_target = &root;
    desc.alignment = object_alignment;
    desc.end_alignment = data_end_alignment;
    sl_schema_walk_out walked{};
    const sl_schema_walk_result result = sl_schema_walk(&desc, &walked);
    if (result != SL_SCHEMA_WALK_OK) {
        error = std::string("the schema walk fails: ") + sl_schema_walk_result_string(result) + ", at byte " +
                hex(walked.error_offset);
        if (walked.error_type != nullptr)
            error += std::string(", a ") + walked.error_type;
        if (walked.error_field != nullptr)
            error += std::string(", ") + walked.error_field;
        return false;
    }
    const uint8_t* host = static_cast<const uint8_t*>(walked.host);
    out.data.assign(host, host + walked.host_size);
    out.slots.assign(walked.slots, walked.slots + walked.slot_count);
    out.root = walked.root;
    sl_schema_walk_free(&walked);
    return true;
}

// The inline form of a relocatable file's plain bytes (read_inline), laid out from root and written in the host's
// order, with the console's trailer pads.
bool host_inline(const Bytes& plain, const sl_schema_target& root, Bytes& out, std::string& error) {
    Relocatable table;
    Walked walked;
    return read_inline(plain.data(), plain.size(), Order::console, table, error) &&
           walk(plain.data(), table.trailer.reloc_offset, table, root, walked, error) &&
           write_inline(walked.data.data(), walked.data.size(), walked.slots, walked.root, table.trailer, Order::host,
                        out, error);
}

constexpr sl_schema_target constant(sl_schema_target_kind kind, const sl_schema_type* type, uint64_t count,
                                    const sl_schema_target* next) {
    sl_schema_target target{};
    target.kind = kind;
    target.type = type;
    target.count.kind = SL_SCHEMA_COUNT_CONSTANT;
    target.count.value = count;
    target.next = next;
    return target;
}

// PlyLevelTbl.cpt's root: a pointer to the 12 classes' pointers, each to the rows of 200 levels, as
// get_ply_level_table_row reads it (PlayerClassParams.cpp:279-282; preburst.schema, PlayerLevelTableRow).
constexpr sl_schema_target level_rows =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_PlayerLevelTableRow_type, 200, nullptr);
constexpr sl_schema_target level_classes = constant(SL_SCHEMA_TARGET_PTR, nullptr, 12, &level_rows);
constexpr sl_schema_target level_table = constant(SL_SCHEMA_TARGET_PTR, nullptr, 1, &level_classes);

// ChatSensor.prs's root: the chat sensors' table (preburst.schema, ChatSensorTable).
constexpr sl_schema_target chat_sensor_root =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_ChatSensorTable_type, 1, nullptr);

// A ws_data_<language>.bin's root, its language's own (preburst.schema, WordSelectDataJP and the others), which
// ws_data_load reads (TWindowDD_WordSelect.cpp:1497-1569).
constexpr sl_schema_target word_select_jp =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_WordSelectDataJP_type, 1, nullptr);
constexpr sl_schema_target word_select_us =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_WordSelectDataUS_type, 1, nullptr);
constexpr sl_schema_target word_select_defr =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_WordSelectDataDEFR_type, 1, nullptr);
constexpr sl_schema_target word_select_es =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_WordSelectDataES_type, 1, nullptr);

// A text pair's root, which load_text_resource_pair returns (preburst.schema, TextResourceRoot).
constexpr sl_schema_target text_root = constant(SL_SCHEMA_TARGET_STRUCT, &preburst_TextResourceRoot_type, 1, nullptr);

// AdDrawLineTask.prs's root: its 24 line groups (preburst.schema, DrawLineGroup).
constexpr sl_schema_target draw_line_groups =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_DrawLineGroup_type, 24, nullptr);

// A floor's c.rel's root: the pointer to its collision groups (preburst.schema, CsnCollisionRoot).
constexpr sl_schema_target collision_root =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_CsnCollisionRoot_type, 1, nullptr);

// A SetDataTable*.rel's root: the MapSetModule whose areas update_drop_item reads (preburst.schema, MapSetModule).
constexpr sl_schema_target set_data_module = constant(SL_SCHEMA_TARGET_STRUCT, &preburst_MapSetModule_type, 1, nullptr);

// Forest 1's tables (step 16c): a camera bank's root, the directory of its motions; a t.rel's, the pointer to its
// texture wave records (preburst.schema, CameraBankDirectory and TextureWaveTable). A radar map's models are walked
// as a scene's are (ninja.cpp, host_radar).
constexpr sl_schema_target camera_bank_root =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_CameraBankDirectory_type, 1, nullptr);
constexpr sl_schema_target texture_wave_root =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_TextureWaveTable_type, 1, nullptr);

// AdEnding.rel's root: the ending's credit lines, a pointer to each line's string, which TAdEndText reads up to the
// first line that begins with '*' (TAdEndText.cpp:255,293). No count is stored, so the pointers run from the root to
// the data's end; the blank lines share one string.
constexpr sl_schema_target credit_line_text = constant(SL_SCHEMA_TARGET_STRING, nullptr, 1, nullptr);
constexpr sl_schema_target credit_lines_root() {
    sl_schema_target target = constant(SL_SCHEMA_TARGET_PTR, nullptr, 0, &credit_line_text);
    target.count.kind = SL_SCHEMA_COUNT_EXTENT;
    return target;
}
constexpr sl_schema_target credit_lines = credit_lines_root();

// Pioneer 2's counters (the items step): a WeaponRandom*.rel's root, ArmorRandom.rel's, ToolRandom.rel's,
// JudgeItem.rel's and a TextShop*.rel's (preburst.schema, ShopWeaponRandomTables, ArmorRandomTables,
// ShopToolRandomTables, JudgeItemFile and TextShopFile), each file loaded whole by create_named_object
// (MallocLoadFilePrc.cpp:1287-1301), which relocates it where it lies.
constexpr sl_schema_target weapon_random_root =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_ShopWeaponRandomTables_type, 1, nullptr);
constexpr sl_schema_target armor_random_root =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_ArmorRandomTables_type, 1, nullptr);
constexpr sl_schema_target tool_random_root =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_ShopToolRandomTables_type, 1, nullptr);
constexpr sl_schema_target judge_item_root =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_JudgeItemFile_type, 1, nullptr);
constexpr sl_schema_target text_shop_root = constant(SL_SCHEMA_TARGET_STRUCT, &preburst_TextShopFile_type, 1, nullptr);

// The bytes load_draw_line_task_resource gives RelocatedFile for AdDrawLineTask.prs, both for the file and for what
// it decodes into (TAdDrawLineCtrl.cpp:144; RelocatedFile::RelocatedFile, TItemLoad.cpp:286-298), which reads past
// neither.
constexpr size_t draw_line_buffer = 0x4800;

// ItemPMT.prs's and ItemMagEdit.prs's roots (preburst.schema, ItemPmt and MagEditData).
constexpr sl_schema_target item_pmt_root = constant(SL_SCHEMA_TARGET_STRUCT, &preburst_ItemPmt_type, 1, nullptr);
constexpr sl_schema_target mag_edit_root = constant(SL_SCHEMA_TARGET_STRUCT, &preburst_MagEditData_type, 1, nullptr);

// A drop table's roots, an ItemPT*.rel's and an ItemRT*.rel's (preburst.schema, ItemDropTable and ItemDropRareTable).
constexpr sl_schema_target item_drop_root = constant(SL_SCHEMA_TARGET_STRUCT, &preburst_ItemDropTable_type, 1, nullptr);
constexpr sl_schema_target item_rare_drop_root =
    constant(SL_SCHEMA_TARGET_STRUCT, &preburst_ItemDropRareTable_type, 1, nullptr);

// The bytes RelocatedFile is given for ItemPMT.prs and ItemMagEdit.prs, both for the file and for what it decodes
// into (load_item_pmt, item_pmt.cpp:507; TItemMag::load_data_files, TItemMag.cpp:438; RelocatedFile::RelocatedFile,
// TItemLoad.cpp:286-304), and the bytes of each of the drop tables' buffers, into which load_relocatable_file reads
// a member whole (TItemDrop.cpp:333,337,884-885).
constexpr size_t item_pmt_buffer = 0x10000;
constexpr size_t mag_edit_buffer = 0x1000;
constexpr size_t item_drop_buffer = 0xC00;

// The inline form of a relocatable file's plain bytes laid out from root, as host_inline does, for a file whose data
// begins with bytes that no pointer and not the root reach, which the console's tools left there: ItemPMT.prs holds
// 0x40 and ItemMagEdit.prs 0x1C. No reader can reach them, as every one reads forward from a pointer of the file, so
// the copy begins at the lowest object a pointer or the root reaches, and every pointer and the root move down by
// as much. The root must be the data's last object, with zeros after it to the table: the console's tools ended the
// data on 32 bytes of the file's start, which the cut moves. false, with error set, for a file that is not so.
bool host_inline_from_lowest(const Bytes& plain, const sl_schema_target& root, Bytes& out, std::string& error) {
    Relocatable table;
    if (!read_inline(plain.data(), plain.size(), Order::console, table, error))
        return false;
    const uint64_t data_size = table.trailer.reloc_offset;
    const uint64_t root_offset = table.trailer.root_offset;
    const uint64_t root_end = root_offset + root.type->console_size;
    uint64_t lowest = root_offset;
    for (const uint64_t slot : table.slots) {
        const uint32_t target = sl_load_be32(plain.data() + slot);
        if (target >= data_size) {
            error = "the pointer at " + hex(slot) + " points past the data";
            return false;
        }
        lowest = std::min<uint64_t>(lowest, target);
    }
    if (lowest % object_alignment != 0) {
        error = "the lowest object, at " + hex(lowest) + ", is not on a word";
        return false;
    }
    if (root_end > data_size) {
        error = "the root runs past the data";
        return false;
    }
    for (uint64_t i = root_end; i < data_size; ++i) {
        if (plain[i] != 0) {
            error = "the byte at " + hex(i) + ", after the root, is not zero";
            return false;
        }
    }
    Bytes data(plain.begin() + static_cast<std::ptrdiff_t>(lowest),
               plain.begin() + static_cast<std::ptrdiff_t>(root_end));
    for (uint64_t& slot : table.slots) {
        if (slot < lowest || slot + 4 > root_end) {
            error = "the pointer at " + hex(slot) + " lies outside the objects the pointers reach";
            return false;
        }
        slot -= lowest;
        sl_store_be32(data.data() + slot, sl_load_be32(data.data() + slot) - static_cast<uint32_t>(lowest));
    }
    table.trailer.root_offset = static_cast<uint32_t>(root_offset - lowest);
    Walked walked;
    return walk(data.data(), data.size(), table, root, walked, error) &&
           write_inline(walked.data.data(), walked.data.size(), walked.slots, walked.root, table.trailer, Order::host,
                        out, error);
}

// A PRS-compressed relocatable file laid out from root for the host (host_inline_from_lowest) and compressed again,
// checked against the bytes RelocatedFile reads it into.
bool host_prs_from_lowest(const uint8_t* file, size_t size, const sl_schema_target& root, size_t buffer, Bytes& out,
                          std::string& error) {
    Bytes plain;
    Bytes host;
    if (!prs_decode(file, size, plain, error) || !host_inline_from_lowest(plain, root, host, error) ||
        !prs_encode(host.data(), host.size(), out, error))
        return false;
    if (host.size() > buffer || out.size() > buffer) {
        error = "the host's copy takes " + std::to_string(host.size()) + " bytes, " + std::to_string(out.size()) +
                " compressed, more than the " + std::to_string(buffer) + " the game reads it into";
        return false;
    }
    return true;
}

// A drop table laid out from root for the host, checked against its buffer.
bool host_drop_table(const uint8_t* file, size_t size, const sl_schema_target& root, Bytes& out, std::string& error) {
    if (!host_inline(Bytes(file, file + size), root, out, error))
        return false;
    if (out.size() > item_drop_buffer) {
        error = "the host's table takes " + std::to_string(out.size()) + " bytes, more than its buffer's " +
                std::to_string(item_drop_buffer);
        return false;
    }
    return true;
}

// Both halves of a text pair laid out for the host: the .pr2's data and seed, and the .pr3's trailer and seed.
struct TextPair {
    Walked walked;
    RelTrailer trailer;
    uint32_t data_seed;
    uint32_t table_seed;
};

bool host_text_pair(const void* const* inputs, const size_t* sizes, TextPair& out, std::string& error) {
    Enciphered data;
    Enciphered table;
    if (!decipher(static_cast<const uint8_t*>(inputs[0]), sizes[0], Order::console, data, error)) {
        error = "the .pr2: " + error;
        return false;
    }
    if (!decipher(static_cast<const uint8_t*>(inputs[1]), sizes[1], Order::console, table, error)) {
        error = "the .pr3: " + error;
        return false;
    }
    Relocatable relocs;
    if (!read_split(table.plain.data(), table.plain.size(), data.plain.size(), Order::console, relocs, error) ||
        !walk(data.plain.data(), data.plain.size(), relocs, text_root, out.walked, error))
        return false;
    out.trailer = relocs.trailer;
    out.data_seed = data.seed;
    out.table_seed = table.seed;
    return true;
}

// An enciphered file of inline relocatable data, as load_encrypted_archive_data reads one
// (MallocLoadFilePrc.cpp:1257): deciphered, laid out from root for the host and enciphered again with its seed, so its
// header gives the host's size, which the game allocates.
bool host_enciphered_inline(const uint8_t* file, size_t size, const sl_schema_target& root, Bytes& out,
                            std::string& error) {
    Enciphered plain;
    Bytes host;
    return decipher(file, size, Order::console, plain, error) && host_inline(plain.plain, root, host, error) &&
           encipher(host.data(), host.size(), plain.seed, out, error);
}

sl_result convert_enciphered_inline(const sl_schema_target& root, void* user, const void* const* inputs,
                                    const size_t* sizes, sl_import_output* out) {
    std::string error;
    Bytes enciphered;
    if (!host_enciphered_inline(static_cast<const uint8_t*>(inputs[0]), sizes[0], root, enciphered, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, enciphered.data(), enciphered.size());
}

} // namespace

sl_result convert_player_level_table(void* user, const void* const* inputs, const size_t* sizes,
                                     sl_import_output* out) {
    return convert_enciphered_inline(level_table, user, inputs, sizes, out);
}

bool host_chat_sensor(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_enciphered_inline(file, size, chat_sensor_root, out, error);
}

sl_result convert_chat_sensor(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_enciphered_inline(chat_sensor_root, user, inputs, sizes, out);
}

bool host_word_select(WordSelectLanguage language, const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    const sl_schema_target* const roots[] = {&word_select_jp, &word_select_us, &word_select_defr, &word_select_es};
    return host_enciphered_inline(file, size, *roots[static_cast<int>(language)], out, error);
}

sl_result convert_word_select_jp(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_enciphered_inline(word_select_jp, user, inputs, sizes, out);
}

sl_result convert_word_select_us(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_enciphered_inline(word_select_us, user, inputs, sizes, out);
}

sl_result convert_word_select_defr(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_enciphered_inline(word_select_defr, user, inputs, sizes, out);
}

sl_result convert_word_select_es(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_enciphered_inline(word_select_es, user, inputs, sizes, out);
}

sl_result convert_text_data(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    std::string error;
    TextPair pair;
    Bytes enciphered;
    if (!host_text_pair(inputs, sizes, pair, error) ||
        !encipher(pair.walked.data.data(), pair.walked.data.size(), pair.data_seed, enciphered, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, enciphered.data(), enciphered.size());
}

sl_result convert_text_table(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    std::string error;
    TextPair pair;
    Bytes table;
    Bytes enciphered;
    if (!host_text_pair(inputs, sizes, pair, error) ||
        !write_split(pair.walked.slots, pair.walked.root, pair.trailer, Order::host, table, error) ||
        !encipher(table.data(), table.size(), pair.table_seed, enciphered, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, enciphered.data(), enciphered.size());
}

sl_result convert_draw_line_groups(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    std::string error;
    Bytes plain;
    Bytes host;
    Bytes encoded;
    if (!prs_decode(static_cast<const uint8_t*>(inputs[0]), sizes[0], plain, error) ||
        !host_inline(plain, draw_line_groups, host, error) || !prs_encode(host.data(), host.size(), encoded, error))
        return convert_failed(user, SL_ERROR_IO, error);
    if (host.size() > draw_line_buffer || encoded.size() > draw_line_buffer)
        return convert_failed(user, SL_ERROR_IO,
                              "the host's lines take " + std::to_string(host.size()) + " bytes, " +
                                  std::to_string(encoded.size()) + " compressed, more than the " +
                                  std::to_string(draw_line_buffer) + " the game reads them into");
    return sl_import_write(out, encoded.data(), encoded.size());
}

bool host_collision(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), collision_root, out, error);
}

sl_result convert_collision(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_collision(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_set_data_table(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), set_data_module, out, error);
}

sl_result convert_set_data_table(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_set_data_table(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_item_pmt(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_prs_from_lowest(file, size, item_pmt_root, item_pmt_buffer, out, error);
}

sl_result convert_item_pmt(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_item_pmt(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_mag_edit(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_prs_from_lowest(file, size, mag_edit_root, mag_edit_buffer, out, error);
}

sl_result convert_mag_edit(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_mag_edit(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_item_drop(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_drop_table(file, size, item_drop_root, out, error);
}

sl_result convert_item_drop(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_item_drop(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_item_rare_drop(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_drop_table(file, size, item_rare_drop_root, out, error);
}

sl_result convert_item_rare_drop(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_item_rare_drop(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_camera_bank(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), camera_bank_root, out, error);
}

sl_result convert_camera_bank(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_camera_bank(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_texture_wave(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), texture_wave_root, out, error);
}

sl_result convert_texture_wave(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_texture_wave(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_credit_lines(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), credit_lines, out, error);
}

sl_result convert_credit_lines(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_credit_lines(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_weapon_random(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), weapon_random_root, out, error);
}

sl_result convert_weapon_random(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_weapon_random(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_armor_random(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), armor_random_root, out, error);
}

sl_result convert_armor_random(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_armor_random(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_tool_random(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), tool_random_root, out, error);
}

sl_result convert_tool_random(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_tool_random(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_judge_item(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), judge_item_root, out, error);
}

sl_result convert_judge_item(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_judge_item(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

bool host_text_shop(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_inline(Bytes(file, file + size), text_shop_root, out, error);
}

sl_result convert_text_shop(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_text_shop(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

} // namespace preburst_import
