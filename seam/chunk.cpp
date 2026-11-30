// SPDX-License-Identifier: GPL-3.0-or-later
// The game's chunk-model draws on the Ninja kit (step 17d; preburst_seam.h, The chunk draws; docs/architecture.md, The
// chunk draws). Each entry point opens a draw of its root's binding (seam/models.cpp) under the walk it runs, the
// game's walk runs, and its leaf hands each node's model and matrix here: the node is found by its model's address
// among the binding's nodes, the first not drawn yet from the last drawn on, and the game's matrix is copied as its.
// Nothing of the model is read. end_chunk_draw closes the draw: the nodes the walk did not draw take their parent's
// matrix, and the tree is drawn by one sl_ninja_draw_chunk, or one a run of leaves in the same state where a node's
// callback changed the game's draw state, with the nodes drawn as its mask, the list's textures through seam/texture.c,
// and the game's flags. A node's callback that draws another tree opens a draw over the open one: the open draws are a
// stack, and the inner draw is recorded first, when it closes.
//
// The draws' ids are the binding's owner (preburst_models_owner) with a count of its draws in the frame, so the same
// scene draws with the same ids from frame to frame, and a second draw of a tree in a frame has one of its own.
//
// What the kit does not draw yet takes the game's own path: a shape motion's draw (step 17g) and a tree with a model
// the game writes (preburst_models_written, step 17g), the whole tree, as one model's cached polygon lists are drawn by
// another's, both on GX's stubs, counted. A tree nothing bound draws nothing, and each
// of its leaves counts as unbound. The game's lights and fog are step 17f's: the draws are lit by a white ambient
// alone, without fog. The game's thread, one draw at a time.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/alloc.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/log.h>
#include <sonar/render.h>
#include <sonar/render/frame.h>
#include <sonar/sonar.h>

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

struct HostScope {
    HostScope() { sl_mem_host_scope_begin(); }
    ~HostScope() { sl_mem_host_scope_end(); }
    HostScope(const HostScope&) = delete;
    HostScope& operator=(const HostScope&) = delete;
};

// The render flags the kit's chunk draw reads (SL_NINJA_DRAW_*), the bits of model_render_flags it reads them from.
constexpr uint32_t chunk_flags = SL_NINJA_DRAW_ALPHA | SL_NINJA_DRAW_MATERIAL_COLOR | SL_NINJA_DRAW_MATERIAL_ADD |
                                 SL_NINJA_DRAW_NO_DEPTH_WRITE | SL_NINJA_DRAW_MASK | SL_NINJA_DRAW_EXTRA_STAGES |
                                 SL_NINJA_DRAW_ENVIRONMENT | SL_NINJA_DRAW_ALPHA_REFERENCE_ZERO |
                                 SL_NINJA_DRAW_CMPR_ALPHA_FLAG | SL_NINJA_DRAW_BLEND_DEPTH;

// The kinds of an open draw beside its walk: a tree nothing bound, and a bound tree with a model the game writes.
enum : int32_t { kind_unbound = -1, kind_written = -2 };

// A run of a draw's leaves in one state: one kit call.
struct Segment {
    preburst_chunk_state state{};
    uint8_t cull = 0;
    std::vector<uint32_t> drawn;
};

// A draw an entry point opened and end_chunk_draw has not closed.
struct Open {
    int32_t kind = 0; // PREBURST_CHUNK_*, or kind_unbound
    const sl_ninja_binding* binding = nullptr;
    const sl_ninja_model_node* nodes = nullptr;
    uint32_t node_count = 0;
    std::vector<sl_mat34> matrices;
    std::vector<uint32_t> drawn; // the nodes drawn in any segment
    std::vector<Segment> segments;
    uint32_t segment_count = 0;
    uint32_t cursor = 0; // the node after the last drawn
    sl_mat34 start{};
    uint64_t gx_at_open = 0;
};

std::vector<Open> stack;
uint32_t depth;
sl_ninja_draw* draw;
std::unordered_map<uint64_t, uint32_t> ordinals; // each owner's draws in the frame
std::map<std::pair<uintptr_t, int32_t>, sl_mat34> poses;
std::vector<sl_ninja_draw_texture> textures;
std::vector<uint64_t> frame_ids, last_ids; // the kit calls' ids in this frame and the last, in their order
preburst_chunk_counts counts;

// GX's state where the frame's first chunk draw begins; each draw then begins where the last ended, as on GX.
constexpr sl_ninja_draw_state first_state = {{255, 255, 255, 255}, 0, 0, 0, -1, SL_GX_REPEAT, SL_GX_REPEAT, {0, 0}};
sl_ninja_draw_state carried = first_state;

