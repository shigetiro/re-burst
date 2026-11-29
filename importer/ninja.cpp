// SPDX-License-Identifier: GPL-3.0-or-later
// Ninja's resources, as read_ninja_chunk and load_nj_chunk_model_resource read them (ScreenSpriteDraw.cpp:326-453,
// TextureLoad.cpp:478-595): chunks of a 4-character tag, a little-endian size and a body, each followed by the POF0
// chunk that lists the body's pointers. Each body is laid out again at the host's sizes by sonarlib's schema walker,
// with importer/preburst.schema's Ninja structures; its chunk lists are put in the host's order by the Ninja kit; and
// its host slots are written in a new POF0 by the kit. The game's two readers add the body's address to each slot, a
// pointer-wide word, and the game then reads the body in place as its own types lay it out on the host.
#include "preburst_import.hpp"

#include "preburst.schema.h"
#include "walk_roots.h"

#include <sonar/import_walk.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/sonar.h>

#include <algorithm>
#include <map>

namespace preburst_import {

namespace {

// The console's tools put each object of a chunk's body on a word, as the POF0's steps count words, and end the body
// on a word: zeros up to either are padding.
constexpr uint32_t body_alignment = 4;

std::string hex(uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof text, "0x%llX", static_cast<unsigned long long>(value));
    return text;
}

std::string tag_text(const char tag[4]) {
    std::string text;
    for (int i = 0; i < 4; ++i) {
        const auto c = static_cast<unsigned char>(tag[i]);
        if (c >= 0x20 && c < 0x7F) {
            text += static_cast<char>(c);
        } else {
            char escaped[8];
            std::snprintf(escaped, sizeof escaped, "\\x%02X", c);
            text += escaped;
        }
    }
    return text;
}

bool tag_is(const char tag[4], const char* name) { return std::memcmp(tag, name, 4) == 0; }

// ---- Motions ----

// A motion's kind: the channels its type has keys for, in the order its rows hold them, a position, an angle or a
// quaternion, and a scale (bind_motion_channel_samplers, MotionContext.cpp:251-275), and each channel's key. The
// keys are numbers only, so the host's types lay them out as the console's.
struct MotionKind {
    uint16_t type;
    uint32_t channels;
    uint32_t key_size[3];
    const sl_schema_target* root;
};

static_assert(sizeof(NJS_MKEY_F) == 16 && sizeof(NJS_MKEY_A) == 16 && sizeof(NJS_MKEY_QUAT) == 20,
              "a motion's keys are 32-bit numbers, laid out alike on the console and on the host");
constexpr uint32_t key_f = sizeof(NJS_MKEY_F);
constexpr uint32_t key_a = sizeof(NJS_MKEY_A);
constexpr uint32_t key_quat = sizeof(NJS_MKEY_QUAT);

constexpr sl_schema_target target_of(sl_schema_target_kind kind, const sl_schema_type* type, uint64_t count,
                                     const sl_schema_target* next) {
    sl_schema_target target{};
    target.kind = kind;
    target.type = type;
    target.count.kind = SL_SCHEMA_COUNT_CONSTANT;
    target.count.value = count;
    target.next = next;
    return target;
}

constexpr sl_schema_target root_of(const sl_schema_type* type) {
    return target_of(SL_SCHEMA_TARGET_STRUCT, type, 1, nullptr);
}

constexpr sl_schema_target motion2_root = root_of(&preburst_NjsMotion2_type);
constexpr sl_schema_target motion3_root = root_of(&preburst_NjsMotion3_type);
constexpr sl_schema_target object_root = root_of(&preburst_NjsChunkObject_type);
constexpr sl_schema_target texture_list_root = root_of(&preburst_NjsTexList_type);

// One of a shape file's sample sets: the 7 shapes of a body or a head the maker blends between (bind_body_shape_nodes,
// bind_head_shape_nodes, TCMCharacter.cpp:438-453), each an object tree.
constexpr sl_schema_target shape_sample_set = target_of(SL_SCHEMA_TARGET_PTR, nullptr, 7, &object_root);

// The disc's motions are of these four kinds; Ninja defines more, which no file on it uses.
constexpr MotionKind motion_kinds[] = {
    {NJD_MTYPE_POS_0 | NJD_MTYPE_ANG_1, 2, {key_f, key_a, 0}, &motion2_root},
    {NJD_MTYPE_POS_0 | NJD_MTYPE_ANG_1 | NJD_MTYPE_SCL_2, 3, {key_f, key_a, key_f}, &motion3_root},
    {NJD_MTYPE_POS_0 | NJD_MTYPE_QUAT_1, 2, {key_f, key_quat, 0}, &motion2_root},
    {NJD_MTYPE_POS_0 | NJD_MTYPE_QUAT_1 | NJD_MTYPE_SCL_2, 3, {key_f, key_quat, key_f}, &motion3_root},
};

// An NMDM body's kind, from NJS_MOTION's type and inp_fn, whose bits under its interpolation's 0xC0 are the rows'
// channels (select_motion_sampler, MotionContext.cpp:137-150). nullptr, with error set, for a kind not in the table.
const MotionKind* motion_kind(const uint8_t* body, uint32_t size, std::string& error) {
    if (size < PREBURST_NJSMOTION2_CONSOLE_SIZE) {
        error = "an NMDM of " + std::to_string(size) + " bytes, shorter than its NJS_MOTION";
        return nullptr;
    }
    const uint16_t type = load16(body + 8, Order::console);
    const uint16_t inp_fn = load16(body + 0xA, Order::console);
    const uint32_t channels = inp_fn & ~0xC0u;
    for (const MotionKind& kind : motion_kinds) {
        if (kind.type != type)
            continue;
        if (channels != kind.channels) {
            error = "a motion of type " + hex(type) + " with " + std::to_string(channels) + " channels in inp_fn " +
                    hex(inp_fn) + ", where its type has keys for " + std::to_string(kind.channels);
            return nullptr;
        }
        return &kind;
    }
    error = "a motion of type " + hex(type) + ", a kind no file on the disc was found to use";
    return nullptr;
}

// ---- One body's walk ----

// A chunk list a model names, which only the Ninja kit reads the length of.
struct List {
    sl_ninja_list kind;
    size_t bytes;
};

// What the count functions are told, and what they find.
struct BodyWalk {
    const MotionKind* motion = nullptr; // an NMDM's kind
    std::map<uint64_t, List> lists;     // by console offset
    std::string why;                    // why a count failed
};

const char* list_name(sl_ninja_list kind) { return kind == SL_NINJA_LIST_VERTEX ? "vertex list" : "polygon list"; }

int count_list(BodyWalk& walk, const sl_schema_call_query& query, sl_ninja_list kind, size_t element, uint64_t& count) {
    if (query.target_offset >= query.console_size) {
        walk.why = std::string("a ") + list_name(kind) + " at " + hex(query.target_offset) + ", past the body's end";
        return 0;
    }
    size_t bytes = 0;
    const sl_result result = sl_ninja_chunk_list_size(query.console + query.target_offset,
                                                      query.console_size - query.target_offset, kind, &bytes);
    if (result != SL_OK) {
        walk.why = std::string("the ") + list_name(kind) + " at " + hex(query.target_offset) + " fails at its chunk " +
                   hex(query.target_offset + bytes) + ": " + sl_result_string(result);
        return 0;
    }
    const auto [at, added] = walk.lists.try_emplace(query.target_offset, List{kind, bytes});
    if (!added && (at->second.kind != kind || at->second.bytes != bytes)) {
        walk.why = "the bytes at " + hex(query.target_offset) + " are both a vertex list and a polygon list";
        return 0;
    }
    count = bytes / element;
    return 1;
}

int count_vertex_list(void* user, const sl_schema_call_query* query, uint64_t* count) {
    return count_list(*static_cast<BodyWalk*>(user), *query, SL_NINJA_LIST_VERTEX, 4, *count);
}

int count_polygon_list(void* user, const sl_schema_call_query* query, uint64_t* count) {
    return count_list(*static_cast<BodyWalk*>(user), *query, SL_NINJA_LIST_POLYGON, 2, *count);
}

// A channel's keys: its row's nb keys of the size the motion's kind gives the channel, counted in 32-bit words.
int count_motion_keys(void* user, const sl_schema_call_query* query, uint64_t* count) {
    BodyWalk& walk = *static_cast<BodyWalk*>(user);
    const MotionKind* kind = walk.motion;
    const bool two = query->holder == &preburst_NjsMData2_type;
    if (kind == nullptr || query->holder_host == nullptr || (!two && query->holder != &preburst_NjsMData3_type)) {
        walk.why = "motion keys outside a motion's row";
        return 0;
    }
    const uint64_t channel = (query->pointer_offset - query->holder_offset) / 4;
    if (channel >= kind->channels) {
        walk.why = "a key pointer past its row's channels, at " + hex(query->pointer_offset);
        return 0;
    }
    const uint32_t nb = two ? static_cast<const NJS_MDATA2*>(query->holder_host)->nb[channel]
                            : static_cast<const NJS_MDATA3*>(query->holder_host)->nb[channel];
    if (nb == 0) {
        walk.why = "the row at " + hex(query->holder_offset) + " points channel " + std::to_string(channel) +
                   " at keys, at " + hex(query->target_offset) + ", but counts none";
        return 0;
    }
    *count = uint64_t{nb} * kind->key_size[channel] / 4;
    return 1;
}

// What a Ninja walk lays out: the host's bytes, the offsets of its pointers, ascending, and its root's.
struct NinjaWalked {
    Bytes data;
    std::vector<uint64_t> slots;
    uint64_t root = 0;
};

// The size bytes of console data laid out at the host's sizes from the root at root_offset, whose target is root, by
// sonarlib's schema walker with importer/preburst.schema's Ninja structures: each chunk list and each motion's keys
// counted for the walk, and each chunk list then put in the host's order by the Ninja kit. slots are the data's
// pointers, each an offset in it; motion is an NMDM's kind, or nullptr for data without motions; end_alignment is what
// the data's end is padded to. false, with error set, for a walk that fails its checks or a list that is not one of its
// objects.
bool ninja_walk(const uint8_t* data, size_t size, const std::vector<uint32_t>& slots, uint32_t root_offset,
                const sl_schema_target& root, const MotionKind* motion, uint32_t end_alignment, NinjaWalked& out,
                std::string& error) {
    BodyWalk state;
    state.motion = motion;
    const sl_schema_call calls[] = {
        {"ninja_vertex_list", count_vertex_list, &state},
        {"ninja_polygon_list", count_polygon_list, &state},
        {"ninja_motion_keys", count_motion_keys, &state},
    };
    sl_schema_walk_desc desc{};
    desc.console = data;
    desc.console_size = size;
    desc.slots = slots.data();
    desc.slot_count = slots.size();
    desc.root = root_offset;
    desc.root_target = &root;
    desc.calls = calls;
    desc.call_count = sizeof calls / sizeof calls[0];
    desc.alignment = body_alignment;
    desc.end_alignment = end_alignment;
    sl_schema_walk_out walked{};
    const sl_schema_walk_result result = sl_schema_walk(&desc, &walked);
    if (result != SL_SCHEMA_WALK_OK) {
        error = std::string("schema walk fails: ") + sl_schema_walk_result_string(result) + ", at byte " +
                hex(walked.error_offset);
        if (walked.error_type != nullptr)
            error += std::string(", a ") + walked.error_type;
        if (walked.error_field != nullptr)
            error += std::string(", ") + walked.error_field;
        if (result == SL_SCHEMA_WALK_CALL_FAILED && !state.why.empty())
            error += ": " + state.why;
        return false;
    }
    const auto* host = static_cast<const uint8_t*>(walked.host);
    out.data.assign(host, host + walked.host_size);
    out.slots.assign(walked.slots, walked.slots + walked.slot_count);
    out.root = walked.root;
    // The walker swapped each list's words as words of one size. The kit puts each chunk in the host's order by its
    // own layout instead, from the console's bytes, as the game's dispatchers and the maker's blend read them.
    uint64_t end = 0;
    size_t object = 0;
    bool listed = true;
    for (const auto& [offset, list] : state.lists) {
        if (offset < end) {
            error = "the " + std::string(list_name(list.kind)) + " at " + hex(offset) +
                    " begins inside the list before it, which the kit would put in the host's order twice";
            listed = false;
            break;
        }
        end = offset + list.bytes;
        while (object < walked.object_count &&
               walked.objects[object].console + walked.objects[object].console_size <= offset)
            ++object;
        const sl_schema_walk_object* in = object < walked.object_count ? &walked.objects[object] : nullptr;
        if (in == nullptr || in->kind != SL_SCHEMA_TARGET_SCALAR || in->console > offset ||
            end > in->console + in->console_size) {
            error =
                "the " + std::string(list_name(list.kind)) + " at " + hex(offset) + " is not one of the walk's lists";
            listed = false;
            break;
        }
        uint8_t* at = out.data.data() + in->host + (offset - in->console);
        std::memcpy(at, data + offset, list.bytes);
        size_t bytes = 0;
        if (sl_ninja_chunk_list_to_host(at, list.bytes, list.kind, &bytes) != SL_OK || bytes != list.bytes) {
            error =
                "the " + std::string(list_name(list.kind)) + " at " + hex(offset) + " is not put in the host's order";
            listed = false;
            break;
        }
    }
    sl_schema_walk_free(&walked);
    return listed;
}

// The host's body for one chunk: its tag, its console body and its console slots.
bool host_body(const char tag[4], const uint8_t* body, uint32_t size, const std::vector<uint32_t>& slots, Bytes& out,
               std::vector<uint32_t>& host_slots, std::string& error) {
    const sl_schema_target* root = nullptr;
    const MotionKind* motion = nullptr;
    if (tag_is(tag, "NJCM")) {
        root = &object_root;
    } else if (tag_is(tag, "NJTL")) {
        root = &texture_list_root;
    } else if (tag_is(tag, "NMDM")) {
        motion = motion_kind(body, size, error);
        if (motion == nullptr)
            return false;
        root = motion->root;
    } else if (tag_is(tag, "GJCM") || tag_is(tag, "GJTL")) {
        error = "a Ginja " + tag_text(tag) + ", which step 16b converts";
        return false;
    } else if (tag_is(tag, "NSSM")) {
        error = "a shape motion, NSSM, which step 16d converts";
        return false;
    } else {
        error = "a chunk of tag " + tag_text(tag) + ", which no converter knows";
        return false;
    }
    NinjaWalked walked;
    std::string why;
    if (!ninja_walk(body, size, slots, 0, *root, motion, body_alignment, walked, why)) {
        error = "the " + tag_text(tag) + "'s " + why;
        return false;
    }
    out = std::move(walked.data);
    host_slots.clear();
    for (const uint64_t slot : walked.slots) {
        uintptr_t value = 0;
        if (slot % 4 != 0 || slot > UINT32_MAX || slot > out.size() || out.size() - slot < sizeof value) {
            error = "the host's slot " + hex(slot) + " is not a word the POF0 can list in the body";
            return false;
        }
        std::memcpy(&value, out.data() + slot, sizeof value);
        if (value == 0 || value >= out.size()) {
            error = "the host's pointer at " + hex(slot) + " holds " + hex(value) + ", not an offset in its body";
            return false;
        }
        host_slots.push_back(static_cast<uint32_t>(slot));
    }
    // A whole number of words, so the POF0 after it starts on one.
    out.resize((out.size() + 3) / 4 * 4, 0);
    if (out.size() > UINT32_MAX) {
        error = "the host's " + tag_text(tag) + " is larger than a chunk's size holds";
        return false;
    }
    return true;
}

// The chunk at offset in data and the POF0 after it, read and laid out for the host onto out. false, with error set,
// for a chunk that passes the data's end, one with no POF0 after it, or a body that fails its walk.
bool host_chunk(const uint8_t* data, size_t size, size_t offset, Bytes& out, NinjaChunk& chunk, std::string& error) {
    sl_ninja_chunk read;
    if (!sl_ninja_chunk_at(data, size, offset, &read)) {
        error = "the chunk at " + hex(offset) + " passes the data's end, " + hex(size);
        return false;
    }
    sl_ninja_chunk pof0;
    if (!sl_ninja_chunk_at(data, size, read.next, &pof0) || !tag_is(pof0.tag, "POF0")) {
        error = "the " + tag_text(read.tag) + " at " + hex(offset) + " has no POF0 after it";
        return false;
    }
    const uint8_t* body = static_cast<const uint8_t*>(read.body);
    uint32_t count = 0;
    sl_result result = sl_ninja_pof0_read(data + read.next, size - read.next, nullptr, 0, &count);
    std::vector<uint32_t> listed(count);
    if (result == SL_OK)
        result = sl_ninja_pof0_read(data + read.next, size - read.next, listed.data(), count, &count);
    if (result != SL_OK) {
        error = "the POF0 of the " + tag_text(read.tag) + " at " + hex(offset) + ": " + sl_result_string(result);
        return false;
    }
    // A listed slot the console's loader finds 0 it leaves NULL (ScreenSpriteDraw.cpp:444-447,
    // TextureLoad.cpp:590-591), and to the walker a listed 0 is the body's first byte, so those slots are dropped.
    std::vector<uint32_t> slots;
    slots.reserve(listed.size());
    for (const uint32_t slot : listed) {
        if (slot > read.size || read.size - slot < 4) {
            error = "the POF0 of the " + tag_text(read.tag) + " at " + hex(offset) + " lists " + hex(slot) +
                    ", past its body of " + hex(read.size) + " bytes";
            return false;
        }
        if (load32(body + slot, Order::console) != 0)
            slots.push_back(slot);
    }
    Bytes host;
    std::vector<uint32_t> host_slots;
    std::string why;
    if (!host_body(read.tag, body, read.size, slots, host, host_slots, why)) {
        error = "the chunk at " + hex(offset) + ": " + why;
        return false;
    }
    size_t table = 0;
    if (sl_ninja_pof0_write(host_slots.data(), static_cast<uint32_t>(host_slots.size()), nullptr, 0, &table) != SL_OK) {
        error = "the host's POF0 of the " + tag_text(read.tag) + " at " + hex(offset) + " cannot be written";
        return false;
    }
    std::memcpy(chunk.tag, read.tag, 4);
    chunk.host = out.size();
    out.insert(out.end(), read.tag, read.tag + 4);
    const size_t size_at = out.size();
    out.resize(size_at + 4);
    sl_store_le32(out.data() + size_at, static_cast<uint32_t>(host.size()));
    out.insert(out.end(), host.begin(), host.end());
    const size_t table_at = out.size();
    out.resize(table_at + table);
    size_t written = 0;
    if (sl_ninja_pof0_write(host_slots.data(), static_cast<uint32_t>(host_slots.size()), out.data() + table_at, table,
                            &written) != SL_OK ||
        written != table) {
        error = "the host's POF0 of the " + tag_text(read.tag) + " at " + hex(offset) + " cannot be written";
        return false;
    }
    chunk.console = offset;
    chunk.console_end = pof0.next;
    return true;
}

// The relocatable data's end, where its table begins (importer/relocs.cpp).
constexpr uint32_t rel_end_alignment = 32;

} // namespace

