// SPDX-License-Identifier: GPL-3.0-or-later
// Pioneer 2's scene and archives as the game reads them (preburst_scene_files). Each of the floor's relocatable trees
// that a row converts (importer/rules.cpp), its scene, n.rel, and its collision, c.rel, is laid out for the host by
// the importer (host_scene, host_collision) and relocated by the port's relocate_data_block_pointers, as
// load_relocatable_file relocates them (TScene.cpp:490-560). The decompilation's own types then read each host tree,
// SceneMaterialRoot down to each Ginja model's vertex arrays and display lists and each motion's keys, and CsnGroup
// down to each face, and every value they read is checked against the console's bytes, read big-endian: the counts,
// every element and so the first and the last. Each pointer must land in its data, one console offset must become one
// host address wherever it is pointed at, and a display list must sit on 32 bytes for GXCallDisplayList. The root's
// tag, "fmt1", must survive as its bytes, as TScene's strncmp reads it (TScene.cpp:563,801). A scene's gaps, the bytes
// its root does not reach, which the host's file lists (importer/relocs.cpp): each holds only the importer's fill, no
// pointer the readers follow lands in one, the disc's are 1,266 in 156 scenes, and in a build with AddressSanitizer
// each is poisoned as apply_rel_relocations poisons it, so a read of one by the readers here is its report. The
// scene's tables, every
// .tam, b.bin, bm.bin, i.bin and im.bin of the disc, are read as the game's readers step them (find_uv_animation,
// load_texture_sequence_frame, update_room_visibility_from_camera and find_material_entry_by_id) and checked the same
// way. Each GSL a row converts, each area's and the floors' set files, is read back as open_gsl_archive and
// find_gsl_entry read its header (TGStream.cpp:208-268): its records in the host's order, each member on its sector in
// the header's order, the members each row copies or converts present and alike, and those left for later absent.
// Each SetDataTable*.rel is laid out by host_set_data_table, relocated the same way, and read as update_drop_item and
// the set loaders read map_set_areas (FloorWaveEvents.cpp:252-269, MapSetData.cpp:756-766): the 36 areas, each
// area's layouts and each layout's three set file names, checked as the scene is. Forest 1's (step 16c): its scene,
// whose tag is "fmt2", and the field's camera bank CommonCam.rel, each motion down to its keys and its action; its
// radar map, each region and its model's tree; and its texture waves, each record's GVR and displacement map as bytes.
// The ending's credit lines, AdEnding.rel, each line's pointer and string (step 16d). Skipped (77) without the disc.
#include "types.h"
#include "pso/map/CsnGeometry.h"
#include "pso/map/MapSetArchive.h"
#include "ginja/GinjaMaterialState.h"
#include "ginja/GinjaModel.h"
#include "pso/system/DataBlockRelocation.h"
#include "pso/system/GslArchive.h"
#include "pso/system/NinjaTypes.h"
#include "pso/system/scene/TScene.h"
#include "pso/system/scene/TSceneMaterial.h"
#include "pso/camera/TCamPath.h"
#include "pso/ui/hud/RadarMapData.h"
#include "walk_roots.h"

#include "disc_image.hpp"
#include "preburst_import.hpp"
#include "preburst_seam.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(_WIN32)
#include <malloc.h>
#endif
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

// The scene's tables as the game holds them (TScene.cpp:105-114), which its readers step.
extern void* texture_animation_buffer;

namespace {

using preburst_import::Order;

int failures = 0;
std::string where;

void fail(const std::string& what) {
    if (++failures <= 50)
        std::printf("preburst_scene_files: %s: %s\n", where.c_str(), what.c_str());
}

std::string hex(uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof text, "0x%llX", static_cast<unsigned long long>(value));
    return text;
}

uint32_t be32(const uint8_t* p) { return preburst_import::load32(p, Order::console); }
uint16_t be16(const uint8_t* p) { return preburst_import::load16(p, Order::console); }

bool same(uint32_t host, uint32_t console) { return host == console; }
bool same(int32_t host, uint32_t console) { return static_cast<uint32_t>(host) == console; }
bool same(float host, uint32_t console) { return std::memcmp(&host, &console, sizeof host) == 0; }

// What the run read.
struct Totals {
    size_t sections = 0, statics = 0, animated = 0, nodes = 0, models = 0, arrays = 0, array_bytes = 0, records = 0,
           parameters = 0, display_bytes = 0, motions = 0, rows = 0, keys = 0, uvs = 0, cycles = 0, textures = 0,
           groups = 0, vertices = 0, faces = 0, tam_files = 0, uv_records = 0, frame_segments = 0, room_files = 0,
           rooms = 0, info_files = 0, infos = 0, archives = 0, members = 0, converted = 0, absent = 0, set_tables = 0,
           set_areas = 0, set_layouts = 0, set_entries = 0, set_table_most = 0, camera_banks = 0, camera_motions = 0,
           camera_keys = 0, radar_maps = 0, radar_regions = 0, wave_files = 0, waves = 0, wave_bytes = 0, indirects = 0,
           fmt2_uvs = 0, quat_motions = 0, credit_lines = 0, gap_files = 0, gaps = 0, gap_bytes = 0, lobby_files = 0,
           lobby_fullest = 0, lobby_fullest_block = 1;
};
Totals totals;

// A relocated host copy of a console tree, read back by its types and compared with the console's bytes.
class Tree {
  public:
    // The disc's file and the importer's for it; false, with a failure, when either cannot be read or relocated.
    bool load(const std::vector<uint8_t>& file, const preburst_import::Bytes& host_file) {
        std::string why;
        if (!preburst_import::read_inline(file.data(), file.size(), Order::console, console_, why)) {
            fail("the disc's file cannot be read as relocatable data: " + why);
            return false;
        }
        preburst_import::Relocatable host;
        if (!preburst_import::read_inline(host_file.data(), host_file.size(), Order::host, host, why)) {
            fail("the host's file cannot be read back: " + why);
            return false;
        }
        console_bytes_ = file.data();
        console_size_ = console_.trailer.reloc_offset;
        slots_.insert(console_.slots.begin(), console_.slots.end());
        // The gaps the host's file lists: only the importer's fill.
        host_size_ = host.trailer.reloc_offset;
        gaps_ = host.gaps;
        totals.gap_files += !gaps_.empty();
        for (const preburst_import::RelGap& gap : gaps_) {
            ++totals.gaps;
            totals.gap_bytes += gap.size;
            const auto from = host_file.begin() + static_cast<std::ptrdiff_t>(gap.offset);
            if (!std::all_of(from, from + static_cast<std::ptrdiff_t>(gap.size),
                             [](uint8_t b) { return b == preburst_import::rel_gap_fill; }))
                fail("the host's gap at " + hex(gap.offset) + " holds a byte that is not the importer's fill");
        }
        // A load buffer, aligned as alloc's blocks are and on 32 bytes for the display lists, relocated in place.
#if defined(_WIN32)
        buffer_ = static_cast<uint8_t*>(_aligned_malloc((host_file.size() + 31) / 32 * 32, 32));
#else
        buffer_ = static_cast<uint8_t*>(std::aligned_alloc(32, (host_file.size() + 31) / 32 * 32));
#endif
        std::memcpy(buffer_, host_file.data(), host_file.size());
        const uaddr base = reinterpret_cast<uaddr>(buffer_);
        root_ = relocate_data_block_pointers(buffer_, static_cast<u32>(host_file.size()));
        if (reinterpret_cast<uaddr>(root_) != base + host.trailer.root_offset) {
            fail("the relocator's root is not the host trailer's");
            return false;
        }
#ifdef PREBURST_POOL_MARKS
        // The gaps poisoned as apply_rel_relocations poisons a file's once it is relocated: each from its first byte
        // to the last whole word of 8 bytes it reaches, and no byte beside it.
        if (preburst_rel_gaps_poison(buffer_, host_file.size()) != gaps_.size())
            fail("the seam poisons another count of gaps than the host's file lists");
        for (const preburst_import::RelGap& gap : gaps_) {
            const uint8_t* from = buffer_ + gap.offset;
            const uint8_t* to = from + gap.size;
            const uint8_t* whole = to - reinterpret_cast<uintptr_t>(to) % 8;
            bool poisoned = true;
            for (const uint8_t* p = from; p < whole && poisoned; ++p)
                poisoned = preburst_pool_is_poisoned(p) != 0;
            if (!poisoned)
                fail("the gap at " + hex(gap.offset) + " holds a byte the sanitizer lets through");
            if ((gap.offset != 0 && preburst_pool_is_poisoned(from - 1)) ||
                (to < buffer_ + host_size_ && preburst_pool_is_poisoned(to)))
                fail("a byte beside the gap at " + hex(gap.offset) + " is poisoned");
        }
#endif
        return true;
    }

#if defined(_WIN32)
    ~Tree() { _aligned_free(buffer_); }
#else
    ~Tree() { std::free(buffer_); }
#endif

    uint32_t root() const { return console_.trailer.root_offset; }
    uint32_t size() const { return console_size_; }
    const void* host_root() const { return root_; }
    const uint8_t* at(uint32_t offset) const { return console_bytes_ + offset; }