bool bit(const std::vector<uint32_t>& bits, uint32_t i) { return (bits[i / 32] >> (i % 32) & 1u) != 0; }
void set_bit(std::vector<uint32_t>& bits, uint32_t i) { bits[i / 32] |= 1u << (i % 32); }

bool same_state(const preburst_chunk_state& a, const preburst_chunk_state& b) {
    return a.render_flags == b.render_flags && a.chunk_flags == b.chunk_flags && a.ginja_flags == b.ginja_flags &&
           std::memcmp(a.material_color, b.material_color, sizeof a.material_color) == 0 &&
           a.alpha_reference == b.alpha_reference && a.and_mask == b.and_mask && a.or_mask == b.or_mask &&
           a.textures == b.textures;
}

sl_mat34 to_mat(const float m[3][4]) {
    sl_mat34 out;
    std::memcpy(out.m, m, sizeof out.m);
    return out;
}

// The textures of the game's list, as core's, into `textures`.
void fill_textures(const void* list) {
    textures.clear();
    const uint32_t count = list != nullptr ? preburst_chunk_list_count(list) : 0;
    textures.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        preburst_chunk_texture t{};
        sl_ninja_draw_texture& out = textures[i];
        out = sl_ninja_draw_texture{};
        if (!preburst_chunk_list_texture(list, i, &t))
            continue;
        const int mipmap = (t.flags & 0x80000000u) != 0;
        out.texture = preburst_texture_of(t.texels, t.width, t.height, t.format, mipmap, t.tlut);
        out.info.format = t.format & 0xFFu;
        out.info.width = t.width;
        out.info.height = t.height;
        out.info.flags = (mipmap ? SL_NINJA_TEXTURE_MIPMAPS : 0u) |
                         ((t.flags & 0x8000u) ? SL_NINJA_TEXTURE_PALETTE : 0u) |
                         ((t.flags & 0x40000000u) ? SL_NINJA_TEXTURE_ALPHA : 0u);
    }
}

void add(const sl_ninja_chunk_result& r) {
    counts.sections += r.sections;
    counts.hidden_sections += r.hidden_sections;
    counts.passed_over += r.passed_over;
    counts.missing_textures += r.missing_textures;
    counts.path_changes += r.path_changes;
    counts.extra_stages += r.extra_stages;
    counts.cpu_vertices += r.cpu_vertices;
}

// Draws the bound tree o on the kit, a call a segment.
void record(Open& o) {
    // A node the walk did not draw, hidden or without a model, takes its parent's matrix: the nodes come in the walk's
    // order, each after its parent.
    for (uint32_t i = 0; i < o.node_count; ++i) {
        if (bit(o.drawn, i))
            continue;
        const int32_t parent = o.nodes[i].parent;
        o.matrices[i] = parent >= 0 && static_cast<uint32_t>(parent) < i ? o.matrices[parent] : o.start;
        counts.hidden_nodes++;
    }
    const sl_mat34* view = nullptr;
    const sl_view shown = preburst_view_draw(&view);
    sl_frame* frame = preburst_frame_open();
    if (shown.id == 0 || frame == nullptr) {
        counts.no_view++;
        return;
    }
    if (draw == nullptr && (draw = sl_ninja_draw_create()) == nullptr) {
        counts.failures++;
        return;
    }
    const uint64_t owner = preburst_models_owner(o.binding);
    for (uint32_t s = 0; s < o.segment_count; ++s) {
        const Segment& seg = o.segments[s];
        fill_textures(seg.state.textures);
        sl_ninja_chunk_desc desc{};
        desc.matrices = o.matrices.data();
        desc.matrix_count = o.node_count;
        desc.view = view;
        desc.environment = nullptr;
        desc.textures = textures.empty() ? nullptr : textures.data();
        desc.texture_count = static_cast<uint32_t>(textures.size());
        desc.ambient[0] = desc.ambient[1] = desc.ambient[2] = desc.ambient[3] = 255;
        std::memcpy(desc.material_color, seg.state.material_color, sizeof desc.material_color);
        const int32_t ref = seg.state.alpha_reference;
        desc.alpha_reference = static_cast<uint8_t>(ref < 0 ? 0 : ref > 255 ? 255 : ref);
        desc.cull = seg.cull;
        desc.fog = SL_FOG_NONE;
        desc.pass = seg.state.chunk_flags & (SL_NINJA_PASS_OPAQUE | SL_NINJA_PASS_BLENDED);
        desc.flags = seg.state.render_flags & chunk_flags;
        desc.ginja_flags = seg.state.ginja_flags & SL_NINJA_GINJA_SHADOW;
        desc.and_mask = seg.state.and_mask;
        desc.or_mask = seg.state.or_mask;
        desc.start = carried;
        desc.id = sl_id_make(owner, ordinals[owner]++);
        desc.drawn_nodes = seg.drawn.data();
        desc.cls = SL_DRAW_CLASS_UNKNOWN;
        desc.draw_flags = 0;
        sl_ninja_chunk_result result{};
        const sl_result r = sl_ninja_draw_chunk(draw, frame, shown, o.binding->model, &desc, &result);
        counts.calls++;
        if (r != SL_OK) {
            counts.failures++;
            SL_ERROR("preburst.chunk", "a chunk draw of the root at %p failed: %s",
                     reinterpret_cast<const void*>(static_cast<uintptr_t>(o.binding->root)), sl_result_string(r));
            continue;
        }
        add(result);
        carried = result.end;
        frame_ids.push_back(desc.id);
    }
}

} // namespace

