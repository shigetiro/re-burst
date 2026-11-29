// SPDX-License-Identifier: GPL-3.0-or-later
// The converters of the game's relocatable trees: a file's data and relocation table read into slots, the tree laid out
// again at the host's sizes by sonarlib's schema walker (sonar/import_walk.h) with the structures
// importer/preburst.schema describes, and the copy written in the game's own form in the host's order. Each pointer of
// the copy is then a pointer-wide offset, and its slot a step of the same table, which the game's relocators add the
// base to (MallocLoadFilePrc.cpp:1307-1339). Each file then holds what the game's code reads in place, as its own types
// lay it out on the host.
#include "preburst_import.hpp"

#include "preburst.schema.h"

#include <sonar/import_walk.h>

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

// The bytes load_draw_line_task_resource gives RelocatedFile for AdDrawLineTask.prs, both for the file and for what
// it decodes into (TAdDrawLineCtrl.cpp:144; RelocatedFile::RelocatedFile, TItemLoad.cpp:286-298), which reads past
// neither.
constexpr size_t draw_line_buffer = 0x4800;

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

} // namespace

sl_result convert_player_level_table(void* user, const void* const* inputs, const size_t* sizes,
                                     sl_import_output* out) {
    std::string error;
    Enciphered file;
    Bytes host;
    Bytes enciphered;
    if (!decipher(static_cast<const uint8_t*>(inputs[0]), sizes[0], Order::console, file, error) ||
        !host_inline(file.plain, level_table, host, error) ||
        !encipher(host.data(), host.size(), file.seed, enciphered, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, enciphered.data(), enciphered.size());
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

} // namespace preburst_import