    // The console's pointer at offset: whether its table lists it, and the offset of its data it points at.
    bool target(uint32_t offset, uint32_t& to) const {
        if (slots_.count(offset) == 0)
            return false;
        to = be32(at(offset));
        return true;
    }

    // Whether a host pointer is the console's at offset: NULL for one the table does not list, in the host's data
    // for one it does, the same host address for every pointer at one console offset, and size console bytes there.
    // to is the console's offset when it points.
    bool link(uint32_t offset, const void* host, uint32_t size, const char* what, uint32_t& to) {
        if (!target(offset, to)) {
            if (host != nullptr)
                fail(std::string(what) + " at " + hex(offset) + " points where the console's does not");
            return false;
        }
        const auto* p = static_cast<const uint8_t*>(host);
        if (to > console_size_ || console_size_ - to < size) {
            fail(std::string(what) + " at " + hex(offset) + " points past the console's data");
            return false;
        }
        if (p < buffer_ || p >= buffer_ + host_size_) {
            fail(std::string(what) + " at " + hex(offset) + " does not point into the host's data");
            return false;
        }
        if (in_gap(static_cast<uint64_t>(p - buffer_), size)) {
            fail(std::string(what) + " at " + hex(offset) + " points into a gap of the host's data");
            return false;
        }
        const auto [known, added] = addresses_.try_emplace(to, p);
        if (!added && known->second != p) {
            fail(std::string(what) + " at " + hex(offset) + " points at console " + hex(to) +
                 ", which another pointer makes another host address");
            return false;
        }
        return true;
    }

    // Whether this is the first time the console's offset is read, for trees that share nodes.
    bool first_visit(uint32_t offset) { return visited_.insert(offset).second; }

    void word(uint32_t host, uint32_t offset, const char* what) {
        if (!same(host, be32(at(offset))))
            fail(std::string(what) + " at " + hex(offset) + " is " + hex(host) + ", not the console's " +
                 hex(be32(at(offset))));
    }
    void word(int32_t host, uint32_t offset, const char* what) { word(static_cast<uint32_t>(host), offset, what); }
    void word(float host, uint32_t offset, const char* what) {
        uint32_t bits;
        std::memcpy(&bits, &host, sizeof bits);
        word(bits, offset, what);
    }
    void half(uint32_t host, uint32_t offset, const char* what) {
        if (host != be16(at(offset)))
            fail(std::string(what) + " at " + hex(offset) + " is " + hex(host) + ", not the console's " +
                 hex(be16(at(offset))));
    }
    void bytes(const void* host, uint32_t offset, size_t size, const char* what) {
        if (std::memcmp(host, at(offset), size) != 0)
            fail(std::string(what) + " at " + hex(offset) + " differs from the console's bytes");
    }

  private:
    // Whether a byte of the size at the host's offset, or the byte there for a size of 0, lies in a gap.
    bool in_gap(uint64_t offset, uint64_t size) const {
        const uint64_t last = offset + (size == 0 ? 0 : size - 1);
        const auto after =
            std::upper_bound(gaps_.begin(), gaps_.end(), last,
                             [](uint64_t byte, const preburst_import::RelGap& gap) { return byte < gap.offset; });
        return after != gaps_.begin() && std::prev(after)->offset + std::prev(after)->size > offset;
    }

    preburst_import::Relocatable console_;
    std::vector<preburst_import::RelGap> gaps_;
    const uint8_t* console_bytes_ = nullptr;
    uint32_t console_size_ = 0;
    std::set<uint64_t> slots_;
    uint8_t* buffer_ = nullptr;
    uint32_t host_size_ = 0;
    const void* root_ = nullptr;
    std::map<uint32_t, const uint8_t*> addresses_;
    std::set<uint32_t> visited_;
};

// ---- The scene ----

void compare_model(Tree& tree, uint32_t at, const SceneModel* model) {
    if (!tree.first_visit(at))
        return;
    ++totals.models;
    uint32_t arrays = 0;
    if (tree.link(at + 0x00, model->model.vertices, 0x10, "a model's vertex arrays", arrays)) {
        for (uint32_t i = 0;; ++i) {
            const uint32_t c = arrays + 0x10 * i;
            const GinjaVertexArray& array = model->model.vertices[i];
            if (array.attribute != tree.at(c)[0] || array.stride != tree.at(c)[1])
                fail("the vertex array at " + hex(c) + " has another attribute or stride");
            tree.half(array.count, c + 2, "a vertex array's count");
            tree.bytes(array.pad_04, c + 4, 4, "a vertex array's pad_04");
            tree.word(array.size, c + 0xC, "a vertex array's size");
            if (array.attribute == 0xFF)
                break;
            ++totals.arrays;
            const uint32_t size = uint32_t{array.stride} * array.count;
            uint32_t data = 0;
            if (tree.link(c + 8, array.data, size, "a vertex array's data", data)) {
                tree.bytes(array.data, data, size, "a vertex array's data, GX's stream in the console's order,");
                totals.array_bytes += size;
            }
        }
    }
    tree.word(model->model.reserved04, at + 4, "a model's reserved04");
    tree.half(model->model.primary_count, at + 0x10, "a model's primary_count");
    tree.half(model->model.secondary_count, at + 0x12, "a model's secondary_count");
    const struct {
        uint32_t pointer;
        const GinjaDrawRecord* records;
        uint16_t count;
    } passes[] = {{0x08, model->model.primary, model->model.primary_count},
                  {0x0C, model->model.secondary, model->model.secondary_count}};
    for (const auto& pass : passes) {
        uint32_t records = 0;
        if (!tree.link(at + pass.pointer, pass.records, 0x10u * pass.count, "a model's draw records", records))
            continue;
        for (uint32_t i = 0; i < pass.count; ++i) {
            const uint32_t c = records + 0x10 * i;
            const GinjaDrawRecord& record = pass.records[i];
            ++totals.records;
            tree.word(record.parameter_count, c + 4, "a draw record's parameter_count");
            tree.word(record.display_list_size, c + 0xC, "a draw record's display_list_size");
            uint32_t parameters = 0;
            if (tree.link(c, record.parameters, 8 * record.parameter_count, "a draw record's parameters", parameters)) {
                for (uint32_t j = 0; j < record.parameter_count; ++j) {
                    const GinjaParameter& parameter = record.parameters[j];
                    if (parameter.kind != tree.at(parameters + 8 * j)[0])
                        fail("the parameter at " + hex(parameters + 8 * j) + " has another kind");
                    tree.bytes(parameter.reserved, parameters + 8 * j + 1, 3, "a parameter's reserved bytes");
                    tree.word(parameter.value, parameters + 8 * j + 4, "a parameter's value");
                    ++totals.parameters;
                }
            }
            uint32_t list = 0;
            if (tree.link(c + 8, record.display_list, record.display_list_size, "a draw record's display list", list)) {
                if (reinterpret_cast<uintptr_t>(record.display_list) % 32 != 0)
                    fail("the display list for console " + hex(list) + " is not on 32 bytes");
                tree.bytes(record.display_list, list, record.display_list_size,
                           "a display list, GX's stream in the console's order,");
                totals.display_bytes += record.display_list_size;
            }
        }
    }
    for (uint32_t i = 0; i < 3; ++i)
        tree.word(model->center[i], at + 0x14 + 4 * i, "a model's center");
    tree.word(model->radius, at + 0x20, "a model's radius");
}

// The nodes of a tree, a motion row each, in the order the motion steps them: a node, its children, its siblings.
size_t count_nodes(const NJS_OBJECT* node) {
    return node == nullptr ? 0 : 1 + count_nodes(node->child) + count_nodes(node->sibling);
}

void compare_node(Tree& tree, uint32_t at, const NJS_OBJECT* node) {
    if (!tree.first_visit(at))
        return;
    ++totals.nodes;
    tree.word(node->evalflags, at, "a node's evalflags");
    for (uint32_t i = 0; i < 3; ++i) {
        tree.word(node->pos[i], at + 0x08 + 4 * i, "a node's pos");
        tree.word(node->ang[i], at + 0x14 + 4 * i, "a node's ang");
        tree.word(node->scl[i], at + 0x20 + 4 * i, "a node's scl");
    }
    tree.word(node->quat_w, at + 0x34, "a node's quat_w");
    uint32_t to = 0;
    if (tree.link(at + 0x04, node->ginja_model, 0x24, "a node's model", to))
        compare_model(tree, to, reinterpret_cast<const SceneModel*>(node->ginja_model));
    if (tree.link(at + 0x2C, node->child, 0x38, "a node's child", to))
        compare_node(tree, to, node->child);
    if (tree.link(at + 0x30, node->sibling, 0x38, "a node's sibling", to))
        compare_node(tree, to, node->sibling);
}