bool host_ninja_chunks(const uint8_t* data, size_t size, size_t bound, size_t most, NinjaChunks& out,
                       std::string& error) {
    out = NinjaChunks{};
    for (size_t at = 0; at < bound && out.chunks.size() < most;) {
        NinjaChunk chunk;
        if (!host_chunk(data, size, at, out.data, chunk, error))
            return false;
        out.chunks.push_back(chunk);
        at = chunk.console_end;
    }
    return true;
}

bool host_shape_samples(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    Relocatable table;
    if (!read_inline(file, size, Order::console, table, error))
        return false;
    // The root's sets: the body's and each head's, its words one after the other up to the first no slot lists.
    const uint32_t root = table.trailer.root_offset;
    uint64_t sets = 0;
    for (auto at = std::lower_bound(table.slots.begin(), table.slots.end(), uint64_t{root});
         at != table.slots.end() && *at == root + 4 * sets; ++at)
        ++sets;
    if (sets < 2) {
        error = "a root of " + std::to_string(sets) + " sample sets, where the maker reads the body's and a head's";
        return false;
    }
    const sl_schema_target samples = target_of(SL_SCHEMA_TARGET_PTR, nullptr, sets, &shape_sample_set);
    // read_inline keeps each slot below the table's offset, a 32-bit word.
    std::vector<uint32_t> slots;
    slots.reserve(table.slots.size());
    for (const uint64_t slot : table.slots)
        slots.push_back(static_cast<uint32_t>(slot));
    NinjaWalked walked;
    std::string why;
    if (!ninja_walk(file, table.trailer.reloc_offset, slots, root, samples, nullptr, rel_end_alignment, walked, why)) {
        error = "the samples' " + why;
        return false;
    }
    // load_creation_shape_rel reads the file into a buffer of its size where it passes the console's 0x44000 bytes
    // (override/load_creation_shape_rel.cpp), as plFsmp.rel and plJsmp.rel do on the host.
    return write_inline(walked.data.data(), walked.data.size(), walked.slots, walked.root, table.trailer, Order::host,
                        out, error);
}

sl_result convert_shape_samples(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_shape_samples(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

} // namespace preburst_import
