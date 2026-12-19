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
// The draws' ids are the game's object that draws them with the binding's owner (preburst_models_owner) and a count of
// the pair's draws in the frame (seam/objects.cpp, preburst_object_draw_id), so each object draws its trees with the
// same ids from frame to frame whatever the frame drew before it, and a second draw of a tree has one of its own.
//
// A tree the game blends draws its morph at the blend's weights (preburst_models_shape, step 17g), and a tree with a
// model the game writes draws with the values written (preburst_models_tree_values): the scrolls' sums as the kit's
// sl_ninja_uv_offset, a Ginja record's texture and wraps as its sl_ninja_texture_write, taken when the draw closes,
// as the console's draw reads the bytes then. What the kit does not draw yet takes the game's own path: a shape
// motion's draw (step 17g), and a blended tree with no morph, the whole tree, as one model's cached polygon lists are
// drawn by another's. A tree nothing bound draws nothing, and each of its leaves counts as
// unbound. Each chunk draw takes the game's lights, channel colors and fog as GX holds them when it closes, and its
// binding's class (seam/lights.c, seam/models.cpp; step 17f). The game's thread, one draw at a time.
//
// A leaf whose model the open draw's tree does not hold, or a leaf of a tree nothing bound, draws its model alone by
// the model's own binding (SL_NINJA_COMPILE_MODEL, which the import makes for every model body), as a draw opened and
// closed over the open one: the game's walk reaches models its tree's bytes do not, where it changed the tree as it
// runs (clear_chain_flags hangs one tree under another's leaves, NodeChainFlags.cpp) or a walk begins at a tree it did
// not load whole. Only a model no load bound, in the host's memory or a unit the import missed, counts as unbound.
//
// The Ginja draws (step 17e; preburst_seam.h, The Ginja draws) are the block at the end, on the same stack, ids, kit
// draw and counts: their leaves are Ginja's queue and draw_ginja_model_lists, their close is their entry point's, and
// a queued node is drawn in the state of the queue's draw, at its tenth or its flush, as on the console. Each takes
// the lights, both channels' colors and the fog GX holds at its close, after the queue's flush, and its binding's
// class, as the chunk draws do.
//
// A tree a looping motion poses gives the kit its frame and length (preburst_draw_motion), so core never blends its
// wrap back across the loop.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/alloc.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/log.h>
#include <sonar/render.h>
#include <sonar/render/frame.h>
#include <sonar/sonar.h>

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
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

// The kinds of an open draw beside its walk: a tree nothing bound, and a bound tree on the game's own path, which is a
// blended tree with no morph (preburst_models_shape).
enum : int32_t { kind_unbound = -1, kind_written = -2 };

// GX's swap for stage 0 as the draws' seam holds it (seam/screen.c): what set_tev_swap_channels and the game's other
// swap calls left, as a model's leaves are drawn under it (the Gol Dragon's flash reads alpha in every channel).
struct StageSwap {
    uint8_t swapped = 0;
    uint8_t ras[4] = {};
    uint8_t texture[4] = {};
    bool operator==(const StageSwap&) const = default;
};

StageSwap stage_swap() {
    const sl_ninja_screen_state* gx = preburst_screen_state();
    StageSwap s;
    if (gx->swapped != 0) {
        s.swapped = 1;
        std::memcpy(s.ras, gx->ras_swap, sizeof s.ras);
        std::memcpy(s.texture, gx->texture_swap, sizeof s.texture);
    }
    return s;
}

// A run of a draw's leaves in one state: one kit call.
struct Segment {
    preburst_chunk_state state{};
    uint8_t cull = 0;
    StageSwap swap;
    std::vector<uint32_t> drawn;
};

constexpr uint32_t no_tev = UINT32_MAX;

// A run of a Ginja draw's leaves in one state: one kit call. last is the node drawn last in it.
struct GinjaSegment {
    preburst_ginja_state state{};
    uint8_t cull = 0;
    StageSwap swap;
    uint32_t tev = no_tev; // the TEV the run was drawn under past its records' own (ginja_tevs), or no_tev
    uint32_t last = 0;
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
    // The morph the tree draws by, a blended tree's (preburst_models_shape) or a shape motion's
    // (preburst_models_shape_motion), and its weights; NULL for none.
    const sl_ninja_morph* morph = nullptr;
    float weights[SL_MESH_MAX_MORPH_TARGETS] = {};
    uint32_t weight_count = 0;
    bool shape_on_kit = false; // a shape motion's draw by its morph
    // The looping motion that poses the nodes (preburst_draw_motion): its frame and length, 0 for none.
    float motion_frame = 0.0f;
    float motion_frames = 0.0f;
    // A state-only prefix node's model prepended via .sibling to binding's root (e.g. alt_model_object).
    const void* prefix_model = nullptr;
    // A Ginja draw's (preburst_ginja_open): ginja set, its runs, and the nodes queued since the queue's last draw.
    bool ginja = false;
    bool queued = false;
    std::vector<GinjaSegment> ginja_segments;
    std::vector<uint32_t> pending;
};

std::vector<Open> stack;
uint32_t depth;
sl_ninja_draw* draw;
std::map<std::pair<uintptr_t, int32_t>, sl_mat34> poses;
std::vector<sl_ninja_draw_texture> textures;
std::vector<uint64_t> frame_ids, last_ids; // the kit calls' ids in this frame and the last, in their order
preburst_chunk_counts counts;

void ginja_frame_end(); // the Ginja block's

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

// Entry i of the game's list, as core's, into out; empty where the list has none.
void fill_texture(const void* list, uint32_t i, sl_ninja_draw_texture& out) {
    preburst_chunk_texture t{};
    out = sl_ninja_draw_texture{};
    if (!preburst_chunk_list_texture(list, i, &t))
        return;
    const int mipmap = (t.flags & 0x80000000u) != 0;
    out.texture = preburst_texture_of(t.texels, t.width, t.height, t.format, mipmap, t.tlut);
    out.info.format = t.format & 0xFFu;
    out.info.width = t.width;
    out.info.height = t.height;
    out.info.flags = (mipmap ? SL_NINJA_TEXTURE_MIPMAPS : 0u) | ((t.flags & 0x8000u) ? SL_NINJA_TEXTURE_PALETTE : 0u) |
                     ((t.flags & 0x40000000u) ? SL_NINJA_TEXTURE_ALPHA : 0u);
}

// The textures of the game's list, as core's, into `textures`.
void fill_textures(const void* list) {
    textures.clear();
    const uint32_t count = list != nullptr ? preburst_chunk_list_count(list) : 0;
    textures.resize(count);
    for (uint32_t i = 0; i < count; ++i)
        fill_texture(list, i, textures[i]);
}

// Sparse resolution for chunk models: resolves only textures actually referenced by `model` (plus `carried_tex` when
// >= 0), matching fill_ginja_textures() and avoiding resolving 100-256 unused area textures per object draw.
std::vector<uint32_t> chunk_tex_filled;

