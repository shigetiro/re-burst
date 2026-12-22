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
#include <cstring>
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
constexpr sl_schema_target packed_motion_root = root_of(&preburst_PackedMotion_type);
constexpr sl_schema_target packed_motion3_root = root_of(&preburst_PackedMotion3_type);
constexpr sl_schema_target shape_motion_root = root_of(&preburst_NjsShapeMotion_type);
constexpr sl_schema_target object_root = root_of(&preburst_NjsChunkObject_type);
constexpr sl_schema_target texture_list_root = root_of(&preburst_NjsTexList_type);
constexpr sl_schema_target ginja_object_root = root_of(&preburst_GinjaObject_type);
constexpr sl_schema_target scene_root = root_of(&preburst_SceneMaterialFile_type);
constexpr sl_schema_target scene2_root = root_of(&preburst_SceneMaterialFile2_type);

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

// A shape motion's kind, the only one the disc holds: keys for the vertices and for the normals, two channels a row
// (sample_shape_vertices, ShapeMotionDraw.cpp:72-106).
constexpr uint16_t shape_type = NJD_MTYPE_VERT_4 | NJD_MTYPE_NORM_5;
constexpr uint32_t shape_channels = 2;

// Whether an NSSM body is of that kind, from NJS_MOTION's type and inp_fn as an NMDM's are read (bind_shape_motion,
// ShapeMotionDraw.cpp:269-276). false, with error set, for another.
bool shape_motion_kind(const uint8_t* body, uint32_t size, std::string& error) {
    if (size < PREBURST_NJSSHAPEMOTION_CONSOLE_SIZE) {
        error = "an NSSM of " + std::to_string(size) + " bytes, shorter than its NJS_MOTION";
        return false;
    }
    const uint16_t type = load16(body + 8, Order::console);
    const uint16_t inp_fn = load16(body + 0xA, Order::console);
    const uint32_t channels = inp_fn & ~0xC0u;
    if (type != shape_type) {
        error = "a shape motion of type " + hex(type) + ", a kind no file on the disc was found to use";
        return false;
    }
    if (channels != shape_channels) {
        error = "a shape motion of type " + hex(type) + " with " + std::to_string(channels) + " channels in inp_fn " +
                hex(inp_fn) + ", where its type has keys for " + std::to_string(shape_channels);
        return false;
    }
    return true;
}

// ---- One body's walk ----

// A scene's motions' rows, by each motion's console offset: one row for each node a play of the motion steps, the most
// of the objects that play it (scene_checks).
using SceneRows = std::map<uint64_t, uint64_t>;

// A chunk list a model names, which only the Ninja kit reads the length of.
struct List {
    sl_ninja_list kind;
    size_t bytes;
};

