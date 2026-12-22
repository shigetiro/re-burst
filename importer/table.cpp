// SPDX-License-Identifier: GPL-3.0-or-later
// The tables of plain records, which the game reads in place: each record converted from the console's bytes by
// importer/preburst.schema's functions into the port's type, whose bytes the package holds.
#include "preburst_import.hpp"

#include "preburst.schema.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <memory>

namespace preburst_import {

sl_result convert_failed(void* user, sl_result result, const std::string& error) {
    if (user != nullptr)
        static_cast<ConvertContext*>(user)->error = error;
    return result;
}

// table.particle_param: a whole number of ParticleParam records, each converted; a file that ends inside a record is
// refused, as the game would read the record's missing bytes.
sl_result convert_particle_table(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    const size_t size = sizes[0];
    if (size % PREBURST_PARTICLEPARAM_CONSOLE_SIZE != 0)
        return convert_failed(user, SL_ERROR_IO,
                              std::to_string(size) + " bytes, not a whole number of 152-byte ParticleParam records");
    const uint8_t* in = static_cast<const uint8_t*>(inputs[0]);
    static_assert(sizeof(ParticleParam) == PREBURST_PARTICLEPARAM_CONSOLE_SIZE);
    for (size_t at = 0; at < size; at += PREBURST_PARTICLEPARAM_CONSOLE_SIZE) {
        ParticleParam record;
        preburst_ParticleParam_from_console(&record, in + at);
        const sl_result r = sl_import_write(out, &record, sizeof record);
        if (r != SL_OK)
            return r;
    }
    return SL_OK;
}

// table.fog_entry: fogentry.dat, a whole number of FogEntry records, each converted, at most the 128 entries
// init_scene_fog_system reads the file into (TFogCtrl.cpp:73-76); a file that ends inside a record is refused.
bool host_fog_entries(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    static_assert(sizeof(FogEntry) == PREBURST_FOGENTRY_CONSOLE_SIZE);
    if (size % PREBURST_FOGENTRY_CONSOLE_SIZE != 0 || size > fog_entry_count * PREBURST_FOGENTRY_CONSOLE_SIZE) {
        error = std::to_string(size) + " bytes, not a whole number of 64-byte FogEntry records up to the game's " +
                std::to_string(fog_entry_count);
        return false;
    }
    out.assign(size, 0);
    unsigned char* const out_bytes = out.data();
    for (size_t at = 0; at < size; at += PREBURST_FOGENTRY_CONSOLE_SIZE) {
        FogEntry record;
        preburst_FogEntry_from_console(&record, file + at);
        std::memcpy(out_bytes + at, &record, sizeof record);
    }
    return true;
}

sl_result convert_fog_entries(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_fog_entries(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

// table.indirect_source: indirect.dat, the eight TEffIndirectSource records, each converted; a file of another size,
// which load_indirect_dat would not copy (TEffIndirectCtrl.cpp:112), is refused.
bool host_indirect_sources(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    static_assert(sizeof(TEffIndirectSource) == PREBURST_TEFFINDIRECTSOURCE_CONSOLE_SIZE);
    constexpr size_t records = 8;
    if (size != records * PREBURST_TEFFINDIRECTSOURCE_CONSOLE_SIZE) {
        error = std::to_string(size) + " bytes, not the eight TEffIndirectSource records load_indirect_dat reads";
        return false;
    }
    out.assign(size, 0);
    unsigned char* const out_bytes = out.data();
    for (size_t at = 0; at < size; at += PREBURST_TEFFINDIRECTSOURCE_CONSOLE_SIZE) {
        TEffIndirectSource record;
        preburst_TEffIndirectSource_from_console(&record, file + at);
        std::memcpy(out_bytes + at, &record, sizeof record);
    }
    return true;
}

sl_result convert_indirect_sources(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_indirect_sources(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

// table.screen_snapshot: a ScreenSnapshot's first bytes, as many as the disc's file holds, the rest zeros as
// load_data_buffers leaves them (TObjBoss2Tunnel_Snapshot.cpp:1061-1070); the package's file is as long as the
// disc's. A file longer than a ScreenSnapshot, which the game would not load, is refused.
sl_result convert_screen_snapshot(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    const size_t size = sizes[0];
    static_assert(sizeof(ScreenSnapshot) == PREBURST_SCREENSNAPSHOT_CONSOLE_SIZE);
    if (size > PREBURST_SCREENSNAPSHOT_CONSOLE_SIZE)
        return convert_failed(user, SL_ERROR_IO,
                              std::to_string(size) + " bytes, more than a ScreenSnapshot's " +
                                  std::to_string(PREBURST_SCREENSNAPSHOT_CONSOLE_SIZE) +
                                  ", which the game does not load");
    Bytes console(PREBURST_SCREENSNAPSHOT_CONSOLE_SIZE, 0);
    if (size != 0)
        std::memcpy(console.data(), inputs[0], size);
    const std::unique_ptr<ScreenSnapshot> snapshot(new ScreenSnapshot);
    preburst_ScreenSnapshot_from_console(snapshot.get(), console.data());
    return sl_import_write(out, snapshot.get(), size);
}

namespace {

// The console's record at in, converted by the schema's function into the port's type, whose bytes go to out.
template <typename T, void (*from_console)(T*, const void*)>
void convert_record(const uint8_t* in, uint8_t* out) {
    T record;
    from_console(&record, in);
    std::memcpy(out, &record, sizeof record);
}

sl_result convert_with(bool (*host)(const uint8_t*, size_t, Bytes&, std::string&), void* user,
                       const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes converted;
    std::string error;
    if (!host(static_cast<const uint8_t*>(inputs[0]), sizes[0], converted, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, converted.data(), converted.size());
}

static_assert(sizeof(TextureUvAnimation) == PREBURST_TEXTUREUVANIMATION_CONSOLE_SIZE &&
              sizeof(SceneMaterialInfo) == PREBURST_SCENEMATERIALINFO_CONSOLE_SIZE &&
              sizeof(RoomVisibilityEntry) == PREBURST_ROOMVISIBILITYENTRY_CONSOLE_SIZE);
static_assert(offsetof(SceneMaterialInfoFile, entries) == 8 && offsetof(RoomVisibilityTable, entries) == 8,
              "a material info file's and a visibility table's records follow two words");

// A .tam segment's header: its kind, the bytes after its first two words, and two more words.
constexpr size_t segment_header = 8;

} // namespace

bool host_texture_animation(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    out.assign(file, file + size);
    // The game loads no buffer for an empty file and reads none (TScene.cpp:616).
    if (size == 0)
        return true;
    for (size_t at = 0;;) {
        if (size - at < 2) {
            error = "segments that run past the file's end, at byte " + std::to_string(at);
            return false;
        }
        const auto kind = static_cast<int16_t>(load16(file + at, Order::console));
        store16(out.data() + at, static_cast<uint16_t>(kind), Order::host);
        // A word that is neither -1 nor a UV or a frame segment ends both readers, which read nothing after it.
        if (kind == -1 || (kind & 3) == 0)
            return true;
        if (size - at < segment_header) {
            error = "a segment at byte " + std::to_string(at) + " whose header runs past the file's end";
            return false;
        }
        // The readers step to the next segment by the second word, in 16-bit words (TScene.cpp:1004,1025,1040).
        const auto step = static_cast<int16_t>(load16(file + at + 2, Order::console));
        const size_t next = at + 4 + size_t(std::max(step / 2, 0)) * 2;
        const auto count = static_cast<int16_t>(load16(file + at + 4, Order::console));
        const auto frames = static_cast<int16_t>(load16(file + at + 6, Order::console));
        // find_uv_animation reads a UV segment's records from its fifth word, as many as its third word counts; its
        // fourth word it never reads (TScene.cpp:1001-1003). load_texture_sequence_frame reads a frame segment's id
        // and count from its third and fourth words, then that many texture and timer pairs (TScene.cpp:1029-1037).
        const bool uv = (kind & 1) != 0;
        const size_t records = uv ? size_t(std::max<int>(count, 0)) * PREBURST_TEXTUREUVANIMATION_CONSOLE_SIZE
                                  : size_t(std::max<int>(frames, 0)) * 4;
        if (step < 4 || next > size || at + segment_header + records > next) {
            error = std::string("a ") + (uv ? "UV" : "frame") + " segment at byte " + std::to_string(at) + " of step " +
                    std::to_string(step) + " and " + std::to_string(uv ? count : frames) +
                    " records, which do not fit before the next segment or the file's end";
            return false;
        }
        store16(out.data() + at + 2, static_cast<uint16_t>(step), Order::host);
        store16(out.data() + at + 4, static_cast<uint16_t>(count), Order::host);
        const uint8_t* in = file + at + segment_header;
        uint8_t* host = out.data() + at + segment_header;
        if (uv) {
            for (size_t i = 0; i < records; i += PREBURST_TEXTUREUVANIMATION_CONSOLE_SIZE)
                convert_record<TextureUvAnimation, preburst_TextureUvAnimation_from_console>(in + i, host + i);
        } else {
            store16(out.data() + at + 6, static_cast<uint16_t>(frames), Order::host);
            for (size_t i = 0; i < records; i += 2)
                store16(host + i, load16(in + i, Order::console), Order::host);
        }
        at = next;
    }
}

bool host_room_visibility(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    out.assign(file, file + size);
    if (size == 0)
        return true;
    // Its first word, the tag "vrdb" on the disc, the game never reads: kept as bytes.
    const size_t first = offsetof(RoomVisibilityTable, entries);
    if (size < first) {
        error = std::to_string(size) + " bytes, shorter than a visibility table's two words";
        return false;
    }
    const auto count = static_cast<int32_t>(load32(file + 4, Order::console));
    if (count < 0 || uint64_t(count) * sizeof(RoomVisibilityEntry) > size - first) {
        error = "a visibility table of " + std::to_string(count) + " rooms in " + std::to_string(size) + " bytes";
        return false;
    }
    store32(out.data() + 4, static_cast<uint32_t>(count), Order::host);
    // The rooms' ids follow the rooms; a room's are ids[start] to ids[start + count - 1] (TScene.cpp:1767-1770).
    const size_t ids = first + size_t(count) * sizeof(RoomVisibilityEntry);
    unsigned char* const out_bytes = out.data();
    uint64_t used = 0;
    for (int32_t i = 0; i < count; ++i) {
        const size_t at = first + size_t(i) * sizeof(RoomVisibilityEntry);
        RoomVisibilityEntry entry;
        preburst_RoomVisibilityEntry_from_console(&entry, file + at);
        if (entry.count < 0 || (entry.count > 0 && entry.start < 0)) {
            error = "room " + std::to_string(i) + " with " + std::to_string(entry.count) + " ids from " +
                    std::to_string(entry.start);
            return false;
        }
        if (entry.count > 0)
            used = std::max<uint64_t>(used, uint64_t(entry.start) + uint64_t(entry.count));
        std::memcpy(out_bytes + at, &entry, sizeof entry);
    }
    if (used * 2 > size - ids) {
        error = "rooms that read " + std::to_string(used) + " section ids, past the file's end";
        return false;
    }
    for (size_t i = 0; i < used; ++i)
        store16(out.data() + ids + 2 * i, load16(file + ids + 2 * i, Order::console), Order::host);
    return true;
}

bool host_material_info(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    out.assign(file, file + size);
    if (size == 0)
        return true;
    // Its header word, the tag "inf0" on the disc, the game never reads: kept as bytes.
    const size_t first = offsetof(SceneMaterialInfoFile, entries);
    if (size < first) {
        error = std::to_string(size) + " bytes, shorter than a material info file's two words";
        return false;
    }
    const auto count = static_cast<int32_t>(load32(file + 4, Order::console));
    if (count < 0 || uint64_t(count) * sizeof(SceneMaterialInfo) > size - first) {
        error = "a material info file of " + std::to_string(count) + " entries in " + std::to_string(size) + " bytes";
        return false;
    }
    store32(out.data() + 4, static_cast<uint32_t>(count), Order::host);
    for (int32_t i = 0; i < count; ++i) {
        const size_t at = first + size_t(i) * sizeof(SceneMaterialInfo);
        convert_record<SceneMaterialInfo, preburst_SceneMaterialInfo_from_console>(file + at, out.data() + at);
    }
    return true;
}

sl_result convert_texture_animation(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_with(host_texture_animation, user, inputs, sizes, out);
}

sl_result convert_room_visibility(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_with(host_room_visibility, user, inputs, sizes, out);
}

sl_result convert_material_info(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_with(host_material_info, user, inputs, sizes, out);
}

} // namespace preburst_import