// A motion of type 3, 7 or 0x2001, its rows a node each of the object's tree, as play_scene_motion steps them.
void compare_motion(Tree& tree, uint32_t at, const NJS_MOTION* motion, size_t nodes) {
    if (!tree.first_visit(at))
        return;
    ++totals.motions;
    tree.word(motion->nbFrame, at + 4, "a motion's nbFrame");
    tree.half(motion->type, at + 8, "a motion's type");
    tree.half(motion->inp_fn, at + 0xA, "a motion's inp_fn");
    const uint32_t channels = motion->inp_fn & ~0xC0u;
    const bool quat = motion->type == (NJD_MTYPE_POS_0 | NJD_MTYPE_QUAT_1);
    if (!((motion->type == 3 && channels == 2) || (motion->type == 7 && channels == 3) || (quat && channels == 2))) {
        fail("the motion at " + hex(at) + " is of type " + hex(motion->type));
        return;
    }
    totals.quat_motions += quat;
    const uint32_t row_size = channels * 8;
    const size_t host_row = channels == 2 ? sizeof(NJS_MDATA2) : sizeof(NJS_MDATA3);
    uint32_t rows = 0;
    if (!tree.link(at, motion->mdata, static_cast<uint32_t>(row_size * nodes), "a motion's rows", rows))
        return;
    for (size_t node = 0; node < nodes; ++node) {
        const uint32_t c = rows + static_cast<uint32_t>(row_size * node);
        const auto* host = static_cast<const uint8_t*>(motion->mdata) + host_row * node;
        void* const* p = reinterpret_cast<void* const*>(host);
        const u32* nb = reinterpret_cast<const u32*>(host + channels * sizeof(void*));
        ++totals.rows;
        for (uint32_t channel = 0; channel < channels; ++channel) {
            tree.word(nb[channel], c + 4 * channels + 4 * channel, "a row's nb");
            // A key of each channel of 3 and 7 is a frame and three words (NJS_MKEY_F, NJS_MKEY_A); 0x2001's
            // quaternion keys are a frame and four (NJS_MKEY_QUAT).
            const uint32_t key_words = quat && channel == 1 ? 5 : 4;
            uint32_t keys = 0;
            if (!tree.link(c + 4 * channel, p[channel], 4 * key_words * nb[channel], "a row's keys", keys))
                continue;
            const auto* words = static_cast<const uint32_t*>(p[channel]);
            for (uint32_t k = 0; k < key_words * nb[channel]; ++k)
                tree.word(words[k], keys + 4 * k, "a key's word");
            totals.keys += nb[channel];
        }
    }
}

// An fmt1 scene's scroll of 0x14 bytes, or an fmt2 scene's of 0x18, whose buffer word is 0.
void compare_uv(Tree& tree, uint32_t offset, const SceneMaterialUv* uv, bool fmt2) {
    uint32_t at = 0;
    if (!tree.link(offset, uv, fmt2 ? 0x18 : 0x14, "an object's UVs", at) || !tree.first_visit(at))
        return;
    ++totals.uvs;
    totals.fmt2_uvs += fmt2;
    tree.half(uv->id, at, "a UV's id");
    tree.half(uv->texture, at + 2, "a UV's texture");
    tree.word(uv->u, at + 4, "a UV's u");
    tree.word(uv->v, at + 8, "a UV's v");
    tree.word(uv->du, at + 0xC, "a UV's du");
    tree.word(uv->dv, at + 0x10, "a UV's dv");
    // An fmt1 scene's record ends before buffer, which its code never reads, and an fmt2 scene's holds 0, which
    // initialize_fmt2_materials fills (TScene.cpp:910-917): the host's is NULL.
    if (fmt2) {
        uint32_t to = 0;
        if (tree.target(at + 0x14, to) || be32(tree.at(at + 0x14)) != 0)
            fail("the console's UV at " + hex(at) + " holds a buffer");
    }
    if (uv->buffer != nullptr)
        fail("the UV at " + hex(at) + " has a buffer");
}

void compare_cycle(Tree& tree, uint32_t offset, const SceneMaterialCycle* cycle) {
    uint32_t at = 0;
    if (!tree.link(offset, cycle, 0xC, "an object's cycle", at) || !tree.first_visit(at))
        return;
    ++totals.cycles;
    tree.half(cycle->id, at, "a cycle's id");
    tree.half(cycle->reserved, at + 2, "a cycle's reserved");
    tree.half(cycle->texture, at + 4, "a cycle's texture");
    tree.half(static_cast<uint16_t>(cycle->index), at + 6, "a cycle's index");
    tree.word(cycle->timer, at + 8, "a cycle's timer");
}

// An object's first word, its node, or its indirect record when its flags hold 0x200 (resolve_indirect_node_record,
// TScene.cpp:122-134), whose effect is NULL for init_material_nodes to fill from indirect.dat (TScene.cpp:1071-1080).
// The node, for its motion's rows.
const NJS_OBJECT* compare_target(Tree& tree, uint32_t at, const NJS_OBJECT* node, const SceneIndirectRecord* indirect,
                                 u32 flags, const char* what) {
    uint32_t to = 0;
    if ((flags & 0x200) == 0) {
        if (tree.link(at, node, 0x38, what, to))
            compare_node(tree, to, node);
        return node;
    }
    if (!tree.link(at, indirect, 0x10, "an object's indirect record", to))
        return nullptr;
    if (tree.first_visit(to)) {
        ++totals.indirects;
        if (indirect->effect != nullptr)
            fail("the indirect record at " + hex(to) + " has an effect");
        tree.word(indirect->sampler, to + 8, "an indirect record's sampler");
        tree.half(indirect->material_id, to + 0xC, "an indirect record's material_id");
        tree.bytes(&indirect->scale, to + 0xE, 1, "an indirect record's scale");
        tree.bytes(&indirect->effect_id, to + 0xF, 1, "an indirect record's effect_id");
    }
    uint32_t node_at = 0;
    if (tree.link(to, indirect->node, 0x38, "an indirect record's node", node_at))
        compare_node(tree, node_at, indirect->node);
    return indirect->node;
}

void compare_scene(Tree& tree) {
    const auto* root = static_cast<const SceneMaterialRoot*>(tree.host_root());
    const uint32_t r = tree.root();
    const bool fmt2 = std::memcmp(&root->format, "fmt2", 4) == 0;
    if (std::memcmp(&root->format, "fmt1", 4) != 0 && !fmt2)
        fail("the root's tag is not the bytes fmt1 or fmt2");
    tree.word(root->flags, r + 4, "the root's flags");
    tree.half(static_cast<uint16_t>(root->count), r + 8, "the root's count");
    tree.half(static_cast<uint16_t>(root->reserved), r + 0xA, "the root's reserved");
    tree.word(root->radius, r + 0xC, "the root's radius");
    uint32_t to = 0;
    if (tree.link(r + 0x14, root->texlist, 8, "the root's texlist", to)) {
        tree.word(root->texlist->nbTexture, to + 4, "the texlist's nbTexture");
        uint32_t names = 0;
        if (tree.link(to, root->texlist->textures, 0xC * root->texlist->nbTexture, "the texlist's textures", names)) {
            for (uint32_t i = 0; i < root->texlist->nbTexture; ++i) {
                const NJS_TEXNAME& name = root->texlist->textures[i];
                const uint32_t c = names + 0xC * i;
                uint32_t text = 0;
                if (tree.link(c, name.filename, 1, "a texture's name", text) &&
                    std::strcmp(name.filename, reinterpret_cast<const char*>(tree.at(text))) != 0)
                    fail("the texture name at " + hex(text) + " differs");
                tree.word(name.attr, c + 4, "a texture's attr");
                tree.word(static_cast<uint32_t>(name.global_index), c + 8, "a texture's texaddr");
                ++totals.textures;
            }
        }
    }
    uint32_t sections = 0;
    if (!tree.link(r + 0x10, root->sections, 0x34u * root->count, "the root's sections", sections))
        return;
    for (s16 i = 0; i < root->count; ++i) {
        const SceneMaterialSection& section = root->sections[i];
        const uint32_t s = sections + 0x34 * i;
        ++totals.sections;
        tree.word(section.id, s, "a section's id");
        tree.word(section.position.x, s + 4, "a section's position");
        tree.word(section.position.y, s + 8, "a section's position");
        tree.word(section.position.z, s + 0xC, "a section's position");
        for (uint32_t j = 0; j < 3; ++j)
            tree.word(section.angles[j], s + 0x10 + 4 * j, "a section's angles");
        tree.word(section.radius, s + 0x1C, "a section's radius");
        tree.word(section.count, s + 0x28, "a section's count");
        tree.word(section.animatedCount, s + 0x2C, "a section's animatedCount");
        tree.word(section.flags, s + 0x30, "a section's flags");
        uint32_t objects = 0;
        if (tree.link(s + 0x20, section.objects, 0x10u * section.count, "a section's objects", objects)) {
            for (s32 j = 0; j < section.count; ++j) {
                const SceneMaterialStatic& object = section.objects[j];
                const uint32_t c = objects + 0x10 * j;
                ++totals.statics;
                tree.word(object.flags, c + 0xC, "an object's flags");
                compare_target(tree, c, object.node, object.indirect, object.flags, "an object's node");
                compare_uv(tree, c + 4, object.uv, fmt2);
                compare_cycle(tree, c + 8, object.cycle);
            }
        }
        uint32_t animated = 0;
        if (tree.link(s + 0x24, section.animated, 0x20u * section.animatedCount, "a section's animated", animated)) {
            for (s32 j = 0; j < section.animatedCount; ++j) {
                const SceneMaterialAnimated& object = section.animated[j];
                const uint32_t c = animated + 0x20 * j;
                ++totals.animated;
                tree.word(object.flags, c + 0x1C, "an animated object's flags");
                tree.word(object.unknown, c + 8, "an animated object's unknown");
                tree.word(object.frame, c + 0xC, "an animated object's frame");
                tree.word(object.speed, c + 0x10, "an animated object's speed");
                const NJS_OBJECT* node =
                    compare_target(tree, c, object.node, object.indirect, object.flags, "an animated object's node");
                if (tree.link(c + 4, object.motion, 0xC, "an animated object's motion", to) && node != nullptr)
                    compare_motion(tree, to, object.motion, count_nodes(node));
                compare_uv(tree, c + 0x14, object.uv, fmt2);
                compare_cycle(tree, c + 0x18, object.cycle);
            }
        }
    }
}

