// SPDX-License-Identifier: GPL-3.0-or-later
// The importer's Ninja archives as the game reads them (preburst_ninja_bml_disc): each BML of the player's disc that a
// row converts (importer/rules.cpp), laid out for the host by the importer (host_bml), and each chunk of each member
// relocated by both of the game's relocators, with the port's overrides, as BmlResource::allocate_bml_chunk calls
// them (BmlResource.cpp:114-124): read_ninja_chunk into an arena, as a resource with one does, and
// load_nj_chunk_model_resource into a block of xmalloc's, here the host's heap. The game's own types then read each
// host body, and every value they read is checked against the console's bytes, read big-endian, NJS_OBJECT by
// sonarlib's Ninja kit: each node's transform and links, each chunk model's bounds and lists (put in the host's order
// by the kit), each texture's name and fields, each motion's fields, rows and keys, and each shape motion's rows, keys
// and floats. Each pointer must land in its body, and one console offset must become one host address wherever it is
// pointed at. The members' chunks are those the game's loops read, up to the same bound (BmlResource.cpp:427, :475; one
// chunk for a motion, :459). The dolphin's archive is read as its recipe lays it out, bml-dolphin.ninja: its body's
// motion with packed angle keys. Skipped (77) without the disc.
#include "types.h"
#include "ginja/GinjaMaterialState.h"
#include "ginja/GinjaModel.h"
#include "ginja/TextureLoad.h"
#include "pso/item/TItemLoad.h"
#include "pso/item/TLoadInfo.h"
#include "ginja/AllocatorCallbacks.h"
#include "pso/system/DataBlockRelocation.h"
#include "pso/system/MallocLoadFilePrc.h"
#include "pso/system/NinjaChunk.h"
#include "pso/system/NinjaTypes.h"
#include "pso/system/prs.h"
#include "pso/system/scene/TSceneMaterial.h"
#include "pso/ui/charcreate/CharacterAppearanceTables.h"
#include "pso/ui/charcreate/CharacterLoadBuffer.h"
#include "pso/ui/charcreate/TChCrLoadReq.h"
#include "walk_roots.h"
#include "preburst_seam.h"

#include "disc_image.hpp"
#include "preburst_import.hpp"

#include <sonar/fmt/afs/afs.h>
#include <sonar/kit/ninja/ninja.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstddef>
#if defined(_WIN32)
#include <malloc.h>
#endif
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using preburst_import::Bml;
using preburst_import::BmlReader;
using preburst_import::Order;

int failures = 0;

// The test that is running, and where a check is: the file, the member and the chunk.
const char* test = "";
std::string where;

void fail(const std::string& what) {
    if (++failures <= 50)
        std::printf("%s: %s: %s\n", test, where.c_str(), what.c_str());
}

std::string hex(uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof text, "0x%llX", static_cast<unsigned long long>(value));
    return text;
}

// The host's heap for xmalloc while the test runs: the relocators' blocks, which the test frees. Each is on 32 bytes,
// as OSAllocFromHeap gives the game's (memory.cpp:52-54), and as GX reads a Ginja model's display lists.
#if defined(_WIN32)
void* host_allocate(u32 size) { return _aligned_malloc((size_t{size} + 32) & ~size_t{31}, 32); }
void host_release(void* block) { _aligned_free(block); }
#else
void* host_allocate(u32 size) { return std::aligned_alloc(32, (size_t{size} + 32) & ~size_t{31}); }
void host_release(void* block) { std::free(block); }
#endif
void* host_allocate_zeroed(s32 count, s32 size) {
    const size_t bytes = size_t(count) * size_t(size);
    void* block = host_allocate(static_cast<u32>(bytes));
    if (block != nullptr)
        std::memset(block, 0, bytes);
    return block;
}
#if defined(_WIN32)
void* host_reallocate(void* block, u32 size) { return _aligned_realloc(block, (size_t{size} + 32) & ~size_t{31}, 32); }
#else
void* host_reallocate(void* block, u32 size) { return std::realloc(block, size); }
#endif
const AllocatorCallbacks host_heap = {host_allocate, host_release, host_allocate_zeroed, host_reallocate};

// The address the kit is told the console's body starts at: offsets in the body are added to it.
constexpr uint32_t console_base = 0x80800000u;

uint32_t be32(const uint8_t* p) { return preburst_import::load32(p, Order::console); }
uint16_t be16(const uint8_t* p) { return preburst_import::load16(p, Order::console); }