extern "C" void preburst_chunk_open(const void* root, int32_t walk, const float matrix[3][4]) {
    const HostScope scope;
    counts.trees++;
    if (depth > 0)
        counts.nested++;
    if (depth == stack.size())
        stack.emplace_back();
    Open& o = stack[depth++];
    o.kind = walk;
    o.binding = nullptr;
    o.nodes = nullptr;
    o.node_count = 0;
    o.segment_count = 0;
    o.cursor = 0;
    o.start = to_mat(matrix);
    o.gx_at_open = preburst_gx_calls();
    if (walk == PREBURST_CHUNK_SHAPE) {
        counts.shape_trees++;
        return;
    }
    const uint32_t kit_walk = walk == PREBURST_CHUNK_MOTION  ? SL_NINJA_COMPILE_MOTION
                              : walk == PREBURST_CHUNK_MODEL ? SL_NINJA_COMPILE_MODEL
                                                             : 0u;
    o.binding = preburst_models_find(root, kit_walk);
    if (o.binding == nullptr) {
        o.kind = kind_unbound;
        counts.unbound_trees++;
        return;
    }
    counts.bound_trees++;
    // A tree with a model the game writes takes the game's path whole: one model's polygon lists cached by
    // NJD_CB_CP are drawn by another's NJD_CB_DP (dispatch_chunk_polygon_list), which a leaf on the kit never caches.
    if (preburst_models_tree_written(o.binding)) {
        o.kind = kind_written;
        o.binding = nullptr;
        counts.written_trees++;
        return;
    }
    o.node_count = sl_ninja_model_nodes(o.binding->model, &o.nodes);
    o.matrices.resize(o.node_count);
    o.drawn.assign((o.node_count + 31) / 32, 0u);
}