// ---- The collision ----

void compare_collision(Tree& tree) {
    const auto* const* groups = static_cast<CsnGroup* const*>(tree.host_root());
    uint32_t at = 0;
    if (!tree.link(tree.root(), *groups, 0x18, "the root's groups", at))
        return;
    // set_groups steps the rows up to the one whose model is NULL (TMapCsnCtrl.cpp:48-54).
    for (const CsnGroup* group = *groups;; ++group, at += 0x18) {
        uint32_t model = 0;
        const bool has_model = tree.link(at, group->model, 0x10, "a group's model", model);
        tree.word(group->center.x, at + 4, "a group's center");
        tree.word(group->center.y, at + 8, "a group's center");
        tree.word(group->center.z, at + 0xC, "a group's center");
        tree.word(group->radius, at + 0x10, "a group's radius");
        tree.word(group->flags, at + 0x14, "a group's flags");
        if (!has_model) {
            if (be32(tree.at(at)) != 0)
                fail("the group at " + hex(at) + " has a model the table does not list");
            break;
        }
        ++totals.groups;
        const CsnModel& m = *group->model;
        tree.word(m.vertex_count, model, "a model's vertex_count");
        tree.word(m.face_count, model + 8, "a model's face_count");
        uint32_t vertices = 0;
        if (tree.link(model + 4, m.vertices, 0xCu * m.vertex_count, "a model's vertices", vertices)) {
            for (s32 i = 0; i < m.vertex_count; ++i) {
                tree.word(m.vertices[i].x, vertices + 0xC * i, "a vertex");
                tree.word(m.vertices[i].y, vertices + 0xC * i + 4, "a vertex");
                tree.word(m.vertices[i].z, vertices + 0xC * i + 8, "a vertex");
            }
            totals.vertices += m.vertex_count;
        }
        uint32_t faces = 0;
        if (tree.link(model + 0xC, m.faces, 0x24u * m.face_count, "a model's faces", faces)) {
            for (s32 i = 0; i < m.face_count; ++i) {
                const CsnFace& face = m.faces[i];
                const uint32_t c = faces + 0x24 * i;
                for (uint32_t j = 0; j < 3; ++j)
                    tree.half(face.vertex[j], c + 2 * j, "a face's vertex");
                tree.half(face.flags, c + 6, "a face's flags");
                const float words[] = {face.normal.x, face.normal.y, face.normal.z, face.center.x,
                                       face.center.y, face.center.z, face.radius};
                for (uint32_t j = 0; j < 7; ++j)
                    tree.word(words[j], c + 8 + 4 * j, "a face's normal, center or radius");
            }
            totals.faces += m.face_count;
        }
    }
}

// ---- The set data tables ----

// The areas the game indexes map_set_areas by, 0 to 35 (set_quest_floor_designation_ex, QuestFloorDesignation.cpp:116).
constexpr uint32_t set_area_count = 36;

// A name the table points at: the host's string must be the console's, NUL and all.
void compare_name(Tree& tree, uint32_t offset, const char* host, const char* what) {
    uint32_t to = 0;
    if (!tree.link(offset, host, 1, what, to))
        return;
    const char* console = reinterpret_cast<const char*>(tree.at(to));
    if (std::strcmp(host, console) != 0)
        fail(std::string(what) + " at " + hex(offset) + " is \"" + host + "\", not the console's \"" + console + "\"");
}

void compare_set_table(Tree& tree) {
    const auto* module = static_cast<const MapSetModule*>(tree.host_root());
    uint32_t areas = 0;
    if (!tree.link(tree.root(), module->areas, 8 * set_area_count, "the module's areas", areas))
        return;
    for (uint32_t a = 0; a < set_area_count; ++a) {
        const MapSetArea& area = module->areas[a];
        const uint32_t at = areas + 8 * a;
        tree.word(area.count, at + 4, "an area's count");
        uint32_t variants = 0;
        if (!tree.link(at, area.variants, 8u * area.count, "an area's layouts", variants))
            continue;
        for (s32 v = 0; v < area.count; ++v) {
            const MapSetVariant& variant = area.variants[v];
            const uint32_t vat = variants + 8 * v;
            tree.word(variant.count, vat + 4, "a layout's count");
            uint32_t entries = 0;
            if (!tree.link(vat, variant.entries, 0xCu * variant.count, "a layout's entries", entries))
                continue;
            for (s32 e = 0; e < variant.count; ++e) {
                const MapSetEntry& entry = variant.entries[e];
                const uint32_t eat = entries + 0xC * e;
                compare_name(tree, eat, entry.object_set_name, "an object set name");
                compare_name(tree, eat + 4, entry.enemy_set_name, "an enemy set name");
                compare_name(tree, eat + 8, entry.decoration_set_name, "a decoration set name");
            }
            totals.set_entries += variant.count;
        }
        totals.set_layouts += area.count;
    }
    totals.set_areas += set_area_count;
}

// ---- The tables ----

int16_t be16s(const std::vector<uint8_t>& file, size_t at) { return static_cast<int16_t>(be16(file.data() + at)); }

// A .tam stepped as find_uv_animation and load_texture_sequence_frame step it (TScene.cpp:996-1045), the host's
// natively and the console's big-endian, each segment's fields and records compared, and each cycle's frames read
// by load_texture_sequence_frame itself.
void compare_tam(const std::vector<uint8_t>& file, const preburst_import::Bytes& host) {
    if (host.size() != file.size()) {
        fail("the host's file is " + std::to_string(host.size()) + " bytes, not the console's " +
             std::to_string(file.size()));
        return;
    }
    // The game's buffer is alloc's, aligned for its s32 and f32 reads.
    std::vector<uint32_t> buffer(host.size() / 4 + 2, 0xFFFFFFFFu);
    std::memcpy(buffer.data(), host.data(), host.size());
    const auto* p = reinterpret_cast<const s16*>(buffer.data());
    size_t at = 0;
    while (at + 2 <= file.size() && p[0] != -1) {
        if (p[0] != be16s(file, at)) {
            fail("the segment at " + hex(at) + " has another kind");
            return;
        }
        if ((p[0] & 3) == 0)
            break; // where both readers stop
        if (at + 8 > file.size() || p[1] != be16s(file, at + 2) || p[2] != be16s(file, at + 4) ||
            p[3] != be16s(file, at + 6)) {
            fail("the segment at " + hex(at) + " has another header");
            return;
        }
        if (p[0] & 1) {
            const auto* records = reinterpret_cast<const TextureUvAnimation*>(p + 4);
            for (s16 i = 0; i < p[2]; ++i) {
                const size_t c = at + 8 + 0x14 * i;
                const TextureUvAnimation& record = records[i];
                if (c + 0x14 > file.size() || record.id != be16(file.data() + c) ||
                    record.texture != be16(file.data() + c + 2) || !same(record.u, be32(file.data() + c + 4)) ||
                    !same(record.v, be32(file.data() + c + 8)) || !same(record.du, be32(file.data() + c + 0xC)) ||
                    !same(record.dv, be32(file.data() + c + 0x10)))
                    fail("the UV record at " + hex(c) + " differs");
                ++totals.uv_records;
            }
        } else {
            ++totals.frame_segments;
            texture_animation_buffer = buffer.data();
            for (s16 i = 0; i < p[3]; ++i) {
                SceneMaterialCycle cycle{static_cast<u16>(p[2]), 0, 0, i, 0};
                const size_t c = at + 8 + 4 * i;
                if (load_texture_sequence_frame(nullptr, &cycle) != 1 || c + 4 > file.size() ||
                    cycle.texture != be16(file.data() + c) ||
                    cycle.timer != static_cast<s32>(static_cast<s16>(be16(file.data() + c + 2))))
                    fail("frame " + std::to_string(i) + " of the segment at " + hex(at) + " differs");
            }
            texture_animation_buffer = nullptr;
        }
        at += 4 + static_cast<size_t>(p[1] / 2) * 2;
        p += p[1] / 2 + 2;
    }
    ++totals.tam_files;
}