uint32_t fill_chunk_textures_sparse(const void* list, const sl_ninja_model* model, int32_t carried_tex,
                                    std::vector<uint32_t>& filled) {
    const uint32_t count = list != nullptr ? preburst_chunk_list_count(list) : 0;
    if (textures.size() < count)
        textures.resize(count);
    const uint32_t* used = nullptr;
    const uint32_t used_count = sl_ninja_model_textures(model, &used);
    for (uint32_t k = 0; k < used_count; ++k) {
        if (used[k] < count) {
            fill_texture(list, used[k], textures[used[k]]);
            filled.push_back(used[k]);
        }
    }
    if (carried_tex >= 0 && static_cast<uint32_t>(carried_tex) < count &&
        !std::binary_search(used, used + used_count, static_cast<uint32_t>(carried_tex))) {
        fill_texture(list, static_cast<uint32_t>(carried_tex), textures[carried_tex]);
        filled.push_back(static_cast<uint32_t>(carried_tex));
    }
    return count;
}

void add(const sl_ninja_chunk_result& r) {
    counts.sections += r.sections;
    counts.hidden_sections += r.hidden_sections;
    counts.passed_over += r.passed_over;
    counts.missing_textures += r.missing_textures;
    counts.path_changes += r.path_changes;
    counts.extra_stages += r.extra_stages;
    counts.cpu_vertices += r.cpu_vertices;
    counts.unfollowed_writes += r.unfollowed_writes;
}