bool same_bits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }
bool same_bits(float a, uint32_t b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// What the whole run read.
struct Totals {
    size_t archives = 0, members = 0, chunks = 0, nodes = 0, models = 0, lists = 0, list_bytes = 0, textures = 0,
           motions = 0, rows = 0, keys = 0, shape_files = 0, samples = 0, afs_files = 0, afs_archives = 0,
           part_files = 0, object_files = 0, prs_members = 0, shape_motions = 0, shape_rows = 0, shape_keys = 0,
           shape_floats = 0;
};
Totals totals;

// A console pointer: whether it points, and at what offset of its data. A word of 0 is none, but where the data's
// relocator adds the base to it, as relocate_data_block_pointers does to each slot its table lists.
struct Target {
    bool points;
    uint32_t offset;
};

// One console body and one relocated host copy of it, compared. zeros are the console's slots holding 0 that its
// relocator makes pointers to the body's first byte: none for a chunk, whose relocators leave them NULL.
class Compare {
  public:
    Compare(const uint8_t* console, uint32_t console_size, const uint8_t* member_end, const void* host,
            uint32_t host_size, std::set<uint32_t> zeros = {})
        : console_(console), console_size_(console_size), host_(static_cast<const uint8_t*>(host)),
          host_size_(host_size), zeros_(std::move(zeros)) {
        buffer_.data = console;
        buffer_.size = static_cast<size_t>(member_end - console);
        buffer_.base = console_base;
        source_.memory = sl_ninja_buffer_memory;
        source_.user = &buffer_;
        source_.pointer_base = console_base;
    }

    // A motion's angle keys read as NJS_MKEY_SA, three 16-bit angles at a 16-bit frame, as the mags' are
    // (set_motion_packed_rotation, MotionContext.cpp:151-152), not as NJS_MKEY_A.
    Compare& packed_angles() {
        packed_ = true;
        return *this;
    }

    void chunk(uint32_t tag) {
        switch (tag) {
        case 0x4E4A434D: // NJCM: the root at the body's start, where no pointer can point (0 is none)
            if (console_size_ < 0x34 || host_size_ < node_bytes)
                fail("an NJCM shorter than its root object");
            else
                object_tree(0, reinterpret_cast<const NJS_OBJECT*>(host_), 0);
            break;
        case 0x474A434D: // GJCM: an NJCM whose nodes hold Ginja models (importer/preburst.schema, GinjaObject)
            if (console_size_ < 0x34 || host_size_ < node_bytes) {
                fail("a GJCM shorter than its root object");
            } else {
                ginja_ = true;
                object_tree(0, reinterpret_cast<const NJS_OBJECT*>(host_), 0);
            }
            break;
        case 0x4E4A544C: // NJTL
            texture_list();
            break;
        case 0x4E4D444D: // NMDM
            motion();
            break;
        case 0x4E53534D: // NSSM
            shape_motion();
            break;
        default: fail("a chunk of type " + hex(tag) + ", which the test does not read"); break;
        }
    }

    // A shape file's sample sets, from its root at the console's offset root and the host's root: each set's 7
    // objects, each object tree compared once however many sets name it.
    void sample_sets(uint32_t root, const void* const* const* host, uint32_t sets) {
        for (uint32_t set = 0; set < sets; ++set) {
            const Target samples = target_at(root + 4 * set);
            if (!link(samples, host[set], 7 * sizeof(void*), "a sample set"))
                continue;
            if (console_size_ - samples.offset < 7 * 4) {
                fail("the sample set at " + hex(samples.offset) + " passes the console's data");
                continue;
            }
            for (uint32_t i = 0; i < 7; ++i) {
                const Target sample = target_at(samples.offset + 4 * i);
                const auto* object = static_cast<const NJS_OBJECT*>(host[set][i]);
                if (!link(sample, object, node_bytes, "a sample"))
                    continue;
                ++totals.samples;
                if (objects_.count(sample.offset) == 0)
                    object_tree(sample.offset, object, 0);
            }
        }
    }

    // A relocatable file's root word at the console's offset root, and the host's NJS_OBJECT * read from the host's:
    // the tree compared.
    void root_object(uint32_t root, const NJS_OBJECT* host) {
        const Target object = target_at(root);
        if (link(object, host, node_bytes, "the root's object"))
            object_tree(object.offset, host, 0);
    }

  private:
    // The console's pointer at a slot of its body.
    Target target_at(uint32_t slot) const {
        const uint32_t word = be32(console_ + slot);
        return {word != 0 || zeros_.count(slot) != 0, word};
    }

    // Whether bytes at the host's p lie in its body.
    bool in_host(const void* p, size_t bytes) const {
        const auto* at = static_cast<const uint8_t*>(p);
        return at >= host_ && at <= host_ + host_size_ && static_cast<size_t>(host_ + host_size_ - at) >= bytes;
    }

    // A console pointer and the host's pointer from the same field: both none or both something, the host's in its
    // body for bytes, and the same host address wherever the console points at the same offset.
    bool link(Target target, const void* host, size_t bytes, const char* what) {
        const uint32_t console = target.offset;
        if (target.points != (host != nullptr)) {
            fail(std::string(what) + ": the console's " + (target.points ? "points at " + hex(console) : "is none") +
                 ", the host's " + (host == nullptr ? "is NULL" : "is not"));
            return false;
        }
        if (!target.points)
            return false;
        // The body's end, for nothing there: an empty list's pointer, as an NJTL of no textures may hold.
        if (console > console_size_ || (console == console_size_ && bytes != 0)) {
            fail(std::string(what) + " at " + hex(console) + ", past the console's body");
            return false;
        }
        if (!in_host(host, bytes)) {
            fail(std::string(what) + ": the host's pointer is not in its body for " + std::to_string(bytes) + " bytes");
            return false;
        }
        const auto [at, added] = targets_.try_emplace(console, host);
        if (!added && at->second != host) {
            fail(std::string(what) + ": the console's offset " + hex(console) + " is two addresses in the host's body");
            return false;
        }
        return true;
    }

    // ---- NJCM ----

    // The host's bytes of a node the game reads: the files hold none of quat_w, which only evalflags 0x400 reads,
    // and no node on the disc sets it (importer/preburst.schema, NjsChunkObject).
    static constexpr size_t node_bytes = offsetof(NJS_OBJECT, quat_w);

    // The console's pointer in the field at slot that the kit read as address: the kit's address less the base, or
    // none for 0 where the slot holds no listed 0.
    Target pointer_of(uint32_t slot, uint32_t address) const {
        if (address == 0)
            return {zeros_.count(slot) != 0, 0};
        return {true, address - console_base};
    }

    // The object at a console offset, already linked to host, its siblings in a loop and its children by recursion.
    void object_tree(uint32_t offset, const NJS_OBJECT* host, unsigned depth) {
        if (depth > 256) {
            fail("objects nested more than 256 deep: a loop");
            return;
        }
        for (;;) {
            if (!objects_.insert(offset).second) {
                fail("the object at " + hex(offset) + " is reached twice: a loop or a shared node");
                return;
            }
            sl_ninja_object o{};
            if (sl_ninja_read_object(&source_, console_base + offset, &o) != SL_OK) {
                fail("the kit cannot read the console's object at " + hex(offset));
                return;
            }
            ++totals.nodes;
            if (host->evalflags != o.node.flags)
                fail("the object at " + hex(offset) + ": evalflags " + hex(host->evalflags) + ", the console's " +
                     hex(o.node.flags));
            for (int i = 0; i < 3; ++i) {
                if (!same_bits(host->pos[i], o.node.position[i]) || host->ang[i] != o.node.angles[i] ||
                    !same_bits(host->scl[i], o.node.scale[i]))
                    fail("the object at " + hex(offset) + ": its transform differs in axis " + std::to_string(i));
            }
            // The console's NJS_OBJECT holds its model at 4, its child at 0x2C and its sibling at 0x30.
            const Target model = pointer_of(offset + 4, o.model);
            if (ginja_) {
                if (link(model, host->ginja_model, 0x24, "a Ginja model"))
                    ginja_model(model.offset, *reinterpret_cast<const SceneModel*>(host->ginja_model));
            } else if (link(model, host->chunk_model, sizeof(NJS_CNK_MODEL), "a chunk model")) {
                chunk_model(model.offset, *host->chunk_model);
            }
            const Target child = pointer_of(offset + 0x2C, o.child);
            if (link(child, host->child, node_bytes, "a child"))
                object_tree(child.offset, host->child, depth + 1);
            const Target sibling = pointer_of(offset + 0x30, o.sibling);
            if (!link(sibling, host->sibling, node_bytes, "a sibling"))
                return;
            offset = sibling.offset;
            host = host->sibling;
        }
    }

    void chunk_model(uint32_t offset, const NJS_CNK_MODEL& host) {
        if (console_size_ - offset < 0x18) {
            fail("a chunk model at " + hex(offset) + " passes the console's body");
            return;
        }
        ++totals.models;
        const uint8_t* model = console_ + offset;
        for (int i = 0; i < 3; ++i) {
            if (!same_bits(host.center[i], be32(model + 8 + 4 * i)))
                fail("the chunk model at " + hex(offset) + ": its center differs in axis " + std::to_string(i));
        }
        if (!same_bits(host.r, be32(model + 0x14)))
            fail("the chunk model at " + hex(offset) + ": its radius differs");
        list(target_at(offset), host.vertex_list, SL_NINJA_LIST_VERTEX, "a vertex list");
        list(target_at(offset + 4), host.polygon_list, SL_NINJA_LIST_POLYGON, "a polygon list");
    }

    // A Ginja model as draw_ginja_model reads it (GinjaMaterial.cpp:430-500), then the center and radius the files
    // hold after it (importer/preburst.schema, GinjaSceneModel): its vertex arrays up to the one of attribute 0xFF,
    // each array's data and each draw record's display list GX's own streams in the console's order, as
    // preburst_scene_files compares the scene's.
    void ginja_model(uint32_t offset, const SceneModel& host) {
        if (console_size_ - offset < 0x24) {
            fail("a Ginja model at " + hex(offset) + " passes the console's body");
            return;
        }
        ++totals.models;
        const uint8_t* model = console_ + offset;
        const GinjaModel& m = host.model;
        if (m.reserved04 != be32(model + 4) || m.primary_count != be16(model + 0x10) ||
            m.secondary_count != be16(model + 0x12))
            fail("the Ginja model at " + hex(offset) + ": its words differ from the console's");
        for (int i = 0; i < 3; ++i) {
            if (!same_bits(host.center[i], be32(model + 0x14 + 4 * i)))
                fail("the Ginja model at " + hex(offset) + ": its center differs in axis " + std::to_string(i));
        }
        if (!same_bits(host.radius, be32(model + 0x20)))
            fail("the Ginja model at " + hex(offset) + ": its radius differs");
        const Target arrays = target_at(offset);
        if (link(arrays, m.vertices, sizeof(GinjaVertexArray), "a Ginja model's vertex arrays")) {
            for (uint32_t i = 0;; ++i) {
                const uint32_t c = arrays.offset + 0x10 * i;
                if (console_size_ - c < 0x10 || !in_host(m.vertices + i, sizeof(GinjaVertexArray))) {
                    fail("the vertex arrays at " + hex(arrays.offset) + " pass the body before attribute 0xFF");
                    break;
                }
                const GinjaVertexArray& array = m.vertices[i];
                if (array.attribute != console_[c] || array.stride != console_[c + 1] ||
                    array.count != be16(console_ + c + 2) || std::memcmp(array.pad_04, console_ + c + 4, 4) != 0 ||
                    array.size != be32(console_ + c + 0xC))
                    fail("the vertex array at " + hex(c) + " differs from the console's");
                if (array.attribute == 0xFF)
                    break;
                stream(target_at(c + 8), array.data, size_t{array.stride} * array.count, false,
                       "a vertex array's data");
            }
        }
        const struct {
            uint32_t pointer;
            const GinjaDrawRecord* records;
            uint16_t count;
        } passes[] = {{0x08, m.primary, m.primary_count}, {0x0C, m.secondary, m.secondary_count}};
        for (const auto& pass : passes) {
            const Target records = target_at(offset + pass.pointer);
            if (pass.count == 0 && !records.points)
                continue;
            if (!link(records, pass.records, 0x10u * pass.count, "a Ginja model's draw records"))
                continue;
            if (console_size_ - records.offset < 0x10u * pass.count) {
                fail("the draw records at " + hex(records.offset) + " pass the console's body");
                continue;
            }
            for (uint32_t i = 0; i < pass.count; ++i) {
                const uint32_t c = records.offset + 0x10 * i;
                const GinjaDrawRecord& record = pass.records[i];
                if (record.parameter_count != be32(console_ + c + 4) ||
                    record.display_list_size != be32(console_ + c + 0xC)) {
                    fail("the draw record at " + hex(c) + ": its counts differ from the console's");
                    continue;
                }
                const Target parameters = target_at(c);
                if (link(parameters, record.parameters, 8 * record.parameter_count, "a draw record's parameters")) {
                    if (console_size_ - parameters.offset < 8 * record.parameter_count) {
                        fail("the parameters at " + hex(parameters.offset) + " pass the console's body");
                    } else {
                        for (uint32_t j = 0; j < record.parameter_count; ++j) {
                            const GinjaParameter& p = record.parameters[j];
                            const uint8_t* q = console_ + parameters.offset + 8 * j;
                            if (p.kind != q[0] || std::memcmp(p.reserved, q + 1, 3) != 0 || p.value != be32(q + 4))
                                fail("the parameter at " + hex(parameters.offset + 8 * j) + " differs");
                        }
                    }
                }
                stream(target_at(c + 8), record.display_list, record.display_list_size, true,
                       "a draw record's display list");
            }
        }
    }

    // GX's stream of bytes a Ginja model points at, as the console holds it; a display list on 32 bytes.
    void stream(Target target, const void* host, size_t bytes, bool display_list, const char* what) {
        if (!link(target, host, bytes, what))
            return;
        if (console_size_ - target.offset < bytes) {
            fail(std::string(what) + " at " + hex(target.offset) + " passes the console's body");
            return;
        }
        if (display_list && reinterpret_cast<uintptr_t>(host) % 32 != 0)
            fail(std::string(what) + " for console " + hex(target.offset) + " is not on 32 bytes");
        if (std::memcmp(host, console_ + target.offset, bytes) != 0)
            fail(std::string(what) + " at " + hex(target.offset) + " differs from the console's bytes");
        ++totals.lists;
        totals.list_bytes += bytes;
    }

    void list(Target target, const void* host, sl_ninja_list kind, const char* what) {
        const uint32_t offset = target.offset;
        if (!target.points || offset >= console_size_) {
            link(target, host, 0, what);
            return;
        }
        size_t bytes = 0;
        if (sl_ninja_chunk_list_size(console_ + offset, console_size_ - offset, kind, &bytes) != SL_OK) {
            fail(std::string(what) + " at " + hex(offset) + " that the kit cannot read on the console");
            return;
        }
        if (!link(target, host, bytes, what))
            return;
        std::vector<uint8_t> want(console_ + offset, console_ + offset + bytes);
        size_t put = 0;
        if (sl_ninja_chunk_list_to_host(want.data(), want.size(), kind, &put) != SL_OK || put != bytes) {
            fail(std::string(what) + " at " + hex(offset) + " that the kit cannot put in the host's order");
            return;
        }
        if (std::memcmp(want.data(), host, bytes) != 0)
            fail(std::string(what) + " at " + hex(offset) +
                 ": the host's differs from the console's in the host's "
                 "order");
        ++totals.lists;
        totals.list_bytes += bytes;
    }

    // ---- NJTL ----

    void texture_list() {
        if (console_size_ < 8) {
            fail("an NJTL shorter than its NJS_TEXLIST");
            return;
        }
        texture_list_at(0, *reinterpret_cast<const NJS_TEXLIST*>(host_));
    }

  public:
    // The NJS_TEXLIST at the console's offset at and the host's.
    void texture_list_at(uint32_t at, const NJS_TEXLIST& host) {
        if (at > console_size_ || console_size_ - at < 8 || !in_host(&host, sizeof host)) {
            fail("a texture list past the console's or the host's body");
            return;
        }
        const Target list = target_at(at);
        const uint32_t textures = list.offset, count = be32(console_ + at + 4);
        if (host.nbTexture != count)
            fail("nbTexture " + std::to_string(host.nbTexture) + ", the console's " + std::to_string(count));
        if (!link(list, host.textures, sizeof(NJS_TEXNAME) * count, "the textures"))
            return;
        if (textures > console_size_ || (console_size_ - textures) / 12 < count) {
            fail("the textures pass the console's body");
            return;
        }
        for (uint32_t i = 0; i < count; ++i) {
            const uint8_t* name = console_ + textures + 12 * i;
            const NJS_TEXNAME& h = host.textures[i];
            ++totals.textures;
            if (h.attr != be32(name + 4) || h.global_index != be32(name + 8))
                fail("texture " + std::to_string(i) + ": its attr or texaddr differs");
            const Target name_at = target_at(textures + 12 * i);
            const uint32_t text = name_at.offset;
            const void* host_text = h.filename;
            const size_t length = text < console_size_
                                      ? strnlen(reinterpret_cast<const char*>(console_ + text), console_size_ - text)
                                      : 0;
            if (!link(name_at, host_text, length + 1, "a texture's name"))
                continue;
            if (length == console_size_ - text || std::memcmp(console_ + text, h.filename, length + 1) != 0)
                fail("texture " + std::to_string(i) + ": its name differs");
        }
    }

  private:
    // ---- NMDM ----

    void motion() {
        if (console_size_ < 0xC) {
            fail("an NMDM shorter than its NJS_MOTION");
            return;
        }
        ++totals.motions;
        const auto& host = *reinterpret_cast<const NJS_MOTION*>(host_);
        const Target rows_at = target_at(0);
        const uint32_t mdata = rows_at.offset;
        const uint16_t type = be16(console_ + 8), inp_fn = be16(console_ + 0xA);
        if (host.nbFrame != be32(console_ + 4) || host.type != type || host.inp_fn != inp_fn)
            fail("the motion's nbFrame, type or inp_fn differs");
        const uint32_t channels = inp_fn & ~0xC0u;
        if (channels != 2 && channels != 3) {
            fail("a motion of " + std::to_string(channels) + " channels");
            return;
        }
        // A key's bytes by channel, in the order of the type's bits, as bind_motion_channel_samplers takes them
        // (MotionContext.cpp:251-275): a position's, an angle's or else a quaternion's, and a scale's.
        uint32_t key_size[3] = {};
        uint32_t kinds = 0;
        if ((type & NJD_MTYPE_POS_0) != 0)
            key_size[kinds++] = sizeof(NJS_MKEY_F);
        if ((type & NJD_MTYPE_ANG_1) != 0)
            key_size[kinds++] = packed_ ? sizeof(NJS_MKEY_SA) : sizeof(NJS_MKEY_A);
        else if ((type & NJD_MTYPE_QUAT_1) != 0)
            key_size[kinds++] = sizeof(NJS_MKEY_QUAT);
        if ((type & NJD_MTYPE_SCL_2) != 0)
            key_size[kinds++] = sizeof(NJS_MKEY_F);
        if ((type & ~(NJD_MTYPE_POS_0 | NJD_MTYPE_ANG_1 | NJD_MTYPE_QUAT_1 | NJD_MTYPE_SCL_2)) != 0 ||
            kinds != channels) {
            fail("a motion of type " + hex(type) + " and " + std::to_string(channels) +
                 " channels, which the test does not read");
            return;
        }
        const uint32_t row_size = 8 * channels;
        if (!link(rows_at, host.mdata, 0, "the motion's rows"))
            return;
        // The rows run up to the first keys or the body's end, one a node (importer/preburst.schema, NjsMotion2).
        uint32_t limit = console_size_;
        uint32_t rows = 0;
        for (uint32_t at = mdata; at + row_size <= limit; at += row_size, ++rows) {
            const uint8_t* row = console_ + at;
            const void* const* pointers;
            const u32* counts;
            if (channels == 2) {
                const auto& r = static_cast<const NJS_MDATA2*>(host.mdata)[rows];
                if (!in_host(&r, sizeof r)) {
                    fail("row " + std::to_string(rows) + " passes the host's body");
                    return;
                }
                pointers = r.p;
                counts = r.nb;
            } else {
                const auto& r = static_cast<const NJS_MDATA3*>(host.mdata)[rows];
                if (!in_host(&r, sizeof r)) {
                    fail("row " + std::to_string(rows) + " passes the host's body");
                    return;
                }
                pointers = r.p;
                counts = r.nb;
            }
            for (uint32_t c = 0; c < channels; ++c) {
                const Target keys_at = target_at(at + 4 * c);
                const uint32_t keys = keys_at.offset, nb = be32(row + 4 * channels + 4 * c);
                if (counts[c] != nb)
                    fail("row " + std::to_string(rows) + " channel " + std::to_string(c) + ": nb differs");
                const size_t bytes = size_t{nb} * key_size[c];
                if (!link(keys_at, pointers[c], bytes, "a channel's keys"))
                    continue;
                if (keys > mdata && keys < limit)
                    limit = keys;
                if (keys > console_size_ || console_size_ - keys < bytes) {
                    fail("row " + std::to_string(rows) + " channel " + std::to_string(c) +
                         ": its keys pass the console's body");
                    continue;
                }
                if (key_size[c] == sizeof(NJS_MKEY_SA)) {
                    const auto* halves = static_cast<const uint16_t*>(pointers[c]);
                    for (size_t w = 0; w < bytes / 2; ++w) {
                        if (halves[w] != be16(console_ + keys + 2 * w)) {
                            fail("row " + std::to_string(rows) + " channel " + std::to_string(c) + ": key half " +
                                 std::to_string(w) + " differs");
                            break;
                        }
                    }
                    totals.keys += nb;
                    continue;
                }
                const auto* words = static_cast<const uint32_t*>(pointers[c]);
                for (size_t w = 0; w < bytes / 4; ++w) {
                    if (words[w] != be32(console_ + keys + 4 * w)) {
                        fail("row " + std::to_string(rows) + " channel " + std::to_string(c) + ": key word " +
                             std::to_string(w) + " differs");
                        break;
                    }
                }
                totals.keys += nb;
            }
        }
        totals.rows += rows;
        if (rows == 0)
            fail("a motion with no rows");
    }

    // ---- NSSM ----

    // A shape motion (importer/preburst.schema, NjsShapeMotion): its rows, which the game reads as NJS_MDATA2
    // (sample_shape_vertices, ShapeMotionDraw.cpp:72-106), each channel's NJS_MKEY_P, and each key's floats, which run
    // up to the next object of the body as the importer lays them out.
    void shape_motion() {
        if (console_size_ < 0xC) {
            fail("an NSSM shorter than its NJS_MOTION");
            return;
        }
        ++totals.shape_motions;
        const auto& host = *reinterpret_cast<const NJS_MOTION*>(host_);
        const Target rows_at = target_at(0);
        const uint32_t mdata = rows_at.offset;
        const uint16_t type = be16(console_ + 8), inp_fn = be16(console_ + 0xA);
        if (host.nbFrame != be32(console_ + 4) || host.type != type || host.inp_fn != inp_fn)
            fail("the shape motion's nbFrame, type or inp_fn differs");
        constexpr uint32_t channels = 2, row_size = 8 * channels, key_size = 8;
        if (type != (NJD_MTYPE_VERT_4 | NJD_MTYPE_NORM_5) || (inp_fn & ~0xC0u) != channels) {
            fail("a shape motion of type " + hex(type) + " and " + std::to_string(inp_fn & ~0xC0u) +
                 " channels, which the test does not read");
            return;
        }
        if (!link(rows_at, host.mdata, 0, "the shape motion's rows"))
            return;
        // The rows run up to the first keys or the body's end, one a node. The body's objects, where a key's floats
        // end: the rows, each channel's keys, each key's floats and the body's end.
        std::set<uint32_t> marks = {mdata, console_size_};
        uint32_t limit = console_size_;
        uint32_t rows = 0;
        for (uint32_t at = mdata; at + row_size <= limit; at += row_size, ++rows) {
            for (uint32_t c = 0; c < channels; ++c) {
                const uint32_t keys = be32(console_ + at + 4 * c), nb = be32(console_ + at + 4 * channels + 4 * c);
                if (keys == 0)
                    continue;
                marks.insert(keys);
                if (keys > mdata && keys < limit)
                    limit = keys;
                if (keys > console_size_ || console_size_ - keys < size_t{nb} * key_size)
                    continue;
                for (uint32_t k = 0; k < nb; ++k) {
                    const uint32_t floats = be32(console_ + keys + key_size * k + 4);
                    if (floats != 0)
                        marks.insert(floats);
                }
            }
        }
        const auto* host_rows = static_cast<const NJS_MDATA2*>(host.mdata);
        if (!in_host(host_rows, size_t{rows} * sizeof(NJS_MDATA2))) {
            fail("the shape motion's " + std::to_string(rows) + " rows pass the host's body");
            return;
        }
        for (uint32_t r = 0; r < rows; ++r) {
            const uint32_t at = mdata + row_size * r;
            for (uint32_t c = 0; c < channels; ++c) {
                const std::string which = "row " + std::to_string(r) + " channel " + std::to_string(c);
                const Target keys_at = target_at(at + 4 * c);
                const uint32_t keys = keys_at.offset, nb = be32(console_ + at + 4 * channels + 4 * c);
                if (host_rows[r].nb[c] != nb)
                    fail(which + ": nb differs");
                const auto* host_keys = static_cast<const NJS_MKEY_P*>(host_rows[r].p[c]);
                if (!link(keys_at, host_keys, size_t{nb} * sizeof(NJS_MKEY_P), "a channel's shape keys"))
                    continue;
                if (console_size_ - keys < size_t{nb} * key_size) {
                    fail(which + ": its keys pass the console's body");
                    continue;
                }
                for (uint32_t k = 0; k < nb; ++k) {
                    const uint32_t key = keys + key_size * k;
                    if (host_keys[k].keyframe != be32(console_ + key))
                        fail(which + " key " + std::to_string(k) + ": keyframe differs");
                    const Target floats_at = target_at(key + 4);
                    const uint32_t floats = floats_at.offset;
                    const auto next = marks.upper_bound(floats);
                    const size_t count = floats_at.points && next != marks.end() ? (*next - floats) / 4 : 0;
                    if (!link(floats_at, host_keys[k].key, count * sizeof(f32), "a shape key's floats"))
                        continue;
                    for (size_t w = 0; w < count; ++w) {
                        if (!same_bits(host_keys[k].key[w], be32(console_ + floats + 4 * w))) {
                            fail(which + " key " + std::to_string(k) + ": float " + std::to_string(w) + " differs");
                            break;
                        }
                    }
                    totals.shape_floats += count;
                }
                totals.shape_keys += nb;
            }
        }
        totals.shape_rows += rows;
        if (rows == 0)
            fail("a shape motion with no rows");
    }

    const uint8_t* console_;
    uint32_t console_size_;
    const uint8_t* host_;
    uint32_t host_size_;
    sl_ninja_buffer buffer_{};
    sl_ninja_source source_{};
    std::set<uint32_t> zeros_;
    bool packed_ = false;
    bool ginja_ = false;
    std::map<uint32_t, const void*> targets_;
    std::set<uint32_t> objects_;
};

// The 4 bytes of a chunk's tag as a word, as the relocators compare them.
uint32_t tag_word(const char tag[4]) {
    return uint32_t{static_cast<uint8_t>(tag[0])} << 24 | uint32_t{static_cast<uint8_t>(tag[1])} << 16 |
           uint32_t{static_cast<uint8_t>(tag[2])} << 8 | static_cast<uint8_t>(tag[3]);
}

// The type read_ninja_chunk gives a chunk of the console's tag: a Ginja chunk, GJCM, GJTL or GMDM, by its Ninja name
// (ScreenSpriteDraw.cpp:347-383).
uint32_t read_type(uint32_t console_tag) {
    return (console_tag >> 24) == 'G' ? (console_tag & 0x00FFFFFFu) | (uint32_t{'N'} << 24) : console_tag;
}

// The type Compare reads a chunk's body as: a Ginja model's own, else the read type.
uint32_t body_type(uint32_t console_tag) { return console_tag == 0x474A434D ? console_tag : read_type(console_tag); }

// The bound the game's loop reads a model's chunks up to: a compressed archive's stored size for the constructor
// (BmlResource.cpp:658), else the member's bytes (:667; LoadBmlExec's, :427).
size_t model_bound(const Bml& bml, size_t member) {
    const bool compressed = bml.head[8] == preburst_import::bml_compressed_prs;
    return bml.reader == BmlReader::constructor && compressed ? bml.members[member].size
                                                              : bml.members[member].data.size();
}

// The chunks of one member: the console's stepped through by the kit, the host's by both of the game's relocators,
// up to the bound each archive gives, and compared one by one. A motion's angle keys are read packed when packed says
// its reader samples it so.
void compare_member(const Bml& console, const Bml& host, size_t index, bool packed) {
    const std::vector<uint8_t>& c = console.members[index].data;
    std::vector<uint8_t> h = host.members[index].data;
    sl_ninja_chunk first{};
    const bool motion = sl_ninja_chunk_at(c.data(), c.size(), 0, &first) &&
                        (std::memcmp(first.tag, "NMDM", 4) == 0 || std::memcmp(first.tag, "NSSM", 4) == 0);
    const size_t console_bound = motion ? 1 : model_bound(console, index);
    const size_t host_bound = motion ? 1 : model_bound(host, index);
    size_t at = 0;
    u32 offset = 0, offset_b = 0;
    size_t chunks = 0;
    while (motion ? chunks < 1 : at < console_bound) {
        where = where.substr(0, where.find(" chunk ")) + " chunk " + std::to_string(chunks);
        sl_ninja_chunk chunk{}, pof0{};
        if (!sl_ninja_chunk_at(c.data(), c.size(), at, &chunk) ||
            !sl_ninja_chunk_at(c.data(), c.size(), chunk.next, &pof0)) {
            fail("the console's chunk at " + hex(at) + " cannot be read");
            return;
        }
        if (!motion && offset >= host_bound) {
            fail("the host's member ends at " + hex(offset) + " before the console's chunk at " + hex(at));
            return;
        }
        if (h.size() - offset < 8) {
            fail("the host's chunk at " + hex(offset) + " passes the member");
            return;
        }
        // A chunk's size is little-endian, as Ninja's tools write it on every platform.
        const uint8_t* at_size = h.data() + offset + 4;
        const uint32_t size =
            uint32_t{at_size[0]} | uint32_t{at_size[1]} << 8 | uint32_t{at_size[2]} << 16 | uint32_t{at_size[3]} << 24;
        // The arena's block, as allocate_bml_chunk's arena gives one: on 32 bytes, as GX reads a Ginja model's
        // display lists, and its blocks step 32 (BmlResource.cpp:119).
        struct alignas(32) Block {
            uint8_t bytes[32];
        };
        std::vector<Block> arena(size / 32 + 1);
        u32 type = 0, type_b = 0, read = 0;
        void* a = read_ninja_chunk(h.data(), &offset, &type, arena.data(), &read);
        void* b = load_nj_chunk_model_resource(h.data(), &offset_b, &type_b);
        if (a == nullptr || b == nullptr || type != type_b || offset != offset_b || read != size) {
            fail("the relocators read the host's chunk otherwise: types " + hex(type) + " and " + hex(type_b) +
                 ", offsets " + hex(offset) + " and " + hex(offset_b));
            std::free(b);
            return;
        }
        if (type != read_type(tag_word(chunk.tag)))
            fail("the host's chunk is of type " + hex(type) + ", the console's " + hex(tag_word(chunk.tag)));
        else {
            const uint8_t* body = static_cast<const uint8_t*>(chunk.body);
            for (const void* relocated : {a, b}) {
                Compare compare(body, chunk.size, c.data() + c.size(), relocated, read);
                if (packed)
                    compare.packed_angles();
                compare.chunk(body_type(tag_word(chunk.tag)));
            }
        }
        std::free(b);
        ++totals.chunks;
        ++chunks;
        at = pof0.next;
    }
    if (!motion && offset < host_bound)
        fail("the host's member holds chunks past the console's, from " + hex(offset));
}

} // namespace