// A b.bin or bm.bin read as update_room_visibility_from_camera reads it (TScene.cpp:1737-1775).
void compare_rooms(const std::vector<uint8_t>& file, const preburst_import::Bytes& host) {
    std::vector<uint32_t> buffer(host.size() / 4 + 1);
    std::memcpy(buffer.data(), host.data(), host.size());
    const auto* table = reinterpret_cast<const RoomVisibilityTable*>(buffer.data());
    if (host.size() != file.size() || host.size() < 8 || std::memcmp(host.data(), file.data(), 4) != 0 ||
        !same(table->count, be32(file.data() + 4))) {
        fail("the table's header differs");
        return;
    }
    const auto* ids = reinterpret_cast<const s16*>(
        reinterpret_cast<const RoomVisibilityTable*>(reinterpret_cast<const u8*>(table) +
                                                     table->count * sizeof(RoomVisibilityEntry))
            ->entries);
    const size_t ids_at = 8 + 0xC * static_cast<size_t>(table->count);
    for (s32 i = 0; i < table->count; ++i) {
        const RoomVisibilityEntry& entry = table->entries[i];
        const size_t c = 8 + 0xC * i;
        if (!same(entry.id, be32(file.data() + c)) || !same(entry.count, be32(file.data() + c + 4)) ||
            !same(entry.start, be32(file.data() + c + 8))) {
            fail("room " + std::to_string(i) + " differs");
            continue;
        }
        for (s32 j = 0; j < entry.count; ++j) {
            const size_t id = ids_at + 2 * (static_cast<size_t>(entry.start) + j);
            if (id + 2 > file.size() || ids[entry.start + j] != be16s(file, id))
                fail("room " + std::to_string(i) + "'s id " + std::to_string(j) + " differs");
        }
        ++totals.rooms;
    }
    ++totals.room_files;
}

// An i.bin or im.bin read as find_material_entry_by_id reads it (TScene.cpp:1114-1125).
void compare_infos(const std::vector<uint8_t>& file, const preburst_import::Bytes& host) {
    std::vector<uint32_t> buffer(host.size() / 4 + 1);
    std::memcpy(buffer.data(), host.data(), host.size());
    const auto* table = reinterpret_cast<const SceneMaterialInfoFile*>(buffer.data());
    if (host.size() != file.size() || host.size() < 8 || std::memcmp(host.data(), file.data(), 4) != 0 ||
        !same(table->count, be32(file.data() + 4))) {
        fail("the table's header differs");
        return;
    }
    for (s32 i = 0; i < table->count; ++i) {
        const SceneMaterialInfo& info = table->entries[i];
        const size_t c = 8 + 8 * i;
        if (c + 8 > file.size() || info.id != be16(file.data() + c) || info.texture_index != file[c + 2] ||
            info.scale_index != file[c + 3] || info.effect_id != file[c + 4] ||
            std::memcmp(info.pad_05, file.data() + c + 5, 3) != 0)
            fail("entry " + std::to_string(i) + " differs");
        ++totals.infos;
    }
    ++totals.info_files;
}

// ---- The archives ----

// A GSL's host archive read back as open_gsl_archive and find_gsl_entry read it, against the console's.
void compare_gsl(const char* archive, const std::vector<uint8_t>& file, const preburst_import::Bytes& host) {
    preburst_import::Gsl console;
    std::string why;
    if (!preburst_import::read_gsl(file.data(), file.size(), Order::console, console, why)) {
        fail("the disc's archive cannot be read: " + why);
        return;
    }
    if (host.size() < sizeof gsl_archive_entries || host.size() % preburst_import::gsl_sector != 0) {
        fail("the host's archive is not whole sectors after a header");
        return;
    }
    // The header as ADXF_ReadNw reads its six sectors into gsl_archive_entries (TGStream.cpp:245-249).
    GslArchiveEntry entries[256];
    std::memcpy(entries, host.data(), sizeof entries);
    s32 count = 0;
    while (count < 0xFF && static_cast<s8>(entries[count].name[0]) != 0)
        ++count;
    size_t next = sizeof entries;
    s32 listed = 0;
    for (const preburst_import::GslMember& member : console.members) {
        const std::string path = preburst_import::gsl_member_path(archive, member);
        where = path;
        ++totals.members;
        preburst_import::MemberFate fate;
        const preburst_import::Converter* converter = nullptr;
        if (!preburst_import::decide_member(path, fate, converter, why)) {
            fail("no fate: " + why);
            continue;
        }
        // The record find_gsl_entry finds by the member's name, the first of it. A name the console's archive holds
        // more than once, as gsl_ancient01.gsl holds each fence's textures four times, is kept each time at its place
        // in the header's order, and the game reads the first.
        const GslArchiveEntry* found = nullptr;
        for (s32 i = 0; i < count && found == nullptr; ++i) {
            if (std::strncmp(entries[i].name, reinterpret_cast<const char*>(member.name), 0x20) == 0)
                found = &entries[i];
        }
        if (fate != preburst_import::MemberFate::copied && fate != preburst_import::MemberFate::converted) {
            if (found != nullptr)
                fail("a member no row copies or converts is in the host's archive");
            ++totals.absent;
            continue;
        }
        const GslArchiveEntry* entry = listed < count ? &entries[listed] : nullptr;
        if (found == nullptr || entry == nullptr || found > entry ||
            std::strncmp(entry->name, reinterpret_cast<const char*>(member.name), 0x20) != 0) {
            fail("the member is not the host's record " + std::to_string(listed));
            continue;
        }
        ++listed;
        if (static_cast<size_t>(entry->archive_offset) * preburst_import::gsl_sector != next || entry->file_size < 0 ||
            entry->decoded_size != member.decoded_size ||
            std::memcmp(entry->pad_2C, member.pad_2C, sizeof entry->pad_2C) != 0 ||
            next + static_cast<size_t>(entry->file_size) > host.size()) {
            fail("its record does not place it on the sector after the member before it");
            continue;
        }
        const uint8_t* data = host.data() + next;
        next = (next + entry->file_size + preburst_import::gsl_sector - 1) / preburst_import::gsl_sector *
               preburst_import::gsl_sector;
        preburst_import::Bytes expected = member.data;
        if (fate == preburst_import::MemberFate::converted) {
            if (!converter->host(member.data.data(), member.data.size(), expected, why)) {
                fail("its converter refuses it: " + why);
                continue;
            }
            ++totals.converted;
        }
        if (static_cast<size_t>(entry->file_size) != expected.size() ||
            std::memcmp(data, expected.data(), expected.size()) != 0)
            fail("the host's member is not the " + std::string(fate == preburst_import::MemberFate::converted
                                                                   ? "converter's output"
                                                                   : "console's bytes"));
    }
    where = archive;
    if (count != listed)
        fail("the host's header lists " + std::to_string(count) + " members, not " + std::to_string(listed));
    if (next != host.size())
        fail("the host's archive holds bytes after its last member's sectors");
    ++totals.archives;
}

// ---- Forest 1's camera banks, radar map and texture waves ----

// A camera bank as the scripted camera reads it: CameraMotionDirectory's motions by index (CameraHelpers.cpp:118),
// each an NJS_MOTION of type 0x1C1 whose one row holds four channels, the position's and the target's keys four words
// each (NJS_MKEY_F) and the roll's and the angle's two (MotionSampling.cpp:12-121), and the NJS_CACTION after it.
void compare_camera_bank(Tree& tree) {
    const auto* root = static_cast<const CameraMotionDirectory*>(tree.host_root());
    const uint32_t r = tree.root();
    const uint32_t count = be16(tree.at(r + 4));
    tree.half(static_cast<const CameraBankDirectory*>(tree.host_root())->count, r + 4, "the bank's count");
    uint32_t list = 0;
    if (!tree.link(r, root->motions, 4 * count, "the bank's motions", list))
        return;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t at = 0;
        const NJS_MOTION* motion = root->motions[i];
        if (!tree.link(list + 4 * i, motion, 0x14, "a bank's motion", at) || !tree.first_visit(at))
            continue;
        ++totals.camera_motions;
        tree.word(motion->nbFrame, at + 4, "a camera motion's nbFrame");
        tree.half(motion->type, at + 8, "a camera motion's type");
        tree.half(motion->inp_fn, at + 0xA, "a camera motion's inp_fn");
        if (motion->type != 0x1C1 || (motion->inp_fn & ~0xC0u) != 4) {
            fail("the camera motion at " + hex(at) + " is not of type 0x1C1 with four channels");
            continue;
        }
        uint32_t row = 0;
        if (tree.link(at, motion->mdata, 0x20, "a camera motion's row", row)) {
            const auto* host = static_cast<const CameraMotionRow*>(motion->mdata);
            for (uint32_t channel = 0; channel < 4; ++channel) {
                tree.word(host->nb[channel], row + 0x10 + 4 * channel, "a camera row's nb");
                const uint32_t words = channel < 2 ? 4 : 2;
                uint32_t keys = 0;
                if (!tree.link(row + 4 * channel, host->p[channel], 4 * words * host->nb[channel],
                               "a camera row's keys", keys))
                    continue;
                const auto* key = static_cast<const uint32_t*>(host->p[channel]);
                for (uint32_t k = 0; k < words * host->nb[channel]; ++k)
                    tree.word(key[k], keys + 4 * k, "a camera key's word");
                totals.camera_keys += host->nb[channel];
            }
        }
        const auto* bank = reinterpret_cast<const CameraBankMotion*>(motion);
        uint32_t camera = 0;
        if (tree.link(at + 0xC, bank->action.camera, 0x40, "an action's camera", camera)) {
            const auto* words = reinterpret_cast<const uint32_t*>(bank->action.camera);
            for (uint32_t k = 0; k < 0x10; ++k)
                tree.word(words[k], camera + 4 * k, "an action's camera word");
        }
        uint32_t back = 0;
        if (tree.link(at + 0x10, bank->action.motion, 0x14, "an action's motion", back) && back != at)
            fail("the action at " + hex(at + 0xC) + " points at another motion");
    }
}