extern "C" int preburst_chunk_leaf(const void* model, const float matrix[3][4], const preburst_chunk_state* state,
                                   uint32_t cache_flags, int32_t* cache_index) {
    // The static walk draws a node's model without checking it (ChunkModelDraw.cpp, transform_chunk_object_tree),
    // where the game's leaf would read address 0: no node has it, and nothing is drawn.
    if (model == nullptr)
        return 1;
    if (depth == 0) {
        // No entry point opened a draw: the game's leaf runs outside its walks, which no caller does.
        preburst_models_unbound(model, 0);
        counts.unbound_draws++;
        return 1;
    }
    Open& o = stack[depth - 1];
    counts.leaves++;
    if (o.kind == PREBURST_CHUNK_SHAPE) {
        counts.shape_draws++;
        return 0;
    }
    if (o.kind == kind_unbound) {
        preburst_models_unbound(model, 0);
        counts.unbound_draws++;
        return 1;
    }
    if (o.kind == kind_written) {
        counts.written_draws++;
        return 0;
    }
    // chunk_vertex_cache_flags, as poses, the matrix a node's saved vertices were transformed by: 1 sizes the saves
    // and draws nothing, 4 draws the pose saved at the index, 2 saves this one; each steps the index, as the game's
    // leaf does.
    sl_mat34 m = to_mat(matrix);
    if (cache_flags != 0 && cache_index != nullptr) {
        const auto key = [&](int32_t i) { return std::make_pair(reinterpret_cast<uintptr_t>(cache_index), i); };
        if (cache_flags & 4) {
            const auto saved = poses.find(key(*cache_index));
            if (saved != poses.end())
                m = saved->second;
            counts.pose_draws++;
            ++*cache_index;
        }
        if (cache_flags & 1) {
            ++*cache_index;
            counts.sizing++;
            return 1;
        }
        if (cache_flags & 2) {
            const HostScope scope;
            poses[key(*cache_index)] = m;
            counts.pose_saves++;
            ++*cache_index;
        }
    }
    uint32_t first = 0;
    const uint32_t found = sl_ninja_binding_find_node(o.binding, reinterpret_cast<uintptr_t>(model), &first);
    if (found == 0) {
        preburst_models_unbound(model, 0);
        counts.unbound_draws++;
        return 1;
    }
    // The first of the model's nodes not drawn yet at or after the last drawn, else the first not drawn.
    uint32_t index = UINT32_MAX, earlier = UINT32_MAX;
    for (uint32_t n = first; n < first + found; ++n) {
        const uint32_t i = o.binding->nodes[n].index;
        if (i >= o.node_count || bit(o.drawn, i))
            continue;
        if (i >= o.cursor) {
            index = i;
            break;
        }
        if (earlier == UINT32_MAX)
            earlier = i;
    }
    if (index == UINT32_MAX)
        index = earlier;
    if (index == UINT32_MAX) {
        counts.repeats++;
        return 1;
    }
    const uint8_t cull = preburst_screen_state()->cull;
    if (o.segment_count == 0 || !same_state(o.segments[o.segment_count - 1].state, *state) ||
        o.segments[o.segment_count - 1].cull != cull) {
        const HostScope scope;
        if (o.segment_count == o.segments.size())
            o.segments.emplace_back();
        Segment& seg = o.segments[o.segment_count++];
        seg.state = *state;
        seg.cull = cull;
        seg.drawn.assign(o.drawn.size(), 0u);
    }
    set_bit(o.segments[o.segment_count - 1].drawn, index);
    set_bit(o.drawn, index);
    o.matrices[index] = m;
    o.cursor = index + 1;
    counts.nodes++;
    return 1;
}

extern "C" void preburst_chunk_close(void) {
    if (depth == 0)
        return;
    const HostScope scope;
    Open& o = stack[depth - 1];
    if (o.binding != nullptr && o.segment_count > 0)
        record(o);
    if (o.binding != nullptr)
        counts.gx_calls += preburst_gx_calls() - o.gx_at_open;
    --depth;
}

extern "C" void preburst_chunk_frame_end(void) {
    const HostScope scope;
    sl_ninja_draw_advance(draw);
    ordinals.clear();
    carried = first_state;
    last_ids.swap(frame_ids);
    frame_ids.clear();
}

extern "C" void preburst_chunk_release(void) {
    const HostScope scope;
    sl_ninja_draw_destroy(draw);
    draw = nullptr;
    poses.clear();
}

extern "C" uint32_t preburst_chunk_frame_ids(const uint64_t** out) {
    if (out != nullptr)
        *out = last_ids.data();
    return static_cast<uint32_t>(last_ids.size());
}

extern "C" void preburst_chunk_get_counts(preburst_chunk_counts* out) {
    if (out != nullptr)
        *out = counts;
}

extern "C" void preburst_chunk_print(void) {
    const preburst_chunk_counts& c = counts;
    std::printf("preburst_chunk: trees %" PRIu64 " bound %" PRIu64 " unbound %" PRIu64 " shape %" PRIu64
                " written %" PRIu64 " nested %" PRIu64 " leaves %" PRIu64 " nodes %" PRIu64 " unbound_draws %" PRIu64
                " repeats %" PRIu64 " written_draws %" PRIu64 " shape_draws %" PRIu64 "\n",
                c.trees, c.bound_trees, c.unbound_trees, c.shape_trees, c.written_trees, c.nested, c.leaves, c.nodes,
                c.unbound_draws, c.repeats, c.written_draws, c.shape_draws);
    std::printf("preburst_chunk: calls %" PRIu64 " failures %" PRIu64 " sections %" PRIu64 " hidden_sections %" PRIu64
                " passed_over %" PRIu64 " missing_textures %" PRIu64 " path_changes %" PRIu64 " extra_stages %" PRIu64
                " cpu_vertices %" PRIu64 " hidden_nodes %" PRIu64 " gx_calls %" PRIu64 " no_view %" PRIu64
                " sizing %" PRIu64 " pose_saves %" PRIu64 " pose_draws %" PRIu64 "\n",
                c.calls, c.failures, c.sections, c.hidden_sections, c.passed_over, c.missing_textures, c.path_changes,
                c.extra_stages, c.cpu_vertices, c.hidden_nodes, c.gx_calls, c.no_view, c.sizing, c.pose_saves,
                c.pose_draws);
    std::fflush(stdout);
}