int preburst_check_ninja_bml_disc(const char* dir) {
    test = "preburst_ninja_bml_disc";
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_ninja_bml_disc: %s: skipped\n", why.c_str());
        return 77;
    }
    const AllocatorCallbacks* game_heap = global_allocator;
    global_allocator = &host_heap;
    for (const std::string& path : disc.files()) {
        const preburst_import::Rule* rule = preburst_import::match(path.c_str());
        if (rule == nullptr || rule->recipe == nullptr)
            continue;
        // The dolphin's archive, whose body's motion its draw samples with packed rotation (TObjPathObj.cpp:197 and
        // 246-248).
        const bool dolphin = std::strcmp(rule->recipe, "bml-dolphin.ninja") == 0;
        BmlReader reader;
        if (std::strcmp(rule->recipe, "bml.ninja") == 0 || dolphin)
            reader = BmlReader::constructor;
        else if (std::strcmp(rule->recipe, "bml-sector.ninja") == 0)
            reader = BmlReader::sectors;
        else
            continue;
        where = path;
        std::vector<uint8_t> file;
        if (!disc.read(path.c_str(), file) || file.size() < 8) {
            fail("the disc's file cannot be read");
            continue;
        }
        preburst_import::Bytes host_file;
        if (!preburst_import::find_converter(rule->recipe)->host(file.data(), file.size(), host_file, why)) {
            fail("the importer refuses it: " + why);
            continue;
        }
        const uint32_t count = preburst_import::bml_count(file.data());
        Bml console, host;
        if (!preburst_import::read_bml(file.data(), file.size(), count, 0, reader, Order::console, console, why) ||
            !preburst_import::read_bml(host_file.data(), host_file.size(), count, 0, reader, Order::host, host, why)) {
            fail("an archive read_bml cannot read back: " + why);
            continue;
        }
        if (std::memcmp(console.head, host.head, sizeof console.head) != 0)
            fail("the host's header differs from the console's");
        ++totals.archives;
        for (size_t i = 0; i < count; ++i) {
            const auto* name = reinterpret_cast<const char*>(console.members[i].name);
            where = path + " member " + std::to_string(i) + " " +
                    std::string(name, strnlen(name, sizeof console.members[i].name));
            if (std::memcmp(console.members[i].name, host.members[i].name, sizeof console.members[i].name) != 0)
                fail("the host's record names another member");
            // A plain archive keeps the console's rawSize: bm_technic.bml's are 0, and the constructor reads only
            // the record's size (BmlResource.cpp:667).
            const bool raw_is_size = console.members[i].raw_size == console.members[i].data.size();
            if (raw_is_size ? host.members[i].raw_size != host.members[i].data.size()
                            : host.members[i].raw_size != console.members[i].raw_size)
                fail("the host's rawSize is neither its member's size nor the console's rawSize");
            const std::string member(name, strnlen(name, sizeof console.members[i].name));
            compare_member(console, host, i, dolphin && member == "d_dolf.njm");
            ++totals.members;
        }
    }
    global_allocator = game_heap;
    std::printf(
        "preburst_ninja_bml_disc: %zu archives, %zu members, %zu chunks read by both relocators: %zu objects, %zu "
        "chunk models, %zu lists of %zu bytes, %zu textures, %zu motions of %zu rows and %zu keys, %zu shape "
        "motions of %zu rows, %zu keys and %zu floats, alike on the console and the host\n",
        totals.archives, totals.members, totals.chunks, totals.nodes, totals.models, totals.lists, totals.list_bytes,
        totals.textures, totals.motions, totals.rows, totals.keys, totals.shape_motions, totals.shape_rows,
        totals.shape_keys, totals.shape_floats);
    if (totals.archives == 0)
        fail("no archive of the disc is converted by a Ninja BML row");
    if (failures != 0)
        std::printf("preburst_ninja_bml_disc: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

// The shape samples of each class the maker builds (preburst_ninja_shapes_disc): each pl?smp.rel a row converts by
// rel.shape_samples, laid out for the host by the importer (host_shape_samples) and relocated by the port's
// relocate_data_block_pointers, as apply_character_appearance relocates it (TCMCharacter.cpp:531). Its root's sets,
// read as bind_body_shape_nodes and bind_head_shape_nodes read them, and each sample's object tree are compared with
// the console's bytes as the BMLs' chunks are. Skipped (77) without the disc.
int preburst_check_ninja_shapes_disc(const char* dir) {
    test = "preburst_ninja_shapes_disc";
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_ninja_shapes_disc: %s: skipped\n", why.c_str());
        return 77;
    }
    for (const std::string& path : disc.files()) {
        const preburst_import::Rule* rule = preburst_import::match(path.c_str());
        if (rule == nullptr || rule->recipe == nullptr || std::strcmp(rule->recipe, "rel.shape_samples") != 0)
            continue;
        where = path;
        std::vector<uint8_t> file;
        preburst_import::Relocatable console;
        if (!disc.read(path.c_str(), file) ||
            !preburst_import::read_inline(file.data(), file.size(), Order::console, console, why)) {
            fail("the disc's file cannot be read as relocatable data");
            continue;
        }
        preburst_import::Bytes host_file;
        if (!preburst_import::host_shape_samples(file.data(), file.size(), host_file, why)) {
            fail("the importer refuses it: " + why);
            continue;
        }
        preburst_import::Relocatable host;
        if (!preburst_import::read_inline(host_file.data(), host_file.size(), Order::host, host, why)) {
            fail("the host's file cannot be read back: " + why);
            continue;
        }
        // The console's sets: the root's words that its table lists, one after the other.
        const uint32_t root = console.trailer.root_offset;
        std::set<uint32_t> slots(console.slots.begin(), console.slots.end());
        uint32_t sets = 0;
        while (slots.count(root + 4 * sets) != 0)
            ++sets;
        std::set<uint32_t> zeros;
        for (const uint32_t slot : slots) {
            if (be32(file.data() + slot) == 0)
                zeros.insert(slot);
        }
        // The maker's buffer, aligned for the host's types as alloc's blocks are, relocated in place.
        std::vector<uint64_t> buffer(host_file.size() / 8 + 1);
        std::memcpy(buffer.data(), host_file.data(), host_file.size());
        const uaddr base = reinterpret_cast<uaddr>(buffer.data());
        const uaddr host_root =
            reinterpret_cast<uaddr>(relocate_data_block_pointers(buffer.data(), static_cast<u32>(host_file.size())));
        if (host_root != base + host.trailer.root_offset) {
            fail("the relocator's root is not the host trailer's");
            continue;
        }
        const auto* host_sets = reinterpret_cast<const void* const* const*>(host_root);
        Compare(file.data(), console.trailer.reloc_offset, file.data() + console.trailer.reloc_offset, buffer.data(),
                host.trailer.reloc_offset, std::move(zeros))
            .sample_sets(root, host_sets, sets);
        ++totals.shape_files;
    }
    std::printf("preburst_ninja_shapes_disc: %zu shape files read by relocate_data_block_pointers: %zu samples of %zu "
                "objects, %zu chunk models, %zu lists of %zu bytes, alike on the console and the host\n",
                totals.shape_files, totals.samples, totals.nodes, totals.models, totals.lists, totals.list_bytes);
    if (totals.shape_files == 0)
        fail("no file of the disc is converted by rel.shape_samples");
    if (failures != 0)
        std::printf("preburst_ninja_shapes_disc: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

namespace {

// Whether formats/afs writes the archive again to its own bytes, from its members and names, its first member's
// offset and where its name table's offset and size are.
bool written_again(const std::vector<uint8_t>& file, const sl_afs_archive& archive) {
    std::vector<sl_afs_name> names(archive.names != SL_AFS_NAMES_NONE ? archive.count : 0);
    std::vector<sl_afs_entry> entries(archive.count);
    for (uint32_t i = 0; i < archive.count; ++i) {
        sl_afs_member member{};
        sl_afs_get_member(file.data(), &archive, i, &member);
        entries[i].data = file.data() + member.offset;
        entries[i].size = member.size;
        if (!names.empty()) {
            sl_afs_get_name(file.data(), &archive, i, &names[i]);
            entries[i].name = &names[i];
        }
    }
    sl_afs_layout layout{};
    layout.data_start = archive.data_start;
    layout.names = archive.names;
    std::vector<uint8_t> again(file.size());
    size_t written = 0;
    return sl_afs_write(&layout, entries.data(), archive.count, again.data(), again.size(), &written) == SL_AFS_OK &&
           written == file.size() && again == file;
}

// A member's chunks as load_preview_models reads them (TChCrLoadReq.cpp:300-311): the console's stepped through by
// the kit; the host's by read_ninja_chunk from the member's start into a block of xmalloc's, here the host's heap, the
// next from where the last ended; each until the member ends, and compared one by one.
void compare_afs_member(const uint8_t* c, size_t c_size, const uint8_t* h, size_t h_size) {
    // The member as TChCrLoadAfs reads it into alloc's block (TChCrLoadAfs.cpp:71-78): aligned for the host's types.
    std::vector<uint64_t> buffer(h_size / 8 + 1);
    std::memcpy(buffer.data(), h, h_size);
    const auto* member = reinterpret_cast<const u8*>(buffer.data());
    size_t at = 0, chunks = 0;
    u32 offset = 0;
    while (at < c_size) {
        where = where.substr(0, where.find(" chunk ")) + " chunk " + std::to_string(chunks);
        sl_ninja_chunk chunk{}, pof0{};
        if (!sl_ninja_chunk_at(c, c_size, at, &chunk) || !sl_ninja_chunk_at(c, c_size, chunk.next, &pof0)) {
            fail("the console's chunk at " + hex(at) + " cannot be read");
            return;
        }
        if (offset > h_size || h_size - offset < 8) {
            fail("the host's member ends at " + hex(offset) + " before the console's chunk at " + hex(at));
            return;
        }
        u32 type = 0, read = 0;
        void* body = read_ninja_chunk(member, &offset, &type, nullptr, &read);
        if (body == nullptr) {
            fail("read_ninja_chunk refuses the host's chunk");
            return;
        }
        if (type != read_type(tag_word(chunk.tag))) {
            fail("the host's chunk is of type " + hex(type) + ", the console's " + hex(tag_word(chunk.tag)));
        } else {
            Compare(static_cast<const uint8_t*>(chunk.body), chunk.size, c + c_size, body, read)
                .chunk(body_type(tag_word(chunk.tag)));
            if (type == 0x4E4A434D && is_node_tree_valid(static_cast<NJS_OBJECT*>(body)) == 0)
                fail("the maker's is_node_tree_valid refuses the host's tree");
        }
        std::free(body);
        ++totals.chunks;
        ++chunks;
        at = pof0.next;
    }
    if (offset != h_size)
        fail("the host's member holds bytes past the console's chunks, from " + hex(offset));
}

// What the item models take: the most of a model slot and of the compressed work buffer a member takes.
struct ItemModelBytes {
    uint32_t console_slot = 0, host_slot = 0, console_sectors = 0, host_sectors = 0;
};
ItemModelBytes item_model_bytes;

// An item model as ItemModelChunkLoader reads it (TItemLoad.cpp:338-349, :456-499): the member read in whole sectors
// into the compressed work buffer, new u8[0x6000] (:311); decompressed by prs_decompress_buffer into tmp_buf's block
// (lobby_download_buffer, alloc(0x40000), BmlResource.cpp:98-104, :373); and each chunk read by read_ninja_chunk into
// the model's slot of item_load_model_buffer, the console's 0x2C00 bytes a slot (:513-517, :562) and the host's
// ITEM_MODEL_SLOT_SIZE (the shadowed pso/item/TItemLoad.h), dst stepped by
// (size + 0x20) & ~0x1F, while a chunk starts before the decompressed size. The console's member is decoded by the
// importer's PRS and its chunks stepped through by the kit; each pair is compared as the BMLs' chunks are, a motion's
// angle keys as the packed keys the mags read.
void compare_item_model(const uint8_t* c_member, size_t c_size, const uint8_t* h_member, size_t h_size) {
    const uint32_t c_sectors = static_cast<uint32_t>((c_size + 0x7FF) / 0x800 * 0x800);
    const uint32_t h_sectors = static_cast<uint32_t>((h_size + 0x7FF) / 0x800 * 0x800);
    item_model_bytes.console_sectors = std::max(item_model_bytes.console_sectors, c_sectors);
    item_model_bytes.host_sectors = std::max(item_model_bytes.host_sectors, h_sectors);
    if (h_sectors > 0x6000)
        fail("the host's member takes " + hex(h_sectors) + " bytes of sectors, past the work buffer's 0x6000");
    preburst_import::Bytes c;
    std::string why;
    if (!preburst_import::prs_decode(c_member, c_size, c, why)) {
        fail("the console's member cannot be decoded: " + why);
        return;
    }
    std::vector<uint64_t> work(0x6000 / 8);
    std::memcpy(work.data(), h_member, std::min<size_t>(h_size, 0x6000));
    std::vector<uint64_t> tmp(0x40000 / 8);
    const u32 total = prs_decompress_buffer(work.data(), tmp.data());
    if (total > 0x40000) {
        fail("the host's member decompresses to " + hex(total) + " bytes, past tmp_buf's 0x40000");
        return;
    }
    // The slot, aligned on 32 bytes as new's blocks are; twice the console's, so an overrun is measured, not made.
    struct alignas(32) Block {
        uint8_t bytes[32];
    };
    std::vector<Block> slot(2 * ITEM_MODEL_SLOT_SIZE / sizeof(Block));
    const auto* data = reinterpret_cast<const u8*>(tmp.data());
    size_t at = 0;
    u32 pos = 0, dst = 0, console_dst = 0;
    while (pos < total) {
        sl_ninja_chunk chunk{}, pof0{};
        if (at >= c.size() || !sl_ninja_chunk_at(c.data(), c.size(), at, &chunk) ||
            !sl_ninja_chunk_at(c.data(), c.size(), chunk.next, &pof0)) {
            fail("the host's member holds a chunk at " + hex(pos) + " past the console's chunks");
            return;
        }
        if (dst >= ITEM_MODEL_SLOT_SIZE) {
            fail("the chunks pass the host's slot");
            return;
        }
        u32 tag = 0, size = 0;
        void* body = read_ninja_chunk(data, &pos, &tag, reinterpret_cast<u8*>(slot.data()) + dst, &size);
        if (body == nullptr) {
            fail("read_ninja_chunk refuses the host's chunk");
            return;
        }
        const uint32_t console_tag = tag_word(chunk.tag);
        if (tag != read_type(console_tag)) {
            fail("the host's chunk is of type " + hex(tag) + ", the console's " + hex(console_tag));
        } else {
            Compare(static_cast<const uint8_t*>(chunk.body), chunk.size, c.data() + c.size(), body, size)
                .packed_angles()
                .chunk(body_type(console_tag));
            if (console_tag == 0x4E4A434D && is_node_tree_valid(static_cast<NJS_OBJECT*>(body)) == 0)
                fail("the maker's is_node_tree_valid refuses the host's tree");
        }
        dst += (size + 0x20) & ~0x1Fu;
        console_dst += (chunk.size + 0x20) & ~0x1Fu;
        ++totals.chunks;
        at = pof0.next;
    }
    if (at != c.size())
        fail("the console's member holds chunks past the host's, from " + hex(at));
    item_model_bytes.console_slot = std::max(item_model_bytes.console_slot, console_dst);
    item_model_bytes.host_slot = std::max(item_model_bytes.host_slot, dst);
    if (console_dst > 0x2C00)
        fail("the console's chunks take " + hex(console_dst) + " bytes of the slot's 0x2C00");
    if (dst > ITEM_MODEL_SLOT_SIZE)
        fail("the host's chunks take " + hex(dst) + " bytes of the host's slot of " + hex(ITEM_MODEL_SLOT_SIZE));
}

} // namespace

// The character maker's preview samples (preburst_ninja_afs_disc). First, each AFS archive of the disc, read by
// formats/afs and written again with its first member's offset and its name table, is its own bytes, as the disc's
// tools packed each as ADXF reads it. Then each archive a row converts by afs.ninja, plZsmpnj.afs, laid out for the
// host by the importer (host_afs_ninja): its table the console's members, first member and names, packed, each name
// record's size its host member's, and each member's chunks read as the maker reads them, compared with the console's
// bytes as the BMLs' chunks are, each NJCM passed by the maker's is_node_tree_valid. Each archive a row converts by
// afs-prs.ninja, ItemModel.afs, is laid out by host_afs_prs_ninja and checked the same way, each member read as the
// item loader reads it (compare_item_model), each GJCM's Ginja models as preburst_scene_files reads the scene's: its
// sectors must fit the compressed work buffer of 0x6000 bytes, its chunks the host's model slot,
// ITEM_MODEL_SLOT_SIZE, and the console's the console's 0x2C00. Skipped (77) without the disc.
int preburst_check_ninja_afs_disc(const char* dir) {
    test = "preburst_ninja_afs_disc";
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_ninja_afs_disc: %s: skipped\n", why.c_str());
        return 77;
    }
    const AllocatorCallbacks* game_heap = global_allocator;
    global_allocator = &host_heap;
    for (const std::string& path : disc.files()) {
        where = path;
        std::vector<uint8_t> file;
        if (!disc.read(path.c_str(), file)) {
            fail("the disc's file cannot be read");
            continue;
        }
        sl_afs_archive console{};
        if (file.size() < 4 || std::memcmp(file.data(), "AFS", 4) != 0)
            continue;
        if (sl_afs_read(file.data(), file.size(), &console) != SL_AFS_OK) {
            fail("the disc's AFS archive cannot be read");
            continue;
        }
        ++totals.afs_files;
        if (!console.packed)
            fail("its members are not packed as ADXF reads them");
        if (!written_again(file, console))
            fail("formats/afs does not write it again to its bytes");
        const preburst_import::Rule* rule = preburst_import::match(path.c_str());
        if (rule == nullptr || rule->recipe == nullptr)
            continue;
        const bool prs = std::strcmp(rule->recipe, "afs-prs.ninja") == 0;
        if (!prs && std::strcmp(rule->recipe, "afs.ninja") != 0)
            continue;
        preburst_import::Bytes host_file;
        if (!(prs ? preburst_import::host_afs_prs_ninja : preburst_import::host_afs_ninja)(file.data(), file.size(),
                                                                                           host_file, why)) {
            fail("the importer refuses it: " + why);
            continue;
        }
        sl_afs_archive host{};
        if (sl_afs_read(host_file.data(), host_file.size(), &host) != SL_AFS_OK) {
            fail("the host's archive cannot be read back");
            continue;
        }
        if (host.count != console.count || host.data_start != console.data_start || !host.packed ||
            host.names != console.names) {
            fail("the host's table is not of the console's members, first member and names, packed");
            continue;
        }
        ++totals.afs_archives;
        for (uint32_t i = 0; i < console.count; ++i) {
            sl_afs_member c{}, h{};
            sl_afs_get_member(file.data(), &console, i, &c);
            sl_afs_get_member(host_file.data(), &host, i, &h);
            where = path + " member " + std::to_string(i);
            if (console.names != SL_AFS_NAMES_NONE) {
                sl_afs_name c_name{}, h_name{};
                sl_afs_get_name(file.data(), &console, i, &c_name);
                sl_afs_get_name(host_file.data(), &host, i, &h_name);
                where += std::string(" ") + c_name.name;
                if (std::strcmp(c_name.name, h_name.name) != 0 ||
                    std::memcmp(c_name.time, h_name.time, sizeof c_name.time) != 0 || h_name.size != h.size)
                    fail("the host's name record is not the console's name and time with its member's size");
            }
            if (prs) {
                compare_item_model(file.data() + c.offset, c.size, host_file.data() + h.offset, h.size);
                ++totals.prs_members;
            } else {
                compare_afs_member(file.data() + c.offset, c.size, host_file.data() + h.offset, h.size);
            }
            ++totals.members;
        }
    }
    global_allocator = game_heap;
    std::printf(
        "preburst_ninja_afs_disc: %zu AFS archives written again to their bytes; %zu converted, %zu members of %zu "
        "chunks read by read_ninja_chunk: %zu objects, %zu chunk models, %zu lists of %zu bytes, %zu textures, "
        "alike on the console and the host\n",
        totals.afs_files, totals.afs_archives, totals.members, totals.chunks, totals.nodes, totals.models, totals.lists,
        totals.list_bytes, totals.textures);
    std::printf("preburst_ninja_afs_disc: %zu of the members are item models compressed by PRS: the largest takes "
                "%u bytes of sectors of the work buffer's 24576 on the console, %u on the host, and %u bytes of the "
                "console's model slot of 11264, %u of the host's of %u\n",
                totals.prs_members, item_model_bytes.console_sectors, item_model_bytes.host_sectors,
                item_model_bytes.console_slot, item_model_bytes.host_slot, unsigned{ITEM_MODEL_SLOT_SIZE});
    if (totals.afs_archives == 0)
        fail("no archive of the disc is converted by afs.ninja");
    if (totals.prs_members == 0)
        fail("no archive of the disc is converted by afs-prs.ninja");
    if (failures != 0)
        std::printf("preburst_ninja_afs_disc: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

namespace {

// The bytes a part takes of a character's load slot: each chunk's size rounded as allocate_bml_chunk advances the
// arena, ((size >> 5) + 1) << 5 (BmlResource.cpp:119), which advance_character_load_buffer adds to the slot
// (TChCrLoadGmNjReq.cpp:44, CharacterLoadBuffer.cpp:31-58).
struct PartBytes {
    uint32_t console = 0, host = 0;
};

std::string folded(const char* name) {
    std::string out(name);
    for (char& c : out)
        c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    return out;
}

// A loose Ninja file as LoadBinModelCallBack reads it (BmlResource.cpp:414-450) into a character's load slot: the
// console's chunks stepped through by the kit; the host's by read_ninja_chunk from the file's start into the arena,
// as allocate_bml_chunk reads each (BmlResource.cpp:114-121), while a chunk starts before the file's size; compared
// one by one, each NJCM passed by the maker's is_node_tree_valid. The slot bytes of each are summed into bytes.
void compare_part(const uint8_t* c, size_t c_size, const uint8_t* h, size_t h_size, PartBytes& bytes) {
    // The file as create_named_entry reads it into lobby_download_buffer, alloc(0x40000) (BmlResource.cpp:373, :824).
    if (h_size > 0x40000)
        fail("the host's file is " + std::to_string(h_size) + " bytes, past lobby_download_buffer's 0x40000");
    std::vector<uint64_t> file(h_size / 8 + 1);
    std::memcpy(file.data(), h, h_size);
    // The slot, aligned on 32 bytes as alloc's blocks are; twice the console's slot, so an overrun is measured, not
    // made.
    struct alignas(32) Block {
        uint8_t bytes[32];
    };
    std::vector<Block> arena(2 * 0xA000 / 32);
    const auto* member = reinterpret_cast<const u8*>(file.data());
    size_t at = 0;
    u32 offset = 0, arena_offset = 0;
    while (offset < h_size) {
        sl_ninja_chunk chunk{}, pof0{};
        if (at >= c_size || !sl_ninja_chunk_at(c, c_size, at, &chunk) ||
            !sl_ninja_chunk_at(c, c_size, chunk.next, &pof0)) {
            fail("the host's file holds a chunk at " + hex(offset) + " past the console's chunks");
            return;
        }
        u32 type = 0, read = 0;
        if (arena_offset >= 0xA000) {
            fail("the chunks pass the host's slot");
            return;
        }
        void* body =
            read_ninja_chunk(member, &offset, &type, reinterpret_cast<u8*>(arena.data()) + arena_offset, &read);
        if (body == nullptr) {
            fail("read_ninja_chunk refuses the host's chunk");
            return;
        }
        if (type != read_type(tag_word(chunk.tag))) {
            fail("the host's chunk is of type " + hex(type) + ", the console's " + hex(tag_word(chunk.tag)));
        } else {
            Compare(static_cast<const uint8_t*>(chunk.body), chunk.size, c + c_size, body, read)
                .chunk(body_type(tag_word(chunk.tag)));
            if (type == 0x4E4A434D && is_node_tree_valid(static_cast<NJS_OBJECT*>(body)) == 0)
                fail("the maker's is_node_tree_valid refuses the host's tree");
        }
        arena_offset += ((read >> 5) + 1) << 5;
        bytes.console += ((chunk.size >> 5) + 1) << 5;
        ++totals.chunks;
        at = pof0.next;
    }
    bytes.host = arena_offset;
    if (at != c_size)
        fail("the console's file holds chunks past the host's, from " + hex(at));
}

} // namespace

// The players' parts (preburst_ninja_parts_disc): each pl*.nj a row converts by ninja.chunks, laid out for the host by
// the importer (host_ninja_file) and read as TChCrLoadReq::request_model_loads reads it (TChCrLoadReq.cpp:192-240),
// compared with the console's bytes as the BMLs' chunks are. Then E6: for each class of class_appearance_table, the
// most of its slot the parts take, its body, the cap and hair of one index (appearance->hair, both), and its largest
// head, the indices as bind_model_parts bounds them, counts[4] and counts[3] with 0 taken as 1
// (TCMCharacter.cpp:320-336). Every advance_character_load_buffer must stay inside the console's slot of 0xA000 on the
// console and the host's, CHARACTER_LOAD_SLOT_SIZE, on the host (CharacterLoadBuffer.cpp:31-58): an advance whose end
// reaches the slot's end is refused, and the next part read over the last. Skipped (77) without the disc.
int preburst_check_ninja_parts_disc(const char* dir) {
    test = "preburst_ninja_parts_disc";
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_ninja_parts_disc: %s: skipped\n", why.c_str());
        return 77;
    }
    const AllocatorCallbacks* game_heap = global_allocator;
    global_allocator = &host_heap;
    std::map<std::string, PartBytes> parts;
    for (const std::string& path : disc.files()) {
        const preburst_import::Rule* rule = preburst_import::match(path.c_str());
        if (rule == nullptr || rule->recipe == nullptr || std::strcmp(rule->recipe, "ninja.chunks") != 0)
            continue;
        where = path;
        std::vector<uint8_t> file;
        if (!disc.read(path.c_str(), file)) {
            fail("the disc's file cannot be read");
            continue;
        }
        preburst_import::Bytes host_file;
        if (!preburst_import::host_ninja_file(file.data(), file.size(), host_file, why)) {
            fail("the importer refuses it: " + why);
            continue;
        }
        PartBytes bytes;
        compare_part(file.data(), file.size(), host_file.data(), host_file.size(), bytes);
        parts[folded(path.c_str())] = bytes;
        ++totals.part_files;
    }
    global_allocator = game_heap;
    // E6, by class.
    std::set<std::string> reached;
    const auto part = [&](const char* name, PartBytes& into) {
        if (name == nullptr)
            return true;
        const auto at = parts.find(folded(name));
        if (at == parts.end()) {
            fail(std::string("the class names ") + name + ", which no ninja.chunks row converts");
            return false;
        }
        reached.insert(at->first);
        into.console += at->second.console;
        into.host += at->second.host;
        return true;
    };
    uint32_t most_console = 0, most_host = 0;
    for (size_t row = 0; row < sizeof class_appearance_table / sizeof class_appearance_table[0]; ++row) {
        const CharacterClassAppearance& c = class_appearance_table[row];
        where = std::string("class ") + std::to_string(row) + " (" + (c.bodyModel != nullptr ? c.bodyModel : "?") + ")";
        PartBytes body;
        if (!part(c.bodyModel, body))
            continue;
        const s32 hairs = c.counts[4] != 0 ? c.counts[4] : 1;
        const s32 heads = c.counts[3] != 0 ? c.counts[3] : 1;
        PartBytes most_pair, most_head;
        for (s32 i = 0; i < hairs; ++i) {
            PartBytes pair;
            part(c.capModels != nullptr ? c.capModels[i] : nullptr, pair);
            part(c.hairModels != nullptr ? c.hairModels[i] : nullptr, pair);
            most_pair.console = std::max(most_pair.console, pair.console);
            most_pair.host = std::max(most_pair.host, pair.host);
        }
        for (s32 i = 0; i < heads; ++i) {
            PartBytes head;
            part(c.headModels[i], head);
            most_head.console = std::max(most_head.console, head.console);
            most_head.host = std::max(most_head.host, head.host);
        }
        const uint32_t console = body.console + most_pair.console + most_head.console;
        const uint32_t host = body.host + most_pair.host + most_head.host;
        std::printf("preburst_ninja_parts_disc: %s: at most %u bytes of the console's slot of 40960, %u of the "
                    "host's of %d\n",
                    where.c_str(), console, host, int{CHARACTER_LOAD_SLOT_SIZE});
        most_console = std::max(most_console, console);
        most_host = std::max(most_host, host);
        if (console >= 0xA000)
            fail("the parts take " + std::to_string(console) + " bytes of the console's slot of 0xA000");
        if (host >= CHARACTER_LOAD_SLOT_SIZE)
            fail("the parts take " + std::to_string(host) + " bytes of the host's slot, CHARACTER_LOAD_SLOT_SIZE");
    }
    where = "the disc";
    for (const auto& [name, bytes] : parts) {
        if (reached.count(name) == 0)
            std::printf("preburst_ninja_parts_disc: %s: no class of class_appearance_table names it\n", name.c_str());
    }
    std::printf(
        "preburst_ninja_parts_disc: %zu parts read by read_ninja_chunk: %zu objects, %zu chunk models, %zu lists "
        "of %zu bytes, alike on the console and the host; a class's parts take at most %u bytes of a slot on "
        "the console, of 40960, and %u on the host, of %d\n",
        totals.part_files, totals.nodes, totals.models, totals.lists, totals.list_bytes, most_console, most_host,
        int{CHARACTER_LOAD_SLOT_SIZE});
    if (totals.part_files == 0)
        fail("no file of the disc is converted by ninja.chunks");
    if (failures != 0)
        std::printf("preburst_ninja_parts_disc: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

namespace {

// One relocatable NJS_OBJECT file, the console's and the importer's for it: the host's relocated by the game's
// apply_rel_relocations, as create_named_object relocates it (MallocLoadFilePrc.cpp:1286-1299), into a block of its
// size aligned as alloc's are, and the root's tree compared with the console's bytes as the BMLs' chunks are.
void compare_object_file(const std::vector<uint8_t>& file) {
    preburst_import::Relocatable console;
    std::string why;
    if (!preburst_import::read_inline(file.data(), file.size(), Order::console, console, why)) {
        fail("the console's file cannot be read as relocatable data: " + why);
        return;
    }
    preburst_import::Bytes host_file;
    if (!preburst_import::host_njs_object(file.data(), file.size(), host_file, why)) {
        fail("the importer refuses it: " + why);
        return;
    }
    preburst_import::Relocatable host;
    if (!preburst_import::read_inline(host_file.data(), host_file.size(), Order::host, host, why)) {
        fail("the host's file cannot be read back: " + why);
        return;
    }
    std::set<uint32_t> zeros;
    for (const uint64_t slot : console.slots) {
        if (be32(file.data() + slot) == 0)
            zeros.insert(static_cast<uint32_t>(slot));
    }
    std::vector<uint64_t> buffer(host_file.size() / 8 + 1);
    std::memcpy(buffer.data(), host_file.data(), host_file.size());
    TLoadInfo loaded;
    loaded.data = reinterpret_cast<u8*>(buffer.data());
    loaded.size = static_cast<s32>(host_file.size());
    void* root = apply_rel_relocations(&loaded);
    if (root != loaded.data + host.trailer.root_offset) {
        fail("apply_rel_relocations's root is not the host trailer's");
        return;
    }
    const auto* object = *static_cast<NJS_OBJECT* const*>(root);
    Compare compare(file.data(), console.trailer.reloc_offset, file.data() + console.trailer.reloc_offset,
                    buffer.data(), host.trailer.reloc_offset, std::move(zeros));
    compare.root_object(console.trailer.root_offset, object);
    // The texture list no pointer reaches: the console's where the importer finds it, and the host's the first slot
    // that points below it at whole NJS_TEXNAMEs ending at it, as many as its nbTexture counts.
    const uint32_t list =
        preburst_import::leading_texture_list(file.data(), console.trailer.reloc_offset, console.slots);
    if (list == 0) {
        fail("no texture list before the tree");
    } else {
        const auto* base = reinterpret_cast<const uint8_t*>(buffer.data());
        const NJS_TEXLIST* found = nullptr;
        for (const uint64_t slot : host.slots) {
            if (slot + sizeof(NJS_TEXLIST) > host.trailer.reloc_offset)
                break;
            const auto& candidate = *reinterpret_cast<const NJS_TEXLIST*>(base + slot);
            const auto* names = reinterpret_cast<const uint8_t*>(candidate.textures);
            if (names >= base && names < base + slot &&
                static_cast<size_t>(base + slot - names) == sizeof(NJS_TEXNAME) * candidate.nbTexture) {
                found = &candidate;
                break;
            }
        }
        if (found == nullptr)
            fail("no texture list in the host's file");
        else
            compare.texture_list_at(list, *found);
    }
    ++totals.object_files;
}

} // namespace

// The relocatable NJS_OBJECT files (preburst_ninja_objects_disc): each file and each GSL member a row converts by
// rel.njs_object, Effect_nt.rel and the town NPCs' npc_*_data.rel in gsl_city.gsl, laid out for the host by the
// importer (host_njs_object), relocated as create_named_object relocates it, and its root's tree, which
// draw_chunk_object draws (TEffClitical.cpp:53, TObjNpcBase.cpp:419), compared with the console's bytes. Skipped (77)
// without the disc.
int preburst_check_ninja_objects_disc(const char* dir) {
    test = "preburst_ninja_objects_disc";
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_ninja_objects_disc: %s: skipped\n", why.c_str());
        return 77;
    }
    const auto converts = [](const std::string& path) {
        const preburst_import::Rule* rule = preburst_import::match(path.c_str());
        return rule != nullptr && rule->kind == preburst_import::Kind::convert && rule->recipe != nullptr &&
               std::strcmp(rule->recipe, "rel.njs_object") == 0;
    };
    size_t members = 0;
    for (const std::string& path : disc.files()) {
        const bool archive = path.size() > 4 && folded(path.c_str()).compare(path.size() - 4, 4, ".gsl") == 0;
        if (!archive && !converts(path))
            continue;
        where = path;
        std::vector<uint8_t> file;
        if (!disc.read(path.c_str(), file)) {
            fail("the disc's file cannot be read");
            continue;
        }
        if (!archive) {
            compare_object_file(file);
            continue;
        }
        preburst_import::Gsl gsl;
        if (!preburst_import::read_gsl(file.data(), file.size(), Order::console, gsl, why)) {
            fail("the disc's archive cannot be read: " + why);
            continue;
        }
        for (const preburst_import::GslMember& member : gsl.members) {
            const std::string member_path = preburst_import::gsl_member_path(path.c_str(), member);
            if (!converts(member_path))
                continue;
            where = member_path;
            compare_object_file(member.data);
            ++members;
        }
    }
    where = "the disc";
    std::printf("preburst_ninja_objects_disc: %zu files, %zu of them GSL members, read by apply_rel_relocations: %zu "
                "objects, %zu chunk models, %zu lists of %zu bytes and %zu textures, alike on the console and the "
                "host\n",
                totals.object_files, members, totals.nodes, totals.models, totals.lists, totals.list_bytes,
                totals.textures);
    if (totals.object_files == 0 || members == 0)
        fail("no file or GSL member of the disc is converted by rel.njs_object");
    if (failures != 0)
        std::printf("preburst_ninja_objects_disc: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