// A radar map as the radar reads it: RadarRegionMap's count and regions (TRaderMapCore.cpp:950-968,1200,1240), each
// region's words and its model, an NJS_OBJECT tree of Ginja models read as the scene's are.
void compare_radar(Tree& tree) {
    const auto* root = static_cast<const RadarRegionMap*>(tree.host_root());
    const uint32_t r = tree.root();
    tree.word(root->count, r + 8, "the map's count");
    uint32_t to = 0;
    tree.link(r + 4, root->textures, 8, "the map's textures", to);
    uint32_t regions = 0;
    if (!tree.link(r, root->regions, 0x28u * static_cast<uint32_t>(root->count), "the map's regions", regions))
        return;
    for (int32_t i = 0; i < root->count; ++i) {
        const uint32_t at = regions + 0x28 * static_cast<uint32_t>(i);
        const RadarRegion& region = root->regions[i];
        ++totals.radar_regions;
        tree.half(static_cast<uint16_t>(region.id), at, "a region's id");
        tree.half(static_cast<uint16_t>(region.flags), at + 2, "a region's flags");
        tree.word(region.x, at + 4, "a region's x");
        tree.word(region.y, at + 8, "a region's y");
        tree.word(region.z, at + 0xC, "a region's z");
        for (uint32_t k = 0; k < 3; ++k)
            tree.word(region.angles[k], at + 0x10 + 4 * k, "a region's angles");
        tree.word(region.fade, at + 0x1C, "a region's fade");
        tree.word(region.radius, at + 0x20, "a region's radius");
        if (tree.link(at + 0x24, region.model, 0x38, "a region's model", to))
            compare_node(tree, to, static_cast<const NJS_OBJECT*>(region.model));
    }
}

// A t.rel as create_texture_wave_tasks reads it (TScene.cpp:1049-1055): TextureWaveEntry records up to a negative
// texture_index, each a GVR's bytes, its 0x20 bytes of header and the width times the height texels, read as
// init_image_buffer reads them, and its displacement map, the width times the height bytes of x and of y, read by
// distort_image (psoLoadTexture.cpp:215-255) through displacement_map.
void compare_texture_wave(Tree& tree) {
    const auto* root = static_cast<PvrWaveEntry* const*>(tree.host_root());
    uint32_t entries = 0;
    if (!tree.link(tree.root(), *root, 0xC, "the root's records", entries))
        return;
    for (uint32_t i = 0;; ++i) {
        const uint32_t at = entries + 0xC * i;
        const PvrWaveEntry& entry = (*root)[i];
        tree.half(static_cast<uint16_t>(entry.texture_index), at, "a record's texture_index");
        if (entry.texture_index < 0)
            break;
        ++totals.waves;
        uint32_t image = 0;
        if (!tree.link(at + 4, entry.image, 0x20, "a record's image", image))
            continue;
        const uint32_t width = be16(tree.at(image + 0x1C)), height = be16(tree.at(image + 0x1E));
        const uint32_t texels = 0x20 + 2 * width * height;
        uint32_t map = 0;
        if (tree.link(at + 4, entry.image, texels, "a record's image", image))
            tree.bytes(entry.image, image, texels, "a GVR, its bytes as the console's,");
        if (tree.link(at + 8, entry.displacement_map, 2 * width * height, "a record's displacement map", map))
            tree.bytes(entry.displacement_map, map, 2 * width * height, "a displacement map");
        totals.wave_bytes += texels + 2 * width * height;
    }
}

// AdEnding.rel, the ending's credit lines: the pointers from the root to the data's end, each to its line's string,
// read as TAdEndText reads them up to the first line that begins with '*' (TAdEndText.cpp:255,293).
void compare_credit_lines(Tree& tree) {
    const auto* lines = static_cast<const char* const*>(tree.host_root());
    const uint32_t count = (tree.size() - tree.root()) / 4;
    bool last = false;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t to = 0;
        if (!tree.link(tree.root() + 4 * i, lines[i], 1, "a line", to))
            continue;
        const auto* console = reinterpret_cast<const char*>(tree.at(to));
        if (std::strncmp(lines[i], console, tree.size() - to) != 0)
            fail("the line at " + hex(to) + " is not the console's");
        last = last || lines[i][0] == '*';
        ++totals.credit_lines;
    }
    if (!last)
        fail("no line begins with '*', where TAdEndText stops");
}

const char* recipe_of(const std::string& path) {
    const preburst_import::Rule* rule = preburst_import::match(path.c_str());
    return rule != nullptr && rule->kind == preburst_import::Kind::convert ? rule->recipe : nullptr;
}

bool is(const char* recipe, const char* name) { return recipe != nullptr && std::strcmp(recipe, name) == 0; }

// The block an online lobby's scene loader reads the file at path into, or 0 for a file of no lobby. The lobbies,
// Scene/map_lobby_* and the soccer fields' Scene/map_soccer*, take one block of a fixed size in turn, the console's,
// and the loader loads nothing from a file past it: 0x80000 bytes for n.rel or nm.rel, 0x10000 for c.rel and 256 for
// the .tam, b.bin and i.bin (TScene.cpp:503, 546, 608, 638 and 665).
size_t lobby_block_of(const std::string& path) {
    if (path.rfind("Scene/map_lobby_", 0) != 0 && path.rfind("Scene/map_soccer", 0) != 0)
        return 0;
    const auto ends = [&](const char* tail) {
        const size_t n = std::strlen(tail);
        return path.size() >= n && path.compare(path.size() - n, n, tail) == 0;
    };
    if (ends("n.rel") || ends("nm.rel"))
        return 0x80000;
    if (ends("c.rel"))
        return 0x10000;
    if (ends(".tam") || ends("b.bin") || ends("bm.bin") || ends("i.bin"))
        return 256;
    return 0;
}

// ---- A scene built here ----

// An fmt2 scene of one section, laid out as the disc's: a static object whose flags hold 0x200, its first word an
// indirect record whose node is a tree of two, with a scroll of 0x18 bytes, and an animated object of a position and a
// quaternion, type 0x2001. The console's bytes, and the slots that hold its pointers.
struct SceneFixture {
    std::vector<uint8_t> data;
    std::vector<uint64_t> slots;
    uint32_t root = 0;
};

namespace fixture_at {
constexpr uint32_t node = 0x00, child = 0x38, moving = 0x70, record = 0xA8, uv = 0xB8, positions = 0xD0,
                   quaternions = 0xE0, row = 0xF4, motion = 0x104, statics = 0x110, animated = 0x120, section = 0x140,
                   root = 0x174, end = 0x1A0; // the root's 0x18 bytes and zeros to 32
} // namespace fixture_at