// Draws the bound tree o on the kit, a call a segment.
void record(Open& o) {
    if (preburst_model_check_active)
        preburst_model_check_draw(o.binding, 0);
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
    preburst_draw_lighting lit;
    preburst_lighting_for_draw(view, &lit);
    // What the game wrote to the tree's models, as it stands now: the console's draw reads the bytes here.
    preburst_models_values written{};
    const bool valued = preburst_models_tree_values(o.binding, &written) != 0;
    const void* last_list = nullptr;
    uint32_t cur_tex_count = 0;
    const bool sparse_tex = written.list_write_count == 0;
    for (uint32_t s = 0; s < o.segment_count; ++s) {
        const Segment& seg = o.segments[s];
        if (s == 0 || seg.state.textures != last_list) {
            if (sparse_tex) {
                for (const uint32_t idx : chunk_tex_filled)
                    textures[idx] = sl_ninja_draw_texture{};
                chunk_tex_filled.clear();
                cur_tex_count =
                    fill_chunk_textures_sparse(seg.state.textures, o.binding->model, carried.texture, chunk_tex_filled);
            } else {
                fill_textures(seg.state.textures);
                cur_tex_count = static_cast<uint32_t>(textures.size());
            }
            last_list = seg.state.textures;
        } else if (sparse_tex && carried.texture >= 0 && static_cast<uint32_t>(carried.texture) < cur_tex_count &&
                   textures[carried.texture].texture.id == 0) {
            fill_texture(seg.state.textures, static_cast<uint32_t>(carried.texture), textures[carried.texture]);
            chunk_tex_filled.push_back(static_cast<uint32_t>(carried.texture));
        }
        sl_ninja_chunk_desc desc{};
        desc.matrices = o.matrices.data();
        desc.matrix_count = o.node_count;
        desc.view = view;
        desc.environment = nullptr;
        desc.textures = cur_tex_count != 0 ? textures.data() : nullptr;
        desc.texture_count = cur_tex_count;
        desc.lights = lit.light_count != 0 ? lit.lights : nullptr;
        desc.light_count = lit.light_count;
        desc.light_mask = lit.light_mask;
        std::memcpy(desc.ambient, lit.ambient[0], sizeof desc.ambient);
        std::memcpy(desc.material_color, seg.state.material_color, sizeof desc.material_color);
        const int32_t ref = seg.state.alpha_reference;
        desc.alpha_reference = static_cast<uint8_t>(ref < 0 ? 0 : ref > 255 ? 255 : ref);
        desc.cull = seg.cull;
        desc.swapped = seg.swap.swapped;
        std::memcpy(desc.ras_swap, seg.swap.ras, sizeof desc.ras_swap);
        std::memcpy(desc.texture_swap, seg.swap.texture, sizeof desc.texture_swap);
        desc.fog = lit.fog;
        desc.fog_range = lit.fog_range;
        desc.params = &lit.params;
        desc.pass = seg.state.chunk_flags & (SL_NINJA_PASS_OPAQUE | SL_NINJA_PASS_BLENDED);
        desc.flags = seg.state.render_flags & chunk_flags;
        desc.ginja_flags = seg.state.ginja_flags & SL_NINJA_GINJA_SHADOW;
        desc.and_mask = seg.state.and_mask;
        desc.or_mask = seg.state.or_mask;
        desc.start = carried;
        desc.id = preburst_object_draw_id(owner);
        desc.drawn_nodes = seg.drawn.data();
        desc.cls = preburst_models_draw_class(o.binding);
        desc.draw_flags = 0;
        desc.morph = o.morph;
        desc.morph_weights = o.morph != nullptr ? o.weights : nullptr;
        desc.morph_weight_count = o.morph != nullptr ? o.weight_count : 0u;
        desc.uv_offsets = written.uv_offsets;
        desc.uv_offset_count = written.uv_offset_count;
        desc.list_writes = written.list_writes;
        desc.list_write_count = written.list_write_count;
        desc.motion_frame = o.motion_frame;
        desc.motion_frames = o.motion_frames;
        counts.value_draws += valued;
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
    if (!chunk_tex_filled.empty()) {
        for (const uint32_t idx : chunk_tex_filled)
            textures[idx] = sl_ninja_draw_texture{};
        chunk_tex_filled.clear();
    } else if (!sparse_tex) {
        textures.clear();
    }
}

// Draws a leaf's model alone, by its own binding, at the leaf's matrix: a draw opened, its one leaf, and closed. The
// chunk leaf's answer (0 where the game's path draws it), or -1 and false where nothing bound the model alone or its
// binding does not hold it, which the caller counts as unbound.
int chunk_alone(const void* model, const sl_mat34& m, const preburst_chunk_state* state);
bool ginja_alone(const void* model, const float matrix[3][4], const preburst_ginja_state* state);

const sl_ninja_binding* alone_binding(const void* model) {
    const sl_ninja_binding* binding = preburst_models_find(model, SL_NINJA_COMPILE_MODEL);
    uint32_t first = 0;
    if (binding == nullptr || sl_ninja_binding_find_node(binding, reinterpret_cast<uintptr_t>(model), &first) == 0)
        return nullptr;
    return binding;
}

// Checks whether a host polygon list holds only state chunks (blend/texture/material) and no strips or cache ops.
bool is_state_only_polygons(const void* polygons) {
    if (polygons == nullptr)
        return true;
    const auto* p = static_cast<const uint16_t*>(polygons);
    for (uint32_t steps = 0; steps < 64; ++steps) {
        const uint16_t header = *p++;
        const uint32_t type = header & 0xFFu;
        if (type == 0xFFu)
            return true;
        if (type == 0u || type == 1u) // NJD_NULLOFF, NJD_CB_BA
            continue;
        if (type >= 8u && type < 16u) { // tiny texture chunk
            ++p;
            continue;
        }
        if (type >= 16u && type < 64u) { // material chunk
            const int16_t size = static_cast<int16_t>(*p++);
            if (size < 0 || size > 64)
                return false;
            p += static_cast<uint32_t>(size);
            continue;
        }
        return false;
    }
    return false;
}

// When root is a state-only prefix object prepended via .sibling to a bound tree (such as AltModel's alt_model_object
// around a loaded enemy tree), resolves the sibling's binding so the full skinned tree draws with shared vertex cache.
const sl_ninja_binding* find_prefix_binding(const void* root, uint32_t kit_walk, const void** prefix_model) {
    if (root == nullptr || kit_walk == SL_NINJA_COMPILE_MODEL)
        return nullptr;
    const auto* obj = static_cast<const sl_ninja_host_object*>(root);
    if (obj->child != nullptr || obj->sibling == nullptr)
        return nullptr;
    const sl_ninja_binding* sub = preburst_models_find(obj->sibling, kit_walk);
    if (sub == nullptr)
        return nullptr;
    if (obj->model != nullptr) {
        const auto* m = static_cast<const sl_ninja_host_chunk_model*>(obj->model);
        if (m->vertices != nullptr || !is_state_only_polygons(m->polygons))
            return nullptr;
    }
    *prefix_model = obj->model;
    return sub;
}

uint8_t quantize_color(float v) {
    if (!(v > 0.0f))
        return 0;
    const float scaled = v * 255.0f;
    return scaled >= 255.0f ? 255 : static_cast<uint8_t>(scaled);
}

void apply_state_only_polygons(const void* polygons, const preburst_chunk_state* state) {
    if (polygons == nullptr)
        return;
    const auto* p = static_cast<const uint16_t*>(polygons);
    const uint32_t flags = state != nullptr ? (state->render_flags & chunk_flags) : 0u;
    const bool shadow = state != nullptr && (state->ginja_flags & SL_NINJA_GINJA_SHADOW) != 0;
    for (uint32_t steps = 0; steps < 64; ++steps) {
        const uint16_t header = *p++;
        const uint32_t type = header & 0xFFu;
        if (type == 0xFFu)
            return;
        if (type == 0u)
            continue;
        if (type == 1u) {
            carried.blend = static_cast<uint16_t>(header & 0x3F00u);
            continue;
        }
        if (type >= 8u && type < 16u) {
            const uint16_t word = *p++;
            carried.texture = static_cast<int32_t>(word & 0x1FFFu);
            carried.wrap_s = header & 0x2000u ? 0 : header & 0x8000u ? 2 : 1;
            carried.wrap_t = header & 0x1000u ? 0 : header & 0x4000u ? 2 : 1;
            continue;
        }
        if (type >= 16u && type < 64u) {
            const int16_t size = static_cast<int16_t>(*p++);
            if (size < 0)
                return;
            carried.blend = static_cast<uint16_t>(header & 0x3F00u);
            if (shadow) {
                carried.material[0] = 0;
                carried.material[1] = 0;
                carried.material[2] = 0;
                carried.material[3] = 0x7F;
            } else if (((type - 0x10u) & 1u) != 0 && size >= 2) {
                const uint16_t gb = p[0];
                const uint16_t ar = p[1];
                const uint8_t c[4] = {static_cast<uint8_t>(ar), static_cast<uint8_t>(gb >> 8), static_cast<uint8_t>(gb),
                                      static_cast<uint8_t>(ar >> 8)};
                for (int i = 0; i < 4; ++i) {
                    if (flags & SL_NINJA_DRAW_MATERIAL_COLOR)
                        carried.material[i] = quantize_color(state->material_color[i]);
                    else if (flags & SL_NINJA_DRAW_MATERIAL_ADD)
                        carried.material[i] =
                            quantize_color(static_cast<float>(c[i]) / 256.0f + state->material_color[i]);
                    else
                        carried.material[i] = c[i];
                }
            }
            p += static_cast<uint32_t>(size);
            continue;
        }
        return;
    }
}

// Opens a draw of the tree at root by the walk; a shape motion's (PREBURST_CHUNK_SHAPE) moves it by shape at frame.
void open_draw(const void* root, int32_t walk, const float matrix[3][4], const void* shape, float frame) {
    const HostScope scope;
    counts.trees++;
    if (depth > 0)
        counts.nested++;
    if (depth == stack.size())
        stack.emplace_back();
    Open& o = stack[depth++];
    o.kind = walk;
    o.ginja = false;
    o.binding = nullptr;
    o.nodes = nullptr;
    o.node_count = 0;
    o.segment_count = 0;
    o.cursor = 0;
    o.start = to_mat(matrix);
    o.morph = nullptr;
    o.weight_count = 0;
    o.shape_on_kit = false;
    o.motion_frame = o.motion_frames = 0.0f;
    o.prefix_model = nullptr;
    // A shape motion's tree is posed by the motion walk and drawn by the morph its shape motion makes of that walk's
    // binding; one with no morph takes the game's path, which blends its vertices.
    if (walk == PREBURST_CHUNK_SHAPE) {
        o.binding = preburst_models_find(root, SL_NINJA_COMPILE_MOTION);
        if (o.binding == nullptr)
            o.binding = find_prefix_binding(root, SL_NINJA_COMPILE_MOTION, &o.prefix_model);
        o.weight_count = preburst_models_shape_motion(o.binding, shape, frame, &o.morph, o.weights);
        if (o.weight_count == 0) {
            o.binding = nullptr;
            o.morph = nullptr;
            o.prefix_model = nullptr;
            counts.shape_trees++;
            return;
        }
        o.kind = PREBURST_CHUNK_MOTION;
        o.shape_on_kit = true;
        counts.bound_trees++;
        counts.shape_motion_trees++;
        o.node_count = sl_ninja_model_nodes(o.binding->model, &o.nodes);
        o.matrices.resize(o.node_count);
        o.drawn.assign((o.node_count + 31) / 32, 0u);
        return;
    }
    const uint32_t kit_walk = walk == PREBURST_CHUNK_MOTION  ? SL_NINJA_COMPILE_MOTION
                              : walk == PREBURST_CHUNK_MODEL ? SL_NINJA_COMPILE_MODEL
                                                             : 0u;
    o.binding = preburst_models_find(root, kit_walk);
    if (o.binding == nullptr)
        o.binding = find_prefix_binding(root, kit_walk, &o.prefix_model);
    if (o.binding == nullptr) // a tree of the game's code, no load's: compiled at its first draw
        o.binding = preburst_models_compile_host(root, kit_walk);
    if (o.binding == nullptr) {
        o.kind = kind_unbound;
        counts.unbound_trees++;
        return;
    }
    counts.bound_trees++;
    // A tree the game blends draws its morph at the blend's weights; one whose walk has no morph takes the game's
    // path whole: one model's polygon lists cached by NJD_CB_CP are drawn by another's NJD_CB_DP
    // (dispatch_chunk_polygon_list), which a leaf on the kit never caches.
    const int shaped = preburst_models_shape(o.binding, &o.morph, o.weights);
    o.weight_count = shaped > 0 ? 3u : 0u;
    if (shaped < 0) {
        o.kind = kind_written;
        o.binding = nullptr;
        o.morph = nullptr;
        counts.written_trees++;
        counts.shape_misses++;
        return;
    }
    if (shaped > 0)
        counts.shaped_trees++;
    o.node_count = sl_ninja_model_nodes(o.binding->model, &o.nodes);
    o.matrices.resize(o.node_count);
    o.drawn.assign((o.node_count + 31) / 32, 0u);
}

} // namespace