// What the count functions are told, and what they find.
struct BodyWalk {
    const MotionKind* motion = nullptr; // an NMDM's kind
    // A scene's: each motion's rows by its console offset (scene_checks), and each motion's kind by its rows', 3, 7 or
    // 0x2001 (SceneMotion).
    const SceneRows* scene = nullptr;
    std::map<uint64_t, List> lists; // by console offset
    std::vector<uint64_t> displays; // each Ginja display list's console offset, as the walk counts them
    std::string why;                // why a count failed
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
    const bool quat = query->holder == &preburst_NjsMData2Quat_type;
    const bool two = quat || query->holder == &preburst_NjsMData2_type;
    // A scene's motions are of type 3, 7 or 0x2001 alone (host_scene), whose rows are two channels, three, or two of a
    // position and a quaternion (SceneMotion).
    const MotionKind* kind = walk.scene != nullptr ? &motion_kinds[quat ? 2 : two ? 0 : 1] : walk.motion;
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

// A shape motion's keys of one channel, the vertices' or the normals': its row's nb of NJS_MKEY_P.
int count_shape_keys(void* user, const sl_schema_call_query* query, uint64_t* count) {
    BodyWalk& walk = *static_cast<BodyWalk*>(user);
    if (query->holder != &preburst_NjsShapeRow_type || query->holder_host == nullptr) {
        walk.why = "shape keys outside a shape motion's row";
        return 0;
    }
    const uint64_t channel = (query->pointer_offset - query->holder_offset) / 4;
    if (channel >= shape_channels) {
        walk.why = "a key pointer past its row's channels, at " + hex(query->pointer_offset);
        return 0;
    }
    const uint32_t nb = static_cast<const NJS_MDATA2*>(query->holder_host)->nb[channel];
    if (nb == 0) {
        walk.why = "the row at " + hex(query->holder_offset) + " points channel " + std::to_string(channel) +
                   " at keys, at " + hex(query->target_offset) + ", but counts none";
        return 0;
    }
    *count = nb;
    return 1;
}

// A scene motion's rows: one for each node the plays of its objects step, which scene_checks counted from their trees.
int count_scene_motion_rows(void* user, const sl_schema_call_query* query, uint64_t* count) {
    BodyWalk& walk = *static_cast<BodyWalk*>(user);
    if (walk.scene == nullptr || query->holder != &preburst_SceneMotion_type) {
        walk.why = "a scene motion's rows outside a scene's motion";
        return 0;
    }
    const auto rows = walk.scene->find(query->holder_offset);
    if (rows == walk.scene->end()) {
        walk.why = "the motion at " + hex(query->holder_offset) + " is no animated object's";
        return 0;
    }
    *count = rows->second;
    return 1;
}

// ---- Ginja's models ----

// A draw record's display list: display_list_size bytes, whole 32-byte blocks as GXCallDisplayList reads them
// (GinjaMaterial.cpp:478).
int count_ginja_display_list(void* user, const sl_schema_call_query* query, uint64_t* count) {
    BodyWalk& walk = *static_cast<BodyWalk*>(user);
    if (query->holder != &preburst_GinjaDrawRecord_type || query->holder_host == nullptr) {
        walk.why = "a display list outside a draw record";
        return 0;
    }
    const u32 size = static_cast<const GinjaDrawRecord*>(query->holder_host)->display_list_size;
    if (size == 0 || size % sizeof(GinjaDisplayBlock) != 0) {
        walk.why = "the draw record at " + hex(query->holder_offset) + " gives its display list " +
                   std::to_string(size) + " bytes, not whole 32-byte blocks";
        return 0;
    }
    *count = size / sizeof(GinjaDisplayBlock);
    walk.displays.push_back(query->target_offset);
    return 1;
}

// A vertex array's data: count vertices of stride bytes, the size its pad_0C holds on the disc.
int count_ginja_vertex_data(void* user, const sl_schema_call_query* query, uint64_t* count) {
    BodyWalk& walk = *static_cast<BodyWalk*>(user);
    if (query->holder != &preburst_GinjaVertexArray_type || query->holder_host == nullptr) {
        walk.why = "vertex data outside a vertex array";
        return 0;
    }
    const auto& array = *static_cast<const GinjaVertexArray*>(query->holder_host);
    const uint32_t bytes = uint32_t{array.stride} * array.count;
    if (bytes == 0 || array.size != bytes) {
        walk.why = "the vertex array at " + hex(query->holder_offset) + " gives " + std::to_string(array.count) +
                   " vertices of " + std::to_string(array.stride) + " bytes and its word at 0xC " +
                   std::to_string(array.size);
        return 0;
    }
    *count = bytes;
    return 1;
}

// What a Ninja walk lays out: the host's bytes, the offsets of its pointers, ascending, and its root's.
struct NinjaWalked {
    Bytes data;
    std::vector<uint64_t> slots;
    uint64_t root = 0;
    size_t align = 1; // the largest alignment of its objects
    // The walk's objects, ascending: where each console object lies in data, for the compiles' offsets
    // (importer/models.cpp).
    std::vector<sl_schema_walk_object> objects;
    // A scene's gaps, ascending: the runs of the console's bytes its root does not reach, and where each lies in data,
    // as many bytes of rel_gap_fill.
    std::vector<sl_schema_walk_gap> gaps;
};

// The size bytes of console data laid out at the host's sizes from the root at root_offset, whose target is root, by
// sonarlib's schema walker with importer/preburst.schema's Ninja structures: each chunk list and each motion's and
// shape motion's keys counted for the walk, and each chunk list then put in the host's order by the Ninja kit. slots
// are the data's pointers, each an offset in it; motion is an NMDM's kind, or nullptr for data without motions, for a
// shape motion or for a scene's, whose motions are each of kind 3, 7 or 0x2001 by their rows; scene is a scene's
// motions' rows, or nullptr for other data; end_alignment is what the data's end is padded to. false, with error set,
// for a walk that fails its checks or a list that is not one of its objects.
//
// The console's tools put each Ginja display list on 32 bytes, as GXCallDisplayList reads one, and leave the bytes
// before it, after the object before, as their buffer held them: fe_obj_sekigai4m_moto.gj has 74 0B 00 00 07 00 00 80
// in the 20 bytes between its last parameters and its first display list (bm_obj_jungle_nokogiri.bml). The game never
// reads those bytes, which no pointer reaches. When the walk refuses bytes no object covers that start less than 32
// bytes before a display list on 32 bytes, they are zeroed up to it, in a copy, for the walk, which takes only zeros as
// padding, and the walk is made again; bytes that one of its objects then covers are refused as they were.
//
// A scene is walked by sl_schema_walk_gaps, which keeps the bytes its root does not reach where they lie, as gaps of
// rel_gap_fill: 156 of the disc's scenes hold whole models that no section's object names, with pointers of their own
// (docs/architecture.md, The scenes' gaps). A pointer of a reached object that the schema does not name, or a pointer
// to bytes it gives another type, fails the walk as it fails sl_schema_walk. A gap of fewer than 32 bytes with no
// pointer in it that ends at a reached display list on 32 bytes is a display list's slack: it is zeroed as above and
// the walk made again, so out.gaps holds only data the root does not reach.
bool ninja_walk(const uint8_t* data, size_t size, const std::vector<uint32_t>& slots, uint32_t root_offset,
                const sl_schema_target& root, const MotionKind* motion, const SceneRows* scene, uint32_t end_alignment,
                NinjaWalked& out, std::string& error) {
    BodyWalk state;
    const sl_schema_call calls[] = {
        {"ninja_vertex_list", count_vertex_list, &state},
        {"ninja_polygon_list", count_polygon_list, &state},
        {"ninja_motion_keys", count_motion_keys, &state},
        {"ninja_shape_keys", count_shape_keys, &state},
        {"scene_motion_rows", count_scene_motion_rows, &state},
        {"ginja_display_list", count_ginja_display_list, &state},
        {"ginja_vertex_data", count_ginja_vertex_data, &state},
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
    Bytes cleared;                                    // data with each display list's slack zeroed, once one is
    std::vector<std::pair<uint64_t, uint64_t>> slack; // the ranges zeroed, [from, to)
    constexpr uint64_t display_alignment = alignof(GinjaDisplayBlock);
    sl_schema_walk_out walked{};
    sl_schema_walk_result result = SL_SCHEMA_WALK_OK;
    sl_schema_walk_gap* gaps = nullptr;
    size_t gap_count = 0;
    const auto clear = [&](uint64_t from, uint64_t to) {
        if (cleared.empty()) {
            cleared.assign(data, data + size);
            desc.console = cleared.data();
        }
        std::memset(cleared.data() + from, 0, to - from);
        slack.emplace_back(from, to);
    };
    for (;;) {
        state = BodyWalk{};
        state.motion = motion;
        state.scene = scene;
        if (scene != nullptr) {
            result = sl_schema_walk_gaps(&desc, rel_gap_fill, &walked, &gaps, &gap_count);
            if (result != SL_SCHEMA_WALK_OK)
                break;
            std::sort(state.displays.begin(), state.displays.end());
            const size_t before = slack.size();
            for (size_t i = 0; i < gap_count; ++i) {
                const uint64_t from = gaps[i].console;
                const uint64_t to = from + gaps[i].size;
                const auto slot = std::lower_bound(slots.begin(), slots.end(), from);
                if (to - from < display_alignment && to % display_alignment == 0 &&
                    (slot == slots.end() || *slot >= to) &&
                    std::binary_search(state.displays.begin(), state.displays.end(), to))
                    clear(from, to);
            }
            if (slack.size() == before)
                break;
            sl_schema_walk_gaps_free(gaps, gap_count);
            sl_schema_walk_free(&walked);
            gaps = nullptr;
            gap_count = 0;
            continue;
        }
        result = sl_schema_walk(&desc, &walked);
        if (result != SL_SCHEMA_WALK_UNCOVERED_BYTE)
            break;
        const uint64_t from = walked.error_offset;
        uint64_t to = UINT64_MAX;
        for (const uint64_t display : state.displays)
            if (display > from && display < to)
                to = display;
        if (to == UINT64_MAX || to - from >= display_alignment || to % display_alignment != 0 ||
            (!slack.empty() && slack.back().second >= to))
            break;
        clear(from, to);
    }
    out.gaps.assign(gaps, gaps + gap_count);
    sl_schema_walk_gaps_free(gaps, gap_count);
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
    for (const auto& [from, to] : slack)
        for (size_t i = 0; i < walked.object_count; ++i)
            if (walked.objects[i].console < to && walked.objects[i].console + walked.objects[i].console_size > from) {
                error = "schema walk fails: the slack before the display list at " + hex(to) + ", from " + hex(from) +
                        ", holds bytes of the object at " + hex(walked.objects[i].console);
                sl_schema_walk_free(&walked);
                return false;
            }
    data = desc.console;
    const auto* host = static_cast<const uint8_t*>(walked.host);
    out.data.assign(host, host + walked.host_size);
    out.slots.assign(walked.slots, walked.slots + walked.slot_count);
    out.root = walked.root;
    out.align = walked.host_align;
    out.objects.assign(walked.objects, walked.objects + walked.object_count);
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
bool host_body(const char tag[4], const uint8_t* body, uint32_t size, const std::vector<uint32_t>& slots,
               NinjaMotions motions, Bytes& out, std::vector<uint32_t>& host_slots, std::string& error) {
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
        if (motions == NinjaMotions::packed) {
            if (motion != &motion_kinds[0] && motion != &motion_kinds[1]) {
                error = "a motion of type " + hex(motion->type) +
                        " where its reader samples packed rotation, of type 3 or 7";
                return false;
            }
            // The rows' keys run up to the next object the walk finds, as a motion list's do (PackedMotion,
            // PackedMotion3).
            root = motion == &motion_kinds[0] ? &packed_motion_root : &packed_motion3_root;
            motion = nullptr;
        }
    } else if (tag_is(tag, "GJCM")) {
        // The readers take a GJCM as an NJCM and a GJTL as an NJTL (ScreenSpriteDraw.cpp:351-361,
        // TextureLoad.cpp:502-512).
        root = &ginja_object_root;
    } else if (tag_is(tag, "GJTL")) {
        root = &texture_list_root;
    } else if (tag_is(tag, "NSSM")) {
        // A shape motion's keys are pointers to floats, which no reader samples packed: laid out alike for either
        // reading of the archive's other motions.
        if (!shape_motion_kind(body, size, error))
            return false;
        root = &shape_motion_root;
    } else {
        error = "a chunk of tag " + tag_text(tag) + ", which no converter knows";
        return false;
    }
    NinjaWalked walked;
    std::string why;
    if (!ninja_walk(body, size, slots, 0, *root, motion, nullptr, body_alignment, walked, why)) {
        error = "the " + tag_text(tag) + "'s " + why;
        return false;
    }
    out = std::move(walked.data);
    const unsigned char* const out_bytes = out.data();
    host_slots.clear();
    for (const uint64_t slot : walked.slots) {
        uintptr_t value = 0;
        if (slot % 4 != 0 || slot > UINT32_MAX || slot > out.size() || out.size() - slot < sizeof value) {
            error = "the host's slot " + hex(slot) + " is not a word the POF0 can list in the body";
            return false;
        }
        std::memcpy(&value, out_bytes + slot, sizeof value);
        // The body's end is an offset in it too: an empty list's pointer, past its last element, as
        // fe_obj_monitor_dai.gj's GJTL of no textures points at its body's end (bm_obj_boss8_monitor.bml).
        if (value == 0 || value > out.size()) {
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
    // A model's body, for the compile (importer/models.cpp).
    if (ModelSink* sink = model_sink(); sink != nullptr && (root == &object_root || root == &ginja_object_root))
        sink->unit(ModelUnit{UnitKind::chunk, body, size, &slots, &walked.objects, &out});
    return true;
}

// The chunk at offset in data and the POF0 after it, read and laid out for the host onto out. false, with error set,
// for a chunk that passes the data's end, one with no POF0 after it, or a body that fails its walk.
bool host_chunk(const uint8_t* data, size_t size, size_t offset, NinjaMotions motions, Bytes& out, NinjaChunk& chunk,
                std::string& error) {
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
    if (!host_body(read.tag, body, read.size, slots, motions, host, host_slots, why)) {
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
                       std::string& error, NinjaMotions motions) {
    out = NinjaChunks{};
    for (size_t at = 0; at < bound && out.chunks.size() < most;) {
        NinjaChunk chunk;
        if (!host_chunk(data, size, at, motions, out.data, chunk, error))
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
    if (!ninja_walk(file, table.trailer.reloc_offset, slots, root, samples, nullptr, nullptr, rel_end_alignment, walked,
                    why)) {
        error = "the samples' " + why;
        return false;
    }
    // load_creation_shape_rel reads the file into a buffer of its size where it passes the console's 0x44000 bytes
    // (override/load_creation_shape_rel.cpp), as plFsmp.rel and plJsmp.rel do on the host.
    if (!write_inline(walked.data.data(), walked.data.size(), walked.slots, walked.root, table.trailer, Order::host,
                      out, error))
        return false;
    if (ModelSink* sink = model_sink())
        sink->unit(ModelUnit{UnitKind::rel, file, table.trailer.reloc_offset, &slots, &walked.objects, &out});
    return true;
}

bool host_ninja_file(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    // LoadBinModelCallBack reads chunks from the file's start while one starts before its size (BmlResource.cpp:
    // 414-450), so every chunk to the file's end is laid out, and a file with bytes after its last POF0 is refused by
    // host_chunk.
    NinjaChunks chunks;
    if (size == 0) {
        error = "an empty file, where the game reads a model";
        return false;
    }
    if (!host_ninja_chunks(file, size, size, SIZE_MAX, chunks, error))
        return false;
    out = std::move(chunks.data);
    return true;
}

uint32_t leading_texture_list(const uint8_t* data, uint32_t size, const std::vector<uint64_t>& slots) {
    const auto listed = [&](uint64_t at) { return std::binary_search(slots.begin(), slots.end(), at); };
    for (const uint64_t slot : slots) {
        if (slot + 8 > size)
            break;
        const uint32_t names = load32(data + slot, Order::console);
        const uint32_t count = load32(data + slot + 4, Order::console);
        if (names >= slot || (slot - names) % 0xC != 0 || (slot - names) / 0xC != count)
            continue;
        bool named = true;
        for (uint32_t i = 0; i < count && named; ++i)
            named = listed(names + uint64_t{i} * 0xC);
        if (named)
            return static_cast<uint32_t>(slot);
    }
    return 0;
}

namespace {

// The console's data from `from` to `to` as a region of its own: each slot between them and each of their words less
// `from`, which every one of them points at or past. false, with error set, for a slot that points below it.
bool cut_region(const uint8_t* data, uint32_t from, uint32_t to, const std::vector<uint64_t>& slots, Bytes& region,
                std::vector<uint32_t>& region_slots, std::string& error) {
    region.assign(data + from, data + to);
    region_slots.clear();
    for (const uint64_t slot : slots) {
        if (slot < from || slot >= to)
            continue;
        const uint32_t word = load32(data + slot, Order::console);
        if (word < from || word >= to) {
            error = "the pointer at " + hex(slot) + " points at " + hex(word) + ", outside its part " + hex(from) +
                    " to " + hex(to);
            return false;
        }
        store32(region.data() + (slot - from), word - from, Order::console);
        region_slots.push_back(static_cast<uint32_t>(slot - from));
    }
    return true;
}

// A host walk's bytes appended to `to` at the walk's alignment: its slots and the pointers in them moved by where it
// lands. Returns its offset in `to`.
uint64_t append_walked(NinjaWalked& to, const NinjaWalked& part) {
    const size_t at = (to.data.size() + part.align - 1) / part.align * part.align;
    to.data.resize(at, 0);
    to.data.insert(to.data.end(), part.data.begin(), part.data.end());
    to.align = std::max(to.align, part.align);
    unsigned char* const dst_bytes = to.data.data();
    for (const uint64_t slot : part.slots) {
        uintptr_t pointer;
        std::memcpy(&pointer, dst_bytes + at + slot, sizeof pointer);
        pointer += at;
        std::memcpy(dst_bytes + at + slot, &pointer, sizeof pointer);
        to.slots.push_back(at + slot);
    }
    return at;
}

} // namespace

bool host_njs_object(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    Relocatable table;
    if (!read_inline(file, size, Order::console, table, error))
        return false;
    // The root is the word create_named_object's caller reads as its NJS_OBJECT* (TObjNpcHHM00, `model =
    // *model_object`; TEffClitical.cpp:53, `draw_chunk_object(*effect_rel)`).
    const uint32_t root = table.trailer.root_offset;
    const uint32_t data_size = table.trailer.reloc_offset;
    if (!std::binary_search(table.slots.begin(), table.slots.end(), uint64_t{root})) {
        error = "a root at " + hex(root) + " that is not a pointer, where the game reads an NJS_OBJECT*";
        return false;
    }
    constexpr sl_schema_target object_pointer = target_of(SL_SCHEMA_TARGET_PTR, nullptr, 1, &object_root);
    // Every file on the disc holds a texture list no pointer reaches before its tree: the list and its names are laid
    // out by a walk of their own, from the list, and the tree by a second from the root, each over its own part.
    const uint32_t list = leading_texture_list(file, data_size, table.slots);
    const uint32_t split = list == 0 ? 0 : list + 8;
    if (split > root) {
        error = "a texture list at " + hex(list) + " that does not end before the root at " + hex(root);
        return false;
    }
    NinjaWalked walked;
    std::string why;
    if (split != 0) {
        Bytes part;
        std::vector<uint32_t> slots;
        if (!cut_region(file, 0, split, table.slots, part, slots, error))
            return false;
        if (!ninja_walk(part.data(), part.size(), slots, list, texture_list_root, nullptr, nullptr, 0, walked, why)) {
            error = "the texture list's " + why;
            return false;
        }
    }
    // The tree's part ends with the root's word, zeros to the data's end after it (the table's 32 bytes), as a part
    // that starts past 0 cannot pad to.
    for (uint32_t at = root + 4; at < data_size; ++at) {
        if (file[at] != 0) {
            error = "bytes after the root's word at " + hex(root);
            return false;
        }
    }
    if (table.slots.back() > root) {
        error = "a pointer at " + hex(table.slots.back()) + ", after the root's word at " + hex(root);
        return false;
    }
    Bytes part;
    std::vector<uint32_t> slots;
    if (!cut_region(file, split, root + 4, table.slots, part, slots, error))
        return false;
    NinjaWalked tree;
    if (!ninja_walk(part.data(), part.size(), slots, root - split, object_pointer, nullptr, nullptr, 0, tree, why)) {
        error = "the object's " + why;
        return false;
    }
    const uint64_t tree_at = append_walked(walked, tree);
    walked.root = tree_at + tree.root;
    // create_named_object reads the file into a buffer of its size (MallocLoadFilePrc.cpp:1286).
    if (!write_inline(walked.data.data(), walked.data.size(), walked.slots, walked.root, table.trailer, Order::host,
                      out, error))
        return false;
    if (ModelSink* sink = model_sink()) {
        // The tree's objects at their places in the file and in the host's data, after the list's.
        std::vector<sl_schema_walk_object> objects = walked.objects;
        for (sl_schema_walk_object object : tree.objects) {
            object.console += split;
            object.host += tree_at;
            objects.push_back(object);
        }
        std::vector<uint32_t> file_slots(table.slots.begin(), table.slots.end());
        sink->unit(ModelUnit{UnitKind::rel, file, data_size, &file_slots, &objects, &out});
    }
    return true;
}

namespace {

// The flags of the disc's objects that hold 0x200, whose first word is an indirect record (TScene.cpp:122-134,
// 1071-1080): importer/preburst.schema's objects name the record by these values, its case lines, and their node
// otherwise, so a scene with another such value is refused before the walk would read its record as a node.
constexpr uint32_t indirect_flags[] = {0x10204, 0x10205, 0x10224, 0x10225, 0x10244, 0x10264, 0x10284, 0x10285, 0x10605};

// The checks the walk cannot make on a scene, on its console bytes before it: an "fmt1" or "fmt2" root, the two formats
// the game knows (scene_format_dispatch_tables, TScene.cpp:61-65; of the disc's 199 scenes 33 are fmt1, 165 fmt2 and
// map_boss01swn.rel neither, a file importer/rules.cpp leaves out).
// Each object whose flags hold 0x200 must hold one of indirect_flags, and its indirect record a NULL effect, which
// init_material_nodes fills from indirect.dat (TScene.cpp:1071-1080). Each motion must be of type 3 with 2 channels,
// 7 with 3 or 0x2001 with 2, the kinds importer/preburst.schema's SceneMotion names. An fmt2 scene's scroll ends in its
// buffer word, which initialize_fmt2_materials fills only when it is NULL (TScene.cpp:910-917), so it must be 0 with no
// slot. data holds size bytes, slots its pointers ascending; fmt2 is set by the root's tag.
//
// rows takes each motion's rows, which the file does not count. An animated object's draw plays its motion on its
// node's tree (draw_ginja_model_with_motion, TScene.cpp:1418,1433; ModelDrawContext.cpp:31-75): a node, its children,
// then its siblings, the first node's too, each stepping to the motion's next row unless its evalflags hold
// NJD_EVAL_SKIP (sample_motion_node_transform, MotionContext.cpp:310-353). So a motion holds a row for each such node
// of the tree it is played on, and the most of its objects' trees where several play it: map_jungle03_00n.rel has two
// motions of two rows that an object of two nodes and one of one node both play. On the disc each motion's rows end
// where the next pointed-at bytes begin (942 motions in 198 scenes), and no node of an animated object's tree holds
// NJD_EVAL_SKIP.
bool scene_checks(const uint8_t* data, size_t size, const std::vector<uint64_t>& slots, uint32_t root, bool& fmt2,
                  SceneRows& rows, std::string& error) {
    const auto listed = [&](uint64_t at) { return std::binary_search(slots.begin(), slots.end(), at); };
    const auto word = [&](uint64_t at) { return load32(data + at, Order::console); };
    // The nodes of the tree at node that take a motion's row; false for a tree that passes the data's end or does not
    // end.
    const auto tree_rows = [&](uint64_t node, uint64_t& count) {
        std::vector<uint64_t> todo{node};
        uint64_t nodes = 0;
        count = 0;
        while (!todo.empty()) {
            const uint64_t at = todo.back();
            todo.pop_back();
            if (at > size || size - at < PREBURST_GINJAOBJECT_CONSOLE_SIZE || ++nodes > size / 4)
                return false;
            if ((word(at) & NJD_EVAL_SKIP) == 0)
                ++count;
            if (listed(at + 0x30))
                todo.push_back(word(at + 0x30));
            if (listed(at + 0x2C))
                todo.push_back(word(at + 0x2C));
        }
        return true;
    };
    if (root > size || size - root < PREBURST_SCENEMATERIALFILE_CONSOLE_SIZE) {
        error = "a root at " + hex(root) + " that passes the data's end";
        return false;
    }
    fmt2 = std::memcmp(data + root, "fmt2", 4) == 0;
    if (!fmt2 && std::memcmp(data + root, "fmt1", 4) != 0) {
        error = "a scene of format " + tag_text(reinterpret_cast<const char*>(data + root)) +
                ", where the game knows fmt1 and fmt2";
        return false;
    }
    const auto sections = static_cast<int16_t>(load16(data + root + 8, Order::console));
    if (sections <= 0 || !listed(root + 0x10)) {
        error = "a root of " + std::to_string(sections) + " sections";
        return false;
    }
    const uint64_t first = word(root + 0x10);
    if (first > size || (size - first) / 0x34 < uint64_t(sections)) {
        error = "sections that pass the data's end";
        return false;
    }
    for (int16_t i = 0; i < sections; ++i) {
        const uint64_t section = first + uint64_t(i) * 0x34;
        struct Run {
            uint64_t pointer, count, stride, flags, motion, uv;
        };
        const Run runs[] = {{0x20, 0x28, 0x10, 0x0C, 0, 0x04}, {0x24, 0x2C, 0x20, 0x1C, 0x04, 0x14}};
        for (const Run& run : runs) {
            const auto count = static_cast<int32_t>(word(section + run.count));
            if (count <= 0 || !listed(section + run.pointer))
                continue;
            const uint64_t objects = word(section + run.pointer);
            if (objects > size || (size - objects) / run.stride < uint64_t(count)) {
                error = "section " + std::to_string(i) + "'s objects pass the data's end";
                return false;
            }
            for (int32_t j = 0; j < count; ++j) {
                const uint64_t object = objects + uint64_t(j) * run.stride;
                const std::string named = "section " + std::to_string(i) + "'s object " + std::to_string(j);
                const uint32_t flags = word(object + run.flags);
                if ((flags & 0x200) != 0) {
                    if (std::find(std::begin(indirect_flags), std::end(indirect_flags), flags) ==
                        std::end(indirect_flags)) {
                        error = named + " has flags " + hex(flags) +
                                ", an indirect record's 0x200 with bits no scene on the disc holds";
                        return false;
                    }
                    if (listed(object)) {
                        const uint64_t record = word(object);
                        if (record > size || size - record < PREBURST_SCENEINDIRECTRECORD_CONSOLE_SIZE) {
                            error = named + "'s indirect record passes the data's end";
                            return false;
                        }
                        if (word(record + 4) != 0 || listed(record + 4)) {
                            error = named + "'s indirect record at " + hex(record) +
                                    " names an effect, which init_material_nodes would keep instead of indirect.dat's";
                            return false;
                        }
                    }
                }
                if (fmt2 && listed(object + run.uv)) {
                    const uint64_t uv = word(object + run.uv);
                    if (uv > size || size - uv < PREBURST_SCENEMATERIALUV2_CONSOLE_SIZE) {
                        error = named + "'s scroll passes the data's end";
                        return false;
                    }
                    if (word(uv + 0x14) != 0 || listed(uv + 0x14)) {
                        error = named + "'s scroll at " + hex(uv) + " holds a buffer, which the game news itself";
                        return false;
                    }
                }
                if (run.motion == 0 || !listed(object + run.motion))
                    continue;
                const uint64_t motion = word(object + run.motion);
                if (motion > size || size - motion < 0xC) {
                    error = "section " + std::to_string(i) + "'s object " + std::to_string(j) +
                            " has a motion past the data's end";
                    return false;
                }
                // The node the motion is played on: the object's, or its indirect record's (TScene.cpp:122-127).
                uint64_t node = object;
                if ((flags & 0x200) != 0 && listed(node))
                    node = word(node);
                uint64_t count = 0;
                if (!listed(node) || !tree_rows(word(node), count)) {
                    error = named + " has a motion and no node, or a tree of nodes that passes the data's end";
                    return false;
                }
                uint64_t& most = rows[motion];
                most = std::max(most, count);
                const uint16_t type = load16(data + motion + 8, Order::console);
                const uint16_t channels = load16(data + motion + 0xA, Order::console) & ~0xC0u;
                if (!((type == 3 && channels == 2) || (type == 7 && channels == 3) ||
                      (type == (NJD_MTYPE_POS_0 | NJD_MTYPE_QUAT_1) && channels == 2))) {
                    error = "the motion at " + hex(motion) + " is of type " + hex(type) + " with " +
                            std::to_string(channels) + " channels, where a scene's are 3 with 2, 7 with 3 or " +
                            "0x2001 with 2";
                    return false;
                }
            }
        }
    }
    return true;
}

// The console's tools leave the bytes after a scene's last texture name, up to the 4 its slot holds, as their buffer
// held them: the city's "o64_s_waku01" has "u01" after its NUL, and each of the disc's 132 scenes with such bytes has
// them after its last name alone. The game never reads the names, which bind_gvm_texture_list binds by index
// (PrsTextureLoad.cpp:77-97), so they are zeroed for the walk, which takes only zeros as padding. A texture list the
// walk would refuse is left as it is, for the walk to name.
void clear_name_slack(Bytes& data, const std::vector<uint64_t>& slots, uint32_t root) {
    const auto listed = [&](uint64_t at) { return std::binary_search(slots.begin(), slots.end(), at); };
    const auto word = [&](uint64_t at) { return load32(data.data() + at, Order::console); };
    const uint64_t size = data.size();
    if (!listed(root + 0x14))
        return;
    const uint64_t list = word(root + 0x14);
    if (list > size || size - list < 8 || !listed(list))
        return;
    const uint64_t names = word(list);
    const uint64_t count = word(list + 4);
    if (names > size || (size - names) / 0xC < count)
        return;
    for (uint64_t i = 0; i < count; ++i) {
        if (!listed(names + i * 0xC))
            continue;
        const uint64_t name = word(names + i * 0xC);
        if (name >= size)
            continue;
        const void* nul = std::memchr(data.data() + name, 0, size - name);
        if (nul == nullptr)
            continue;
        const uint64_t after = static_cast<const uint8_t*>(nul) - data.data() + 1;
        std::memset(data.data() + after, 0, std::min<uint64_t>((after + 3) / 4 * 4, size) - after);
    }
}

} // namespace

bool host_scene(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    Relocatable table;
    if (!read_inline(file, size, Order::console, table, error))
        return false;
    const uint32_t data_size = table.trailer.reloc_offset;
    const uint32_t root = table.trailer.root_offset;
    bool fmt2 = false;
    SceneRows rows;
    if (!scene_checks(file, data_size, table.slots, root, fmt2, rows, error))
        return false;
    std::vector<uint32_t> slots;
    slots.reserve(table.slots.size());
    for (const uint64_t slot : table.slots)
        slots.push_back(static_cast<uint32_t>(slot));
    Bytes data(file, file + data_size);
    clear_name_slack(data, table.slots, root);
    NinjaWalked walked;
    std::string why;
    if (!ninja_walk(data.data(), data_size, slots, root, fmt2 ? scene2_root : scene_root, nullptr, &rows,
                    rel_end_alignment, walked, why)) {
        error = "the scene's " + why;
        return false;
    }
    std::vector<RelGap> gaps;
    gaps.reserve(walked.gaps.size());
    for (const sl_schema_walk_gap& gap : walked.gaps)
        gaps.push_back(RelGap{gap.host, gap.size});
    // load_scene_rel_file reads a floor's file into a buffer of its size (TScene.cpp:554-560); only the lobby's has a
    // buffer of 0x80000 bytes (:546-553), which every lobby's host scene fits (tests/game_scene.cpp, lobby_block_of).
    if (!write_inline(walked.data.data(), walked.data.size(), walked.slots, walked.root, table.trailer, gaps,
                      Order::host, out, error))
        return false;
    if (ModelSink* sink = model_sink())
        sink->unit(ModelUnit{UnitKind::rel, file, data_size, &slots, &walked.objects, &out});
    return true;
}

bool host_motion_list(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    Relocatable table;
    if (!read_inline(file, size, Order::console, table, error))
        return false;
    const uint32_t data_size = table.trailer.reloc_offset;
    const uint32_t root = table.trailer.root_offset;
    const auto listed = [&](uint64_t at) { return std::binary_search(table.slots.begin(), table.slots.end(), at); };
    if (!listed(root)) {
        error = "a root at " + hex(root) + " that is not a pointer";
        return false;
    }
    // The list's entries run from where the root points up to the root's own word, which the console's tools put
    // after them.
    const uint32_t list = load32(file + root, Order::console);
    if (list >= root || (root - list) % PREBURST_BMLMOTIONENTRY_CONSOLE_SIZE != 0 || list % 4 != 0) {
        error = "a root at " + hex(root) + " that points at " + hex(list) + ", not at whole entries before it";
        return false;
    }
    const uint32_t entries = (root - list) / PREBURST_BMLMOTIONENTRY_CONSOLE_SIZE;
    for (uint32_t i = 0; i < entries; ++i) {
        const uint32_t entry = list + PREBURST_BMLMOTIONENTRY_CONSOLE_SIZE * i;
        if (listed(entry)) {
            error = "the entry at " + hex(entry) + " holds a pointer where the game reads a number";
            return false;
        }
        if (!listed(entry + 4)) {
            error = "the entry at " + hex(entry) + " has no motion";
            return false;
        }
        const uint32_t motion = load32(file + entry + 4, Order::console);
        if (motion >= data_size) {
            error = "the entry at " + hex(entry) + " has a motion past the data's end";
            return false;
        }
        const MotionKind* kind = motion_kind(file + motion, data_size - motion, error);
        if (kind == nullptr) {
            error = "the entry at " + hex(entry) + " has " + error;
            return false;
        }
        if (kind != &motion_kinds[0]) {
            error = "the motion at " + hex(motion) + " is of type " + hex(kind->type) + ", not 3";
            return false;
        }
    }
    const sl_schema_target motions =
        target_of(SL_SCHEMA_TARGET_STRUCT, &preburst_BmlMotionEntry_type, entries, nullptr);
    const sl_schema_target list_root = target_of(SL_SCHEMA_TARGET_PTR, nullptr, 1, &motions);
    std::vector<uint32_t> slots;
    slots.reserve(table.slots.size());
    for (const uint64_t slot : table.slots)
        slots.push_back(static_cast<uint32_t>(slot));
    NinjaWalked walked;
    std::string why;
    if (!ninja_walk(file, data_size, slots, root, list_root, nullptr, nullptr, rel_end_alignment, walked, why)) {
        error = "the motions' " + why;
        return false;
    }
    return write_inline(walked.data.data(), walked.data.size(), walked.slots, walked.root, table.trailer, Order::host,
                        out, error);
}

sl_result convert_scene(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_scene(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

sl_result convert_shape_samples(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_shape_samples(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

sl_result convert_ninja_file(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_ninja_file(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

sl_result convert_njs_object(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_njs_object(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

// rel.radar: a floor's radar map, its RadarRegionMap's regions and their Ginja models (preburst.schema,
// RadarRegionMap), walked as a scene's models are, so their display lists and vertex data are put in the host's order.
bool host_radar(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    static constexpr sl_schema_target radar_root = root_of(&preburst_RadarRegionMap_type);
    Relocatable table;
    if (!read_inline(file, size, Order::console, table, error))
        return false;
    std::vector<uint32_t> slots;
    slots.reserve(table.slots.size());
    for (const uint64_t slot : table.slots)
        slots.push_back(static_cast<uint32_t>(slot));
    NinjaWalked walked;
    std::string why;
    if (!ninja_walk(file, table.trailer.reloc_offset, slots, table.trailer.root_offset, radar_root, nullptr, nullptr,
                    rel_end_alignment, walked, why)) {
        error = "the radar map's " + why;
        return false;
    }
    if (!write_inline(walked.data.data(), walked.data.size(), walked.slots, walked.root, table.trailer, Order::host,
                      out, error))
        return false;
    if (ModelSink* sink = model_sink())
        sink->unit(ModelUnit{UnitKind::rel, file, table.trailer.reloc_offset, &slots, &walked.objects, &out});
    return true;
}

sl_result convert_radar(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_radar(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

} // namespace preburst_import