SceneFixture scene_fixture() {
    namespace at = fixture_at;
    SceneFixture f;
    f.data.assign(at::end, 0);
    f.root = at::root;
    uint8_t* d = f.data.data();
    const auto word = [&](uint32_t offset, uint32_t value) {
        preburst_import::store32(d + offset, value, Order::console);
    };
    const auto half = [&](uint32_t offset, uint16_t value) {
        preburst_import::store16(d + offset, value, Order::console);
    };
    const auto real = [&](uint32_t offset, float value) {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof bits);
        word(offset, bits);
    };
    const auto pointer = [&](uint32_t offset, uint32_t target) {
        word(offset, target);
        f.slots.push_back(offset);
    };
    // The trees: a node and its child, and the moving object's node.
    for (const uint32_t n : {at::node, at::child, at::moving}) {
        word(n, 0x17);
        for (uint32_t i = 0; i < 3; ++i) {
            real(n + 0x08 + 4 * i, 1.5f + n + i);
            word(n + 0x14 + 4 * i, 0x100 * (i + 1) + n);
            real(n + 0x20 + 4 * i, 1.0f);
        }
        real(n + 0x34, 0.25f);
    }
    pointer(at::node + 0x2C, at::child);
    // The indirect record: its node, no effect, and the material's sampler, id, scale and effect id.
    pointer(at::record, at::node);
    word(at::record + 8, 0x11223344);
    half(at::record + 0xC, 0x55);
    d[at::record + 0xE] = 3;
    d[at::record + 0xF] = 9;
    // The scroll, its buffer word 0.
    half(at::uv, 1);
    half(at::uv + 2, 2);
    real(at::uv + 4, 0.5f);
    real(at::uv + 8, 0.75f);
    real(at::uv + 0xC, 0.125f);
    real(at::uv + 0x10, -0.0625f);
    // The motion: a position key and a quaternion key for its one node.
    word(at::positions, 0);
    real(at::positions + 4, 1.0f);
    real(at::positions + 8, 2.0f);
    real(at::positions + 0xC, 3.0f);
    word(at::quaternions, 0);
    real(at::quaternions + 4, 1.0f);
    real(at::quaternions + 8, 0.0f);
    real(at::quaternions + 0xC, 0.5f);
    real(at::quaternions + 0x10, -0.5f);
    pointer(at::row, at::positions);
    pointer(at::row + 4, at::quaternions);
    word(at::row + 8, 1);
    word(at::row + 0xC, 1);
    pointer(at::motion, at::row);
    word(at::motion + 4, 1);
    half(at::motion + 8, NJD_MTYPE_POS_0 | NJD_MTYPE_QUAT_1);
    half(at::motion + 0xA, 2);
    // The objects, the section and the root.
    pointer(at::statics, at::record);
    pointer(at::statics + 4, at::uv);
    word(at::statics + 0xC, 0x10204);
    pointer(at::animated, at::moving);
    pointer(at::animated + 4, at::motion);
    real(at::animated + 0x10, 1.0f);
    word(at::animated + 0x1C, 0x10000);
    real(at::section + 4, 10.0f);
    real(at::section + 0x1C, 100.0f);
    pointer(at::section + 0x20, at::statics);
    pointer(at::section + 0x24, at::animated);
    word(at::section + 0x28, 1);
    word(at::section + 0x2C, 1);
    std::memcpy(d + at::root, "fmt2", 4);
    half(at::root + 8, 1);
    real(at::root + 0xC, 200.0f);
    pointer(at::root + 0x10, at::section);
    std::sort(f.slots.begin(), f.slots.end());
    return f;
}

// The fixture written as a relocatable file and converted by host_scene; false, with why, when it refuses it.
bool convert_fixture(const SceneFixture& f, std::vector<uint8_t>& file, preburst_import::Bytes& host,
                     std::string& why) {
    preburst_import::Bytes written;
    if (!preburst_import::write_inline(f.data.data(), f.data.size(), f.slots, f.root, preburst_import::RelTrailer{},
                                       Order::console, written, why)) {
        why = "the fixture cannot be written: " + why;
        return false;
    }
    file.assign(written.begin(), written.end());
    return preburst_import::host_scene(file.data(), file.size(), host, why);
}

// A change to the fixture that host_scene must refuse, with a reason that holds expect.
void refused(const char* what, SceneFixture f, const std::function<void(SceneFixture&)>& change, const char* expect) {
    where = what;
    change(f);
    std::vector<uint8_t> file;
    preburst_import::Bytes host;
    std::string why;
    if (convert_fixture(f, file, host, why))
        fail("host_scene converts it");
    else if (why.find(expect) == std::string::npos)
        fail("host_scene refuses it for another reason: " + why);
}

} // namespace

// The fixture scene converted, relocated and read by the game's types as compare_scene reads the disc's, its indirect
// record, scroll and quaternion keys read by name too, the same with bytes its root does not reach, which become a
// gap, and four changes to it refused before the walk.
int preburst_check_scene_fixture() {
    namespace at = fixture_at;
    const SceneFixture f = scene_fixture();
    where = "the fixture";
    std::vector<uint8_t> file;
    preburst_import::Bytes host;
    std::string why;
    if (!convert_fixture(f, file, host, why)) {
        fail("host_scene refuses it: " + why);
    } else {
        Tree tree;
        if (tree.load(file, host)) {
            compare_scene(tree);
            if (totals.indirects != 1 || totals.fmt2_uvs != 1 || totals.quat_motions != 1 || totals.nodes != 3)
                fail("compare_scene reads " + std::to_string(totals.indirects) + " indirect records, " +
                     std::to_string(totals.fmt2_uvs) + " fmt2 scrolls, " + std::to_string(totals.quat_motions) +
                     " quaternion motions and " + std::to_string(totals.nodes) + " nodes, not 1, 1, 1 and 3");
            const auto* root = static_cast<const SceneMaterialRoot*>(tree.host_root());
            const SceneMaterialStatic& object = root->sections[0].objects[0];
            const SceneMaterialAnimated& moving = root->sections[0].animated[0];
            // What the game reads of them: the record's node as resolve_indirect_node_record does, the record's
            // fields init_material_nodes tests, the scroll's buffer initialize_fmt2_materials fills, and the
            // quaternion key the sampler reads.
            const SceneIndirectRecord* record = object.indirect;
            if (record->node == nullptr || record->node->child == nullptr || record->node->pos[0] != 1.5f ||
                record->node->child->pos[0] != 1.5f + at::child)
                fail("the indirect record's node is not the fixture's tree");
            if (record->effect != nullptr || record->sampler != 0x11223344 || record->material_id != 0x55 ||
                record->scale != 3 || record->effect_id != 9)
                fail("the indirect record's fields are not the fixture's");
            if (object.uv->buffer != nullptr || object.uv->du != 0.125f || object.uv->dv != -0.0625f)
                fail("the scroll is not the fixture's, its buffer NULL");
            const auto* row = static_cast<const NJS_MDATA2*>(moving.motion->mdata);
            const auto* quaternion = static_cast<const NJS_MKEY_QUAT*>(row->p[1]);
            if (moving.node->pos[0] != 1.5f + at::moving || row->nb[1] != 1 || quaternion->key[2] != 0.5f ||
                quaternion->key[3] != -0.5f)
                fail("the moving object's quaternion key is not the fixture's");
        }
    }
    // The fixture with bytes its root does not reach, after the root: a node, and a word that points at it, which no
    // object names. host_scene keeps their place as one gap of the fill from the root's end, the word's slot not the
    // host's, and the tree is read as before.
    {
        where = "the fixture with bytes its root does not reach";
        SceneFixture g = f;
        const uint32_t island = at::end, pointer = island + 0x38, gap_bytes = pointer + 8 - (at::root + 0x18);
        g.data.resize(pointer + 8, 0);
        preburst_import::store32(g.data.data() + island, 0x17, Order::console);
        preburst_import::store32(g.data.data() + island + 0x20, 0x3F800000, Order::console);
        preburst_import::store32(g.data.data() + pointer, island, Order::console);
        g.slots.push_back(pointer);
        std::vector<uint8_t> gap_file;
        preburst_import::Bytes gap_host;
        preburst_import::Relocatable plain, listed;
        if (!convert_fixture(g, gap_file, gap_host, why)) {
            fail("host_scene refuses it: " + why);
        } else if (!preburst_import::read_inline(host.data(), host.size(), Order::host, plain, why) ||
                   !preburst_import::read_inline(gap_host.data(), gap_host.size(), Order::host, listed, why)) {
            fail("a host's file cannot be read back: " + why);
        } else {
            if (!plain.gaps.empty() || listed.gaps.size() != 1 || listed.gaps[0].size != gap_bytes ||
                listed.gaps[0].offset + gap_bytes > listed.trailer.reloc_offset || listed.slots != plain.slots)
                fail("the host's file lists " + std::to_string(listed.gaps.size()) + " gaps and " +
                     std::to_string(listed.slots.size()) + " slots, not one gap of " + std::to_string(gap_bytes) +
                     " bytes and the " + std::to_string(plain.slots.size()) + " slots of the fixture without them");
            const Totals before = totals;
            Tree tree;
            if (tree.load(gap_file, gap_host)) {
                compare_scene(tree);
                if (totals.nodes != before.nodes + 3 || totals.gaps != before.gaps + 1 ||
                    totals.gap_bytes != before.gap_bytes + gap_bytes)
                    fail("compare_scene reads " + std::to_string(totals.nodes - before.nodes) + " nodes beside " +
                         std::to_string(totals.gaps - before.gaps) + " gaps, not 3 beside 1");
            }
        }
    }
    refused(
        "an indirect object's flags no disc's scene holds", f,
        [](SceneFixture& g) { preburst_import::store32(g.data.data() + at::statics + 0xC, 0x10206, Order::console); },
        "with bits no scene on the disc holds");
    refused(
        "an indirect record with an effect", f,
        [](SceneFixture& g) { preburst_import::store32(g.data.data() + at::record + 4, 0x40, Order::console); },
        "names an effect");
    refused(
        "an fmt2 scroll with a buffer", f,
        [](SceneFixture& g) { preburst_import::store32(g.data.data() + at::uv + 0x14, 0x40, Order::console); },
        "holds a buffer");
    refused(
        "a quaternion motion with a scale", f,
        [](SceneFixture& g) {
            preburst_import::store16(g.data.data() + at::motion + 8,
                                     NJD_MTYPE_POS_0 | NJD_MTYPE_QUAT_1 | NJD_MTYPE_SCL_2, Order::console);
        },
        "where a scene's are");
    if (failures != 0)
        std::printf("preburst_scene_fixture: %d failed\n", failures);
    else
        std::printf("preburst_scene_fixture: an fmt2 scene of an indirect record, a scroll of 0x18 bytes and a "
                    "quaternion motion read as the console's; bytes its root does not reach kept as one gap; 4 "
                    "changes refused\n");
    return failures == 0 ? 0 : 1;
}