extern "C" void preburst_chunk_open(const void* root, int32_t walk, const float matrix[3][4]) {
    open_draw(root, walk, matrix, nullptr, 0.0f);
}

extern "C" void preburst_chunk_open_shape(const void* root, const void* shape, float frame, const float matrix[3][4]) {
    open_draw(root, shape != nullptr ? PREBURST_CHUNK_SHAPE : PREBURST_CHUNK_MOTION, matrix, shape, frame);
}

extern "C" int preburst_chunk_shape_on_kit(void) { return depth > 0 && stack[depth - 1].shape_on_kit ? 1 : 0; }

extern "C" int preburst_chunk_leaf(const void* model, const float matrix[3][4], const preburst_chunk_state* state,
                                   uint32_t cache_flags, int32_t* cache_index) {
    // The static walk draws a node's model without checking it (ChunkModelDraw.cpp, transform_chunk_object_tree),
    // where the game's leaf would read address 0: no node has it, and nothing is drawn.
    if (model == nullptr)
        return 1;
    // No entry point opened a draw (the game's leaf outside its walks, which no caller does), or a chunk leaf in a
    // Ginja draw's walk: the model is drawn alone.
    if (depth == 0 || stack[depth - 1].ginja) {
        const int drawn = chunk_alone(model, to_mat(matrix), state);
        if (drawn >= 0)
            return drawn;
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
    if (o.prefix_model != nullptr && model == o.prefix_model) {
        const auto* m = static_cast<const sl_ninja_host_chunk_model*>(model);
        apply_state_only_polygons(m->polygons, state);
        o.prefix_model = nullptr;
        return 1;
    }
    // A model its tree does not hold, or any model of a tree nothing bound, is drawn alone; the draw that opens over
    // this one may move the stack, so o is not used after it.
    uint32_t first = 0;
    const uint32_t found =
        o.kind == kind_unbound ? 0u : sl_ninja_binding_find_node(o.binding, reinterpret_cast<uintptr_t>(model), &first);
    if (found == 0) {
        const int drawn = chunk_alone(model, m, state);
        if (drawn >= 0)
            return drawn;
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
    const StageSwap swap = stage_swap();
    if (o.segment_count == 0 || !same_state(o.segments[o.segment_count - 1].state, *state) ||
        o.segments[o.segment_count - 1].cull != cull || !(o.segments[o.segment_count - 1].swap == swap)) {
        const HostScope scope;
        if (o.segment_count == o.segments.size())
            o.segments.emplace_back();
        Segment& seg = o.segments[o.segment_count++];
        seg.state = *state;
        seg.cull = cull;
        seg.swap = swap;
        seg.drawn.assign(o.drawn.size(), 0u);
    }
    set_bit(o.segments[o.segment_count - 1].drawn, index);
    set_bit(o.drawn, index);
    o.matrices[index] = m;
    o.cursor = index + 1;
    counts.nodes++;
    return 1;
}

extern "C" void preburst_draw_motion(float frame, uint32_t frames) {
    // A frame the kit would refuse leaves the draw without a phase rather than undrawn.
    if (depth == 0 || !std::isfinite(frame))
        return;
    Open& o = stack[depth - 1];
    o.motion_frame = frame;
    o.motion_frames = static_cast<float>(frames);
}

extern "C" void preburst_chunk_close(void) {
    if (depth == 0 || stack[depth - 1].ginja)
        return;
    const HostScope scope;
    Open& o = stack[depth - 1];
    if (o.binding != nullptr && o.segment_count > 0 && !preburst_distance_muted())
        record(o);
    --depth;
}

namespace {

int chunk_alone(const void* model, const sl_mat34& m, const preburst_chunk_state* state) {
    if (alone_binding(model) == nullptr)
        return -1;
    // The pose the leaf's cache gave, already taken: the leaf of the draw alone has no cache.
    preburst_chunk_open(model, PREBURST_CHUNK_MODEL, m.m);
    const int drawn = preburst_chunk_leaf(model, m.m, state, 0, nullptr);
    preburst_chunk_close();
    return drawn;
}

} // namespace

extern "C" void preburst_chunk_frame_end(void) {
    const HostScope scope;
    sl_ninja_draw_advance(draw);
    carried = first_state;
    ginja_frame_end();
    last_ids.swap(frame_ids);
    frame_ids.clear();
}

extern "C" void preburst_chunk_release(void) {
    const HostScope scope;
    sl_ninja_draw_destroy(draw);
    draw = nullptr;
    poses.clear();
    preburst_models_release_shapes();
}

extern "C" uint32_t preburst_chunk_frame_ids(const uint64_t** out) {
    if (out != nullptr)
        *out = last_ids.data();
    return static_cast<uint32_t>(last_ids.size());
}

extern "C" void preburst_chunk_get_counts(preburst_chunk_counts* out) {
    if (out == nullptr)
        return;
    *out = counts;
    (void)preburst_draw_texture_matrices(&out->ginja_texture_matrix_ignored);
}

extern "C" void preburst_chunk_print(void) {
    const preburst_chunk_counts& c = counts;
    std::printf("preburst_chunk: trees %" PRIu64 " bound %" PRIu64 " unbound %" PRIu64 " shape %" PRIu64
                " written %" PRIu64 " nested %" PRIu64 " leaves %" PRIu64 " nodes %" PRIu64 " unbound_draws %" PRIu64
                " repeats %" PRIu64 " written_draws %" PRIu64 " shape_draws %" PRIu64 "\n",
                c.trees, c.bound_trees, c.unbound_trees, c.shape_trees, c.written_trees, c.nested, c.leaves, c.nodes,
                c.unbound_draws, c.repeats, c.written_draws, c.shape_draws);
    std::printf("preburst_chunk: shaped %" PRIu64 " shape_misses %" PRIu64 " shape_motions %" PRIu64
                " value_draws %" PRIu64 "\n",
                c.shaped_trees, c.shape_misses, c.shape_motion_trees, c.value_draws);
    std::printf("preburst_chunk: calls %" PRIu64 " failures %" PRIu64 " sections %" PRIu64 " hidden_sections %" PRIu64
                " passed_over %" PRIu64 " missing_textures %" PRIu64 " path_changes %" PRIu64 " extra_stages %" PRIu64
                " cpu_vertices %" PRIu64 " hidden_nodes %" PRIu64 " no_view %" PRIu64 " sizing %" PRIu64
                " pose_saves %" PRIu64 " pose_draws %" PRIu64 " unfollowed_writes %" PRIu64 "\n",
                c.calls, c.failures, c.sections, c.hidden_sections, c.passed_over, c.missing_textures, c.path_changes,
                c.extra_stages, c.cpu_vertices, c.hidden_nodes, c.no_view, c.sizing, c.pose_saves, c.pose_draws,
                c.unfollowed_writes);
    uint64_t ignored = 0;
    (void)preburst_draw_texture_matrices(&ignored);
    std::printf("preburst_ginja: trees %" PRIu64 " bound %" PRIu64 " unbound %" PRIu64 " nested %" PRIu64
                " leaves %" PRIu64 " queued %" PRIu64 " nodes %" PRIu64 " unbound_draws %" PRIu64 " repeats %" PRIu64
                " value_draws %" PRIu64 " flushes %" PRIu64 " calls %" PRIu64 " failures %" PRIu64 " no_lists %" PRIu64
                " sections %" PRIu64 " hidden_sections %" PRIu64 " passed_over %" PRIu64 " missing_textures %" PRIu64
                " extra_stages %" PRIu64 " logic_blends %" PRIu64 " hidden_nodes %" PRIu64 " no_view %" PRIu64
                " texgen_fixed %" PRIu64 " texture_matrix_ignored %" PRIu64 " extra_drawn %" PRIu64 "\n",
                c.ginja_trees, c.ginja_bound_trees, c.ginja_unbound_trees, c.ginja_nested, c.ginja_leaves,
                c.ginja_queued, c.ginja_nodes, c.ginja_unbound_draws, c.ginja_repeats, c.ginja_value_draws,
                c.ginja_flushes, c.ginja_calls, c.ginja_failures, c.ginja_no_lists, c.ginja_sections,
                c.ginja_hidden_sections, c.ginja_passed_over, c.ginja_missing_textures, c.ginja_extra_stages,
                c.ginja_logic_blends, c.ginja_hidden_nodes, c.ginja_no_view, c.ginja_texgen_fixed, ignored,
                c.ginja_extra_drawn);
    std::fflush(stdout);
}

// --- The Ginja draws (step 17e) ------------------------------------------------------------------------------------

namespace {

// The render flags the kit's Ginja draw reads (sl_ninja_ginja_desc.flags), the bits of model_render_flags it reads
// them from. The game's others, which the Ginja draw does not read (0x4 and 0x800 in the routes), are left out.
constexpr uint32_t ginja_known_flags = SL_NINJA_DRAW_ALPHA | SL_NINJA_DRAW_MATERIAL_COLOR | SL_NINJA_DRAW_MATERIAL_ADD |
                                       SL_NINJA_DRAW_NO_DEPTH_WRITE | SL_NINJA_DRAW_BLEND_OVERRIDE |
                                       SL_NINJA_DRAW_EXTRA_STAGES | SL_NINJA_DRAW_ENVIRONMENT |
                                       SL_NINJA_DRAW_DEPTH_ALWAYS | SL_NINJA_DRAW_BLEND_DEPTH;
// Ginja's model queue draws its models at ten (queue_model_draw_matrix).
constexpr size_t queue_size = 10;
// The failed kit calls logged; the rest are counted.
constexpr uint64_t ginja_failures_logged = 8;

// The TEV a run of Ginja's leaves was drawn under past its records' own, from GX's the game set (preburst_draw_tev) at
// the draw, as the console's draw reads its registers: under the render flag 0x80000 with the post counts, the stages
// and generators set, which the kit adds after each record's (SL_NINJA_DRAW_EXTRA_STAGES); with indirect stages and a
// stage's use of one, those, the stages' uses and the matrices, which offset the records' stages that take a use. Each
// stage and indirect stage with the texture its map held at the draw, and each map's size. Zeroed whole before it is
// filled, so that two compare by their bytes. A frame's are kept in ginja_tevs, which a run indexes, until its end.
struct GinjaTev {
    sl_ninja_ginja_stage stages[16];
    sl_ninja_indirect_stage indirects[4];
    sl_ninja_ginja_texgen texgens[8];
    sl_ninja_tev_indirect uses[16];
    float matrices[3][2][3];
    uint16_t map_sizes[8][2];
    uint32_t stage_count, texgen_count, indirect_count, use_count;
    uint32_t extra; // 1 when the stages and generators are added
    int8_t exps[3];
    uint8_t reserved;
};
static_assert(sizeof(GinjaTev) == sizeof(GinjaTev::stages) + sizeof(GinjaTev::indirects) + sizeof(GinjaTev::texgens) +
                                      sizeof(GinjaTev::uses) + sizeof(GinjaTev::matrices) +
                                      sizeof(GinjaTev::map_sizes) + 5 * sizeof(uint32_t) + 4,
              "GinjaTev has no padding, compared by its bytes");
std::vector<GinjaTev> ginja_tevs;

// Ginja's cache and GX's state where the last Ginja draw ended: each draw begins there, as on the console, from
// GXInit's at the frame's first. The material colour is the chunk draws' carried one, GX's one register, and the blend,
// depth and alpha test are the draws' seam's (preburst_screen_state), which every draw on GX's state sets.
sl_ninja_ginja_state ginja_carried;
bool ginja_carried_set;
const void* ginja_list; // the texture list ginja_carried.texture indexes
// A Ginja draw's texture list, as long as the game's, with only the entries its draw reads filled; the rest stay empty.
std::vector<sl_ninja_draw_texture> ginja_textures;
std::vector<uint32_t> ginja_filled; // the entries of ginja_textures a draw filled

bool same_ginja(const preburst_ginja_state& a, const preburst_ginja_state& b) {
    return a.render_flags == b.render_flags && a.ginja_flags == b.ginja_flags && a.lists == b.lists &&
           std::memcmp(a.material_color, b.material_color, sizeof a.material_color) == 0 &&
           a.alpha_reference == b.alpha_reference && a.blend_override == b.blend_override && a.textures == b.textures &&
           a.texgen_fixed == b.texgen_fixed && a.post_stages == b.post_stages && a.post_texgens == b.post_texgens;
}

// The TEV a leaf drawn now in state reads past its record's own (GinjaTev), as its index in ginja_tevs, the last one's
// when it is the same: no_tev when it reads none, outside the render flag 0x80000 with post counts and the stages set,
// and with no stage's use of an indirect stage.
uint32_t held_tev(const preburst_ginja_state& state) {
    const preburst_tev& g = *preburst_draw_tev();
    const bool extra = (static_cast<uint32_t>(state.render_flags) & SL_NINJA_DRAW_EXTRA_STAGES) != 0 &&
                       state.post_stages >= 0 && state.post_texgens >= 0 &&
                       (state.post_stages != 0 || state.post_texgens != 0) && g.stages_set != 0;
    const bool indirect = g.indirect_count != 0 && g.uses_set != 0;
    if (!extra && !indirect)
        return no_tev;
    GinjaTev t;
    std::memset(&t, 0, sizeof t);
    t.extra = extra ? 1u : 0u;
    if (extra) {
        for (uint32_t k = 0; k < 16; ++k) {
            if ((g.stages_set >> k & 1u) == 0)
                continue;
            sl_ninja_ginja_stage& st = t.stages[t.stage_count++];
            std::memcpy(&st, &g.stages[k], offsetof(sl_ninja_ginja_stage, texture));
            if (st.texture_map < PREBURST_TEXTURE_MAPS && st.mode != SL_NINJA_TEV_PASSCLR)
                st.texture.texture = preburst_texture_bound(st.texture_map, &st.texture.sampler);
        }
        for (uint32_t k = 0; k < 8; ++k)
            if ((g.texgens_set >> k & 1u) != 0)
                std::memcpy(&t.texgens[t.texgen_count++], &g.texgens[k], sizeof t.texgens[0]);
    }
    if (indirect) {
        t.indirect_count = g.indirect_count;
        for (uint32_t i = 0; i < g.indirect_count; ++i) {
            sl_ninja_indirect_stage& ind = t.indirects[i];
            std::memcpy(&ind, &g.indirects[i], offsetof(sl_ninja_indirect_stage, texture));
            ind.texture.texture = preburst_texture_bound(ind.texture_map, &ind.texture.sampler);
        }
        for (uint32_t k = 0; k < 16; ++k)
            if ((g.uses_set >> k & 1u) != 0)
                std::memcpy(&t.uses[t.use_count++], &g.uses[k], sizeof t.uses[0]);
        std::memcpy(t.matrices, g.matrices, sizeof t.matrices);
        std::memcpy(t.exps, g.exps, sizeof t.exps);
        for (uint32_t m = 0; m < PREBURST_TEXTURE_MAPS && m < 8; ++m)
            preburst_texture_bound_size(m, t.map_sizes[m]);
    }
    if (!ginja_tevs.empty() && std::memcmp(&ginja_tevs.back(), &t, sizeof t) == 0)
        return static_cast<uint32_t>(ginja_tevs.size() - 1);
    const HostScope scope;
    ginja_tevs.push_back(t);
    return static_cast<uint32_t>(ginja_tevs.size() - 1);
}

// Ginja's environment matrix of a node's matrix, as queue_model_draw_matrix and load_ginja_model_matrices load it:
// Trans(0.5, 0.5, 1) Scale(-0.5, -0.5, 0) times the inverse transpose of m, which is 0 where m has no inverse.
sl_mat34 environment_of(const sl_mat34& m) {
    const float* r0 = m.m[0];
    const float* r1 = m.m[1];
    const float* r2 = m.m[2];
    const float c[3][3] = {
        {r1[1] * r2[2] - r1[2] * r2[1], r1[2] * r2[0] - r1[0] * r2[2], r1[0] * r2[1] - r1[1] * r2[0]},
        {r2[1] * r0[2] - r2[2] * r0[1], r2[2] * r0[0] - r2[0] * r0[2], r2[0] * r0[1] - r2[1] * r0[0]},
        {r0[1] * r1[2] - r0[2] * r1[1], r0[2] * r1[0] - r0[0] * r1[2], r0[0] * r1[1] - r0[1] * r1[0]}};
    const float det = r0[0] * c[0][0] + r0[1] * c[0][1] + r0[2] * c[0][2];
    sl_mat34 out{};
    if (det != 0.0f) {
        const float scale = -0.5f / det;
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 3; ++j)
                out.m[i][j] = c[i][j] * scale;
    }
    out.m[0][3] = 0.5f;
    out.m[1][3] = 0.5f;
    out.m[2][3] = 1.0f;
    return out;
}

// The leaves the queue holds, or a leaf drawn at once, into a run of the state they are drawn in: the last run, when
// the state, GX's cull and its swap are its, else a new one.
void ginja_assign(Open& o, const preburst_ginja_state& state) {
    const uint8_t cull = preburst_screen_state()->cull;
    const StageSwap swap = stage_swap();
    const uint32_t tev = held_tev(state);
    if (o.segment_count == 0 || !same_ginja(o.ginja_segments[o.segment_count - 1].state, state) ||
        o.ginja_segments[o.segment_count - 1].cull != cull || !(o.ginja_segments[o.segment_count - 1].swap == swap) ||
        o.ginja_segments[o.segment_count - 1].tev != tev) {
        const HostScope scope;
        if (o.segment_count == o.ginja_segments.size())
            o.ginja_segments.emplace_back();
        GinjaSegment& seg = o.ginja_segments[o.segment_count++];
        seg.state = state;
        seg.cull = cull;
        seg.swap = swap;
        seg.tev = tev;
        seg.drawn.assign(o.drawn.size(), 0u);
    }
    GinjaSegment& seg = o.ginja_segments[o.segment_count - 1];
    for (const uint32_t index : o.pending) {
        set_bit(seg.drawn, index);
        seg.last = index;
    }
    o.pending.clear();
}

sl_ninja_ginja_state ginja_start(const void* list) {
    if (!ginja_carried_set) {
        sl_ninja_ginja_state_default(&ginja_carried);
        ginja_carried_set = true;
    }
    if (list != ginja_list) {
        ginja_carried.texture = -1; // an index into another list
        ginja_list = list;
    }
    sl_ninja_ginja_state s = ginja_carried;
    std::memcpy(s.material, carried.material, sizeof s.material);
    const sl_ninja_screen_state* gx = preburst_screen_state();
    s.blend_mode = gx->blend_mode;
    s.blend_source = gx->blend_source;
    s.blend_destination = gx->blend_destination;
    s.logic_op = gx->logic_op;
    s.depth_test = gx->depth_test;
    s.depth_compare = gx->depth_compare;
    s.depth_write = gx->depth_write;
    s.early_depth = gx->early_depth;
    s.alpha_compare[0] = gx->alpha_compare[0];
    s.alpha_compare[1] = gx->alpha_compare[1];
    s.alpha_reference[0] = gx->alpha_reference[0];
    s.alpha_reference[1] = gx->alpha_reference[1];
    s.alpha_op = gx->alpha_op;
    return s;
}

// The state a Ginja draw left, kept for the next and handed to the draws' seam, as GX holds it after the draw.
void ginja_end(const sl_ninja_ginja_state& e) {
    ginja_carried = e;
    std::memcpy(carried.material, e.material, sizeof carried.material);
    preburst_draw_blend(e.blend_mode, e.blend_source, e.blend_destination, e.logic_op);
    preburst_draw_depth(e.depth_test, e.depth_compare, e.depth_write);
    preburst_draw_early_depth(e.early_depth);
    preburst_draw_alpha_compare(e.alpha_compare[0], e.alpha_reference[0], e.alpha_op, e.alpha_compare[1],
                                e.alpha_reference[1]);
}

// Fills the entries of the game's list that a draw of model in the start state reads, which are the ones its records'
// texture parameters bind and the start's (sl_ninja_model_textures), into ginja_textures, and returns the list's
// count. The game's lists run to hundreds of textures, of which a model binds a few. Each index filled is added to
// filled, to be emptied after the draw.
uint32_t fill_ginja_textures(const void* list, const sl_ninja_model* model, int32_t start,
                             std::vector<uint32_t>& filled) {
    const uint32_t count = list != nullptr ? preburst_chunk_list_count(list) : 0;
    if (ginja_textures.size() < count)
        ginja_textures.resize(count);
    const uint32_t* used = nullptr;
    const uint32_t used_count = sl_ninja_model_textures(model, &used);
    for (uint32_t k = 0; k < used_count; ++k)
        if (used[k] < count) {
            fill_texture(list, used[k], ginja_textures[used[k]]);
            filled.push_back(used[k]);
        }
    if (start >= 0 && static_cast<uint32_t>(start) < count &&
        !std::binary_search(used, used + used_count, static_cast<uint32_t>(start))) {
        fill_texture(list, static_cast<uint32_t>(start), ginja_textures[start]);
        filled.push_back(static_cast<uint32_t>(start));
    }
    return count;
}

void add_ginja(const sl_ninja_ginja_result& r) {
    counts.ginja_sections += r.sections;
    counts.ginja_hidden_sections += r.hidden_sections;
    counts.ginja_passed_over += r.passed_over;
    counts.ginja_missing_textures += r.missing_textures;
    counts.ginja_extra_stages += r.extra_stages;
    counts.ginja_extra_drawn += r.extra_drawn;
    counts.ginja_logic_blends += r.logic_blends;
}

// The TEV the run was drawn under past its records' own (GinjaTev), into desc: under the render flag 0x80000
// (SL_NINJA_DRAW_EXTRA_STAGES) with the post counts at its leaves, GX's stages and generators the game set, which the
// kit draws after each record's; with a stage's use of an indirect stage, the indirect stages, the uses and the
// matrices, which offset the records' stages that take one. A run with counts drawn while no stage was set is left as
// it was: the kit draws its records alone and counts them (sl_ninja_ginja_result.extra_stages).
void give_tev(const GinjaSegment& seg, sl_ninja_ginja_desc& desc) {
    if (seg.tev >= ginja_tevs.size())
        return;
    const GinjaTev& t = ginja_tevs[seg.tev];
    if (t.extra != 0 && (desc.flags & SL_NINJA_DRAW_EXTRA_STAGES) != 0) {
        desc.extra_stage_count = static_cast<uint8_t>(std::min<int32_t>(seg.state.post_stages, 15));
        desc.extra_texgen_count = static_cast<uint8_t>(std::min<int32_t>(seg.state.post_texgens, 8));
        desc.stages = t.stages;
        desc.stage_count = t.stage_count;
        desc.texgens = t.texgen_count != 0 ? t.texgens : nullptr;
        desc.texgen_count = t.texgen_count;
    }
    if (t.indirect_count != 0) {
        desc.indirects = t.indirects;
        desc.indirect_count = t.indirect_count;
        desc.stage_indirects = t.uses;
        desc.stage_indirect_count = t.use_count;
        std::memcpy(desc.indirect_matrices, t.matrices, sizeof desc.indirect_matrices);
        std::memcpy(desc.indirect_scale_exp, t.exps, sizeof desc.indirect_scale_exp);
        std::memcpy(desc.map_sizes, t.map_sizes, sizeof desc.map_sizes);
    }
}

// Draws the bound Ginja tree o on the kit, a call a run.
void record_ginja(Open& o) {
    if (preburst_model_check_active)
        preburst_model_check_draw(o.binding, 1);
    for (uint32_t i = 0; i < o.node_count; ++i) {
        if (bit(o.drawn, i))
            continue;
        const int32_t parent = o.nodes[i].parent;
        o.matrices[i] = parent >= 0 && static_cast<uint32_t>(parent) < i ? o.matrices[parent] : o.start;
        counts.ginja_hidden_nodes++;
    }
    const sl_mat34* view = nullptr;
    const sl_view shown = preburst_view_draw(&view);
    sl_frame* frame = preburst_frame_open();
    if (shown.id == 0 || frame == nullptr) {
        counts.ginja_no_view++;
        return;
    }
    if (draw == nullptr && (draw = sl_ninja_draw_create()) == nullptr) {
        counts.ginja_failures++;
        return;
    }
    const auto* texture_matrices = reinterpret_cast<const sl_mat34*>(preburst_draw_texture_matrices(nullptr));
    // Texture matrix 4 is each node's own environment matrix in the draws that load it a node, which leave it as
    // their last node's.
    const bool node_environment = o.queued || o.kind == PREBURST_CHUNK_STATIC || o.kind == PREBURST_CHUNK_MODEL;
    const uint64_t owner = preburst_models_owner(o.binding);
    // The lights, channel colors and fog GX holds at the close, which follows the queue's flush and comes before the
    // shadow pass's end sets the fog on again: Ginja's records set their channels by gx_chan_ctrl_light_mask
    // (set_ginja_channel_ctrl), and both channels' colors are GX's. A close whose runs draw no list takes none.
    preburst_draw_lighting lit;
    bool lit_taken = false;
    // What the game wrote to the tree's models, as it stands now: the console's draw reads the bytes here.
    preburst_models_values written{};
    const bool valued = preburst_models_tree_values(o.binding, &written) != 0;
    static sl_ninja_ginja_desc desc{};
    for (uint32_t s = 0; s < o.segment_count; ++s) {
        const GinjaSegment& seg = o.ginja_segments[s];
        const uint32_t lists =
            static_cast<uint32_t>(seg.state.lists) & (SL_NINJA_LISTS_PRIMARY | SL_NINJA_LISTS_SECONDARY);
        if (lists == 0) {
            counts.ginja_no_lists++;
            continue;
        }
        if (!lit_taken) {
            preburst_lighting_for_draw(view, &lit);
            lit_taken = true;
        }
        desc.extra_stage_count = 0;
        desc.extra_texgen_count = 0;
        desc.stages = nullptr;
        desc.stage_count = 0;
        desc.texgens = nullptr;
        desc.texgen_count = 0;
        desc.indirects = nullptr;
        desc.indirect_count = 0;
        desc.stage_indirects = nullptr;
        desc.stage_indirect_count = 0;
        desc.start = ginja_start(seg.state.textures);
        const uint32_t texture_count =
            fill_ginja_textures(seg.state.textures, o.binding->model, desc.start.texture, ginja_filled);
        // A texture the game's write bound is one the model's records need not name.
        for (uint32_t w = 0; w < written.texture_write_count; ++w) {
            const sl_ninja_texture_write& x = written.texture_writes[w];
            if ((x.flags & SL_NINJA_TEXTURE_WRITE_INDEX) != 0 && x.texture < texture_count) {
                fill_texture(seg.state.textures, x.texture, ginja_textures[x.texture]);
                ginja_filled.push_back(x.texture);
            }
        }
        desc.matrices = o.matrices.data();
        desc.matrix_count = o.node_count;
        desc.view = view;
        desc.texture_matrices = texture_matrices;
        desc.texture_matrix_count = 10;
        desc.textures = texture_count == 0 ? nullptr : ginja_textures.data();
        desc.texture_count = texture_count;
        desc.lights = lit.light_count != 0 ? lit.lights : nullptr;
        desc.light_count = lit.light_count;
        desc.light_mask = lit.light_mask;
        std::memcpy(desc.ambient, lit.ambient, sizeof desc.ambient);
        std::memcpy(desc.material1, lit.material[1], sizeof desc.material1);
        std::memcpy(desc.material_color, seg.state.material_color, sizeof desc.material_color);
        const int32_t ref = seg.state.alpha_reference;
        desc.alpha_reference = static_cast<uint8_t>(ref < 0 ? 0 : ref > 255 ? 255 : ref);
        desc.cull = seg.cull;
        desc.swapped = seg.swap.swapped;
        std::memcpy(desc.ras_swap, seg.swap.ras, sizeof desc.ras_swap);
        std::memcpy(desc.texture_swap, seg.swap.texture, sizeof desc.texture_swap);
        desc.fog = lit.fog;
        desc.fog_range = lit.fog_range;
        desc.params = &lit.params;
        desc.lists = lists;
        desc.flags = seg.state.render_flags & ginja_known_flags;
        desc.ginja_flags = (seg.state.ginja_flags & SL_NINJA_GINJA_SHADOW) | (o.queued ? SL_NINJA_GINJA_QUEUED : 0u);
        desc.blend_override = static_cast<uint16_t>(seg.state.blend_override);
        const uint64_t list_owner =
            lists == SL_NINJA_LISTS_PRIMARY ? owner : (owner ^ (static_cast<uint64_t>(lists) * 0x517CC1B727220A95ull));
        desc.id = preburst_object_draw_id(list_owner);
        desc.drawn_nodes = seg.drawn.data();
        desc.cls = preburst_models_draw_class(o.binding);
        desc.draw_flags = 0;
        desc.uv_offsets = written.uv_offsets;
        desc.uv_offset_count = written.uv_offset_count;
        desc.texture_writes = written.texture_writes;
        desc.texture_write_count = written.texture_write_count;
        desc.motion_frame = o.motion_frame;
        desc.motion_frames = o.motion_frames;
        give_tev(seg, desc);
        counts.ginja_value_draws += valued;
        sl_ninja_ginja_result result{};
        const sl_result r = sl_ninja_draw_ginja(draw, frame, shown, o.binding->model, &desc, &result);
        for (const uint32_t index : ginja_filled)
            ginja_textures[index] = sl_ninja_draw_texture{};
        ginja_filled.clear();
        counts.ginja_calls++;
        if (r != SL_OK) {
            if (counts.ginja_failures++ < ginja_failures_logged)
                SL_ERROR("preburst.chunk", "a Ginja draw of the root at %p failed: %s",
                         reinterpret_cast<const void*>(static_cast<uintptr_t>(o.binding->root)), sl_result_string(r));
            continue;
        }
        add_ginja(result);
        ginja_end(result.end);
        frame_ids.push_back(desc.id);
        if (node_environment && (desc.flags & SL_NINJA_DRAW_ENVIRONMENT) != 0) {
            const sl_mat34 env = environment_of(o.matrices[seg.last]);
            preburst_draw_texture_matrix(30 + 3 * 4, env.m, 0); // GX_TEXMTX4, GX_MTX3x4
        }
    }
}

void ginja_frame_end() {
    ginja_carried_set = false;
    ginja_list = nullptr;
    ginja_tevs.clear();
}

} // namespace

extern "C" void preburst_ginja_open(const void* root, int32_t walk, const float matrix[3][4]) {
    const HostScope scope;
    counts.ginja_trees++;
    if (depth > 0)
        counts.ginja_nested++;
    if (depth == stack.size())
        stack.emplace_back();
    Open& o = stack[depth++];
    const int32_t kind = walk & ~PREBURST_GINJA_QUEUED;
    o.kind = kind;
    o.ginja = true;
    o.queued = (walk & PREBURST_GINJA_QUEUED) != 0;
    o.binding = nullptr;
    o.nodes = nullptr;
    o.node_count = 0;
    o.segment_count = 0;
    o.cursor = 0;
    o.pending.clear();
    o.pending.reserve(queue_size);
    o.start = to_mat(matrix);
    o.motion_frame = o.motion_frames = 0.0f;
    const uint32_t kit_walk = kind == PREBURST_CHUNK_MOTION  ? SL_NINJA_COMPILE_MOTION
                              : kind == PREBURST_CHUNK_MODEL ? SL_NINJA_COMPILE_MODEL
                                                             : 0u;
    o.binding = preburst_models_find(root, kit_walk);
    if (o.binding == nullptr) {
        o.kind = kind_unbound;
        counts.ginja_unbound_trees++;
        return;
    }
    counts.ginja_bound_trees++;
    o.node_count = sl_ninja_model_nodes(o.binding->model, &o.nodes);
    o.matrices.resize(o.node_count);
    o.drawn.assign((o.node_count + 31) / 32, 0u);
}

extern "C" void preburst_ginja_leaf(const void* model, const float matrix[3][4], const preburst_ginja_state* state,
                                    int32_t queued) {
    // A node with no model is not drawn by the walks; the queue's NULL would read address 0: nothing is drawn.
    if (model == nullptr)
        return;
    // A Ginja leaf outside a Ginja entry point's walk, a model its tree does not hold, or any model of a tree nothing
    // bound, is drawn alone, at once; the draw that opens over the open one may move the stack, so o is not used after.
    const bool open = depth > 0 && stack[depth - 1].ginja;
    uint32_t first = 0;
    uint32_t found = 0;
    if (open) {
        const Open& o = stack[depth - 1];
        counts.ginja_leaves++;
        counts.ginja_queued += queued != 0;
        if (o.kind != kind_unbound)
            found = sl_ninja_binding_find_node(o.binding, reinterpret_cast<uintptr_t>(model), &first);
    }
    if (found == 0) {
        if (!ginja_alone(model, matrix, state)) {
            preburst_models_unbound(model, 1);
            counts.ginja_unbound_draws++;
        }
        return;
    }
    Open& o = stack[depth - 1];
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
        counts.ginja_repeats++;
        return;
    }
    set_bit(o.drawn, index);
    o.matrices[index] = to_mat(matrix);
    o.cursor = index + 1;
    counts.ginja_nodes++;
    counts.ginja_texgen_fixed += state->texgen_fixed != 0;
    // A queued node is drawn when the queue draws, at its tenth or its flush, in the state there.
    o.pending.push_back(index);
    if (queued == 0 || o.pending.size() == queue_size)
        ginja_assign(o, *state);
}

extern "C" void preburst_ginja_flush(const preburst_ginja_state* state) {
    if (depth == 0 || !stack[depth - 1].ginja)
        return;
    Open& o = stack[depth - 1];
    counts.ginja_flushes++;
    if (!o.pending.empty())
        ginja_assign(o, *state);
}

extern "C" void preburst_ginja_close(void) {
    if (depth == 0 || !stack[depth - 1].ginja)
        return;
    const HostScope scope;
    Open& o = stack[depth - 1];
    if (o.binding != nullptr && o.segment_count > 0 && !preburst_distance_muted())
        record_ginja(o);
    --depth;
}

namespace {

bool ginja_alone(const void* model, const float matrix[3][4], const preburst_ginja_state* state) {
    if (alone_binding(model) == nullptr)
        return false;
    preburst_ginja_open(model, PREBURST_CHUNK_MODEL, matrix);
    preburst_ginja_leaf(model, matrix, state, 0);
    preburst_ginja_close();
    return true;
}

} // namespace