int preburst_check_scene_files(const char* dir) {
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_scene_files: %s: skipped\n", why.c_str());
        return 77;
    }
    size_t scenes = 0, collisions = 0;
    for (const std::string& path : disc.files()) {
        const char* recipe = recipe_of(path);
        if (recipe == nullptr)
            continue;
        where = path;
        std::vector<uint8_t> file;
        if (!disc.read(path.c_str(), file)) {
            fail("the disc's file cannot be read");
            continue;
        }
        preburst_import::Bytes host;
        bool converted = true;
        if (is(recipe, "rel.scene"))
            converted = preburst_import::host_scene(file.data(), file.size(), host, why);
        else if (is(recipe, "rel.collision"))
            converted = preburst_import::host_collision(file.data(), file.size(), host, why);
        else if (is(recipe, "table.texture_animation"))
            converted = preburst_import::host_texture_animation(file.data(), file.size(), host, why);
        else if (is(recipe, "table.room_visibility"))
            converted = preburst_import::host_room_visibility(file.data(), file.size(), host, why);
        else if (is(recipe, "table.material_info"))
            converted = preburst_import::host_material_info(file.data(), file.size(), host, why);
        else if (is(recipe, "gsl"))
            converted = preburst_import::host_gsl(path.c_str(), file.data(), file.size(), host, why);
        else if (is(recipe, "rel.set_data_table"))
            converted = preburst_import::host_set_data_table(file.data(), file.size(), host, why);
        else if (is(recipe, "rel.camera_bank"))
            converted = preburst_import::host_camera_bank(file.data(), file.size(), host, why);
        else if (is(recipe, "rel.radar"))
            converted = preburst_import::host_radar(file.data(), file.size(), host, why);
        else if (is(recipe, "rel.texture_wave"))
            converted = preburst_import::host_texture_wave(file.data(), file.size(), host, why);
        else if (is(recipe, "rel.credit_lines"))
            converted = preburst_import::host_credit_lines(file.data(), file.size(), host, why);
        else
            continue;
        if (!converted) {
            fail(std::string("the importer's ") + recipe + " refuses it: " + why);
            continue;
        }
        if (const size_t block = lobby_block_of(path)) {
            ++totals.lobby_files;
            if (host.size() * totals.lobby_fullest_block > totals.lobby_fullest * block) {
                totals.lobby_fullest = host.size();
                totals.lobby_fullest_block = block;
            }
            if (host.size() > block)
                fail("the host's file is " + std::to_string(host.size()) + " bytes, past the lobby loader's block of " +
                     std::to_string(block));
        }
        if (is(recipe, "rel.scene") || is(recipe, "rel.collision") || is(recipe, "rel.set_data_table") ||
            is(recipe, "rel.camera_bank") || is(recipe, "rel.radar") || is(recipe, "rel.texture_wave") ||
            is(recipe, "rel.credit_lines")) {
            Tree tree;
            if (!tree.load(file, host))
                continue;
            if (is(recipe, "rel.camera_bank")) {
                compare_camera_bank(tree);
                ++totals.camera_banks;
            } else if (is(recipe, "rel.radar")) {
                compare_radar(tree);
                ++totals.radar_maps;
            } else if (is(recipe, "rel.texture_wave")) {
                compare_texture_wave(tree);
                ++totals.wave_files;
            } else if (is(recipe, "rel.credit_lines")) {
                compare_credit_lines(tree);
            } else if (is(recipe, "rel.scene")) {
                compare_scene(tree);
                ++scenes;
            } else if (is(recipe, "rel.set_data_table")) {
                compare_set_table(tree);
                ++totals.set_tables;
                // update_drop_item and load_item_data read a table no larger than their buffer, the console's 0x24B8
                // bytes (FloorWaveEvents.cpp:261,293,297), the host's PREBURST_SET_DATA_TABLE_BYTES (step 16b's E3).
                totals.set_table_most = std::max(totals.set_table_most, host.size());
                if (host.size() > PREBURST_SET_DATA_TABLE_BYTES)
                    fail("the host's table is " + std::to_string(host.size()) + " bytes, past the host's buffer of " +
                         std::to_string(PREBURST_SET_DATA_TABLE_BYTES));
            } else {
                compare_collision(tree);
                ++collisions;
            }
        } else if (is(recipe, "table.texture_animation")) {
            compare_tam(file, host);
        } else if (is(recipe, "table.room_visibility")) {
            compare_rooms(file, host);
        } else if (is(recipe, "table.material_info")) {
            compare_infos(file, host);
        } else {
            compare_gsl(path.c_str(), file, host);
        }
    }
    std::printf(
        "preburst_scene_files: %zu scenes read by SceneMaterialRoot, tag fmt1 or fmt2: %zu sections, %zu objects, %zu "
        "animated, %zu nodes, %zu Ginja models of %zu vertex arrays (%zu bytes) and %zu draw records (%zu "
        "parameters, %zu display list bytes), %zu motions of %zu rows and %zu keys, %zu UVs, %zu cycles, %zu "
        "textures, %zu indirect records, %zu fmt2 scrolls, %zu quaternion motions; %zu of the scenes hold %zu gaps "
        "of %zu bytes their roots do not reach, each the importer's fill and none pointed into\n",
        scenes, totals.sections, totals.statics, totals.animated, totals.nodes, totals.models, totals.arrays,
        totals.array_bytes, totals.records, totals.parameters, totals.display_bytes, totals.motions, totals.rows,
        totals.keys, totals.uvs, totals.cycles, totals.textures, totals.indirects, totals.fmt2_uvs, totals.quat_motions,
        totals.gap_files, totals.gaps, totals.gap_bytes);
    std::printf("preburst_scene_files: %zu collision read by CsnGroup: %zu groups, %zu vertices, %zu faces\n",
                collisions, totals.groups, totals.vertices, totals.faces);
    std::printf("preburst_scene_files: %zu .tam (%zu UV records, %zu frame segments), %zu room tables (%zu rooms), "
                "%zu material tables (%zu entries)\n",
                totals.tam_files, totals.uv_records, totals.frame_segments, totals.room_files, totals.rooms,
                totals.info_files, totals.infos);
    std::printf("preburst_scene_files: %zu GSLs read by GslArchiveEntry: %zu members, %zu converted, %zu left out\n",
                totals.archives, totals.members, totals.converted, totals.absent);
    std::printf("preburst_scene_files: %zu set data tables read by MapSetModule: %zu areas, %zu layouts, %zu entries; "
                "the largest %zu bytes on the host, of the host buffer's %d (the console's 9400)\n",
                totals.set_tables, totals.set_areas, totals.set_layouts, totals.set_entries, totals.set_table_most,
                PREBURST_SET_DATA_TABLE_BYTES);
    std::printf("preburst_scene_files: %zu camera banks read by CameraBankDirectory: %zu motions, %zu keys; %zu radar "
                "maps read by RadarRegionMap: %zu regions; %zu texture wave files read by TextureWaveEntry: %zu "
                "records, %zu bytes of images and maps\n",
                totals.camera_banks, totals.camera_motions, totals.camera_keys, totals.radar_maps, totals.radar_regions,
                totals.wave_files, totals.waves, totals.wave_bytes);
    std::printf("preburst_scene_files: %zu credit lines read as TAdEndText reads them\n", totals.credit_lines);
    std::printf("preburst_scene_files: %zu files of the online lobbies, each within its loader's fixed block, the "
                "fullest %zu bytes of %zu\n",
                totals.lobby_files, totals.lobby_fullest, totals.lobby_fullest_block);
    where = "the disc";
    if (totals.lobby_files == 0)
        fail("the importer converts no file of the online lobbies");
    if (totals.credit_lines == 0)
        fail("rel.credit_lines converts no file of the disc");
    if (totals.indirects == 0 || totals.fmt2_uvs == 0 || totals.quat_motions == 0)
        fail("a kind of step 16d's scenes, an indirect record, an fmt2 scroll or a quaternion motion, is on no "
             "converted scene");
    if (totals.camera_banks == 0 || totals.radar_maps == 0 || totals.wave_files == 0)
        fail("a recipe of step 16c converts no file of the disc");
    // The bytes the release's scenes hold that their roots do not reach, each classed against its file's relocation
    // table as no reached object's (docs/architecture.md, The scenes' gaps). The walk keeps whatever a root does not
    // reach as a gap and refuses none, so a change to the schema that cuts a pointer off shows only here: as more.
    if (totals.gap_files != 156 || totals.gaps != 1266 || totals.gap_bytes != 21014616)
        fail("the scenes' gaps are not the release's 1266 of 21014616 bytes in 156 scenes");
    if (scenes == 0 || collisions == 0 || totals.tam_files == 0 || totals.room_files == 0 || totals.info_files == 0 ||
        totals.archives == 0 || totals.set_tables == 0)
        fail("a recipe of step 16b converts no file of the disc");
    if (failures != 0)
        std::printf("preburst_scene_files: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
