// SPDX-License-Identifier: GPL-3.0-or-later
// The chunk draws' seam (seam/chunk.cpp, step 17d) on the null sink, through the game's own entry point,
// draw_chunk_object, its walk and its leaf. Each fixture is a small tree built twice: in the console's layout and byte
// order, which the Ninja kit compiles as the importer does (SL_NINJA_COMPILE_ALL_NODES), and as the game's host
// structures, NJS_OBJECTs whose models are poisoned bytes, bound to the compile by preburst_models_bind_compiled as a
// load binds a file's. A draw that read a model's bytes would read the poison. Each check runs in a process of its own,
// as the seams' state lives for the program: chunk_one_call_per_tree, chunk_hidden_node, chunk_nested_draw,
// chunk_ids_stable, chunk_object_owners, chunk_no_cpu_vertices, chunk_shape_blend, chunk_shape_motion,
// chunk_written_values, chunk_material_writes, chunk_swap and chunk_code_tree (preburst_chunk_*), the last on a tree
// of the test's own data,
// as the game's code defines some, and shape_motion_morph (preburst_shape_motion_morph).
#include "types.h"
#include "ginja/ChunkMaterialState.h"
#include "ginja/ChunkModelDraw.h"
#include "ginja/MotionContext.h"
#include "ginja/GinjaMaterialState.h"
#include "pso/render/GinjaUvScroll.h"
#include "ginja/GinjaView.h"
#include "ginja/RenderSbssGlobals.h"
#include "pso/render/StripBufferPair.h"
#include "pso/render/render_util.h"
#include "ginja/MatrixStack.h"
#include "pso/system/NinjaTypes.h"
#include "pso/system/task/TObject.h"
#include "pso/boss/derolle/TBoss2Joint.h"
#include "pso/enemy/epsilon/TObjEneEpsilon.h"
#include "pso/enemy/epsilon/TObjEneEpsilonBody.h"
#include "pso/enemy/gee/TObjEneMe1Gee.h"
#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/dev/render.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/legacy/fp.h>
#include <sonar/render.h>
#include <sonar/render/frame.h>
#include <sonar/sonar.h>

#include <sonar/dev/render_capture.h>

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <new>
#include <utility>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_chunk.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

// --- The console's bytes ------------------------------------------------------------------------------------------

// Bytes at an address, big-endian, as the console lays them out.
struct Image {
    uint32_t base = 0x10000;
    std::vector<uint8_t> b;

    uint32_t at() const { return base + static_cast<uint32_t>(b.size()); }
    void u32(uint32_t x) {
        for (int i = 3; i >= 0; --i)
            b.push_back(static_cast<uint8_t>(x >> (8 * i)));
    }
    void u16(uint32_t x) {
        b.push_back(static_cast<uint8_t>(x >> 8));
        b.push_back(static_cast<uint8_t>(x));
    }
    void f32(float f) {
        uint32_t u;
        std::memcpy(&u, &f, 4);
        u32(u);
    }
    void align() {
        while (b.size() % 4)
            b.push_back(0);
    }
    void set32(uint32_t address, uint32_t x) {
        uint8_t* p = b.data() + (address - base);
        for (int i = 0; i < 4; ++i)
            p[i] = static_cast<uint8_t>(x >> (24 - 8 * i));
    }
};

struct P {
    float x, y, z;
};
struct W {
    P p;
    int16_t weight; // 256 is 1
    uint16_t slot;
};

void chunk_header(Image& im, uint32_t type, uint32_t offset, uint32_t count, uint32_t record_words) {
    im.u32(type | (1u + count * record_words) << 16);
    im.u32(offset | count << 16);
}
// A 0x29 chunk: position and normal.
void vertices_29(Image& im, std::initializer_list<P> points) {
    chunk_header(im, 0x29, 0, static_cast<uint32_t>(points.size()), 6);
    for (const P& p : points) {
        im.f32(p.x), im.f32(p.y), im.f32(p.z);
        im.f32(0), im.f32(1), im.f32(0);
    }
}
// A 0x2C chunk: weighted, replacing (status 0) or adding (2).
void vertices_2c(Image& im, uint32_t status, std::initializer_list<W> ws) {
    chunk_header(im, 0x2Cu | status << 8, 0, static_cast<uint32_t>(ws.size()), 7);
    for (const W& w : ws) {
        im.f32(w.p.x), im.f32(w.p.y), im.f32(w.p.z);
        im.f32(0), im.f32(1), im.f32(0);
        im.u16(static_cast<uint16_t>(w.weight));
        im.u16(w.slot);
    }
}
void vertices_end(Image& im) { im.u32(0xFFu); }
// A 0x40 strip chunk, untextured, of one run.
void strip(Image& im, uint32_t flags, std::initializer_list<int16_t> run) {
    im.u16(0x40u | flags << 8);
    im.u16(1u + 1u + static_cast<uint32_t>(run.size()));
    im.u16(1);
    im.u16(static_cast<uint16_t>(run.size()));
    for (int16_t s : run)
        im.u16(static_cast<uint16_t>(s));
}
// A texture chunk of texture 0 with the clamps of bits (0x2000 in s, 0x1000 in t), then a 0x41 strip chunk of one run:
// each vertex its index and its coordinates in 256ths; with pad, the chunk ends in a zero word past its last vertex,
// as the game's models pad a strip chunk of an odd count of words.
void textured_strip(Image& im, uint32_t bits, std::initializer_list<std::array<int16_t, 3>> run, bool pad = false) {
    im.u16(0x08u | bits);
    im.u16(0);
    im.u16(0x41u | 0x01u << 8);
    im.u16(1u + 1u + 3u * static_cast<uint32_t>(run.size()) + (pad ? 1u : 0u));
    im.u16(1);
    im.u16(static_cast<uint16_t>(run.size()));
    for (const auto& v : run)
        for (int16_t s : v)
            im.u16(static_cast<uint16_t>(s));
    if (pad)
        im.u16(0);
}
void polygons_end(Image& im) {
    im.u16(0x00FF);
    im.align();
}
// A list with a material, as the console holds it, its bytes in the console's order: a material chunk of diffuse,
// ambient and specular (0x17) blending 4 into 4, a texture chunk of texture 0 clamped both ways, a strip chunk with
// coordinates (flags 0x01, unlit) of one run of 4, each vertex its index and its corner's coordinates, and the end.
// The diffuse lies at 4 to 7, its green, blue, alpha and red; the texture chunk's head at 16, and the strip's at 20, as
// the game's TBoss2JointMaterial views a material (TBoss2Joint.h).
std::vector<uint8_t> material_list() {
    Image im;
    im.u16(0x2417);
    im.u16(6);
    im.u32(0x4060FF20u); // diffuse: green 0x40, blue 0x60, alpha 0xFF, red 0x20
    im.u32(0x101080FFu); // ambient
    im.u32(0x202040FFu); // specular
    textured_strip(im, 0x3000u, {{0, 0, 0}, {1, 256, 0}, {2, 0, 256}, {3, 256, 256}});
    polygons_end(im);
    return im.b;
}

// --- The fixtures -------------------------------------------------------------------------------------------------

// What a node's model holds: a square, unlit; the two halves of a triangle whose vertices two nodes weigh; a square
// with texture 0 clamped both ways, its coordinates its corners'; or that square under a material (material_list).
enum class Body { none, square, weights_root, weights_child, textured, material };

struct Spec {
    uint32_t flags; // evalflags
    P pos;
    int32_t parent; // -1 for the root
    Body body;
};

constexpr uint8_t poison = 0xA5;

// A tree as the console lays it out, compiled, and as the game's host structures, bound.
struct Tree {
    std::vector<NJS_OBJECT> objects;   // the walk's nodes: never resized once built
    std::vector<NJS_CNK_MODEL> models; // poisoned: nothing may read them
    std::vector<uint32_t> console_objects;
    std::vector<uint32_t> console_models;    // 0 for a node without one
    Image image;                             // the console's bytes
    std::vector<std::vector<uint8_t>> lists; // a Body::material node's list, set before the build; else material_list's
    sl_ninja_model* compiled = nullptr;
    bool bound = false;

    NJS_OBJECT* root() { return &objects[0]; }
    void* model(size_t i) { return objects[i].model; }
};

// Where a square's corner at p of node i lies: at p, unless a tree is built otherwise.
using Place = std::function<P(size_t i, P p)>;

// The list of node `node`'s textured square as scroll_chunk_plist_uvs leaves it on the console after steps that sum to
// (s, t): its texture chunk's clamps cleared, and its strip's coordinates stepped. No node's for node -1.
struct Scrolled {
    int32_t node = -1;
    int16_t s = 0, t = 0;
};

// Builds and compiles the tree of specs (each node's parent before it), and binds it under the walk, the static walk's
// (0) or the motion walk's (SL_NINJA_COMPILE_MOTION), at its host root with the unit hash, unless bind is false; place
// moves its squares' corners, and scrolled's node has its list as the console's scroll leaves it.
bool build(Tree& t, std::initializer_list<Spec> list, uint64_t hash, bool bind = true, const Place& place = {},
           const Scrolled& scrolled = {}, uint32_t walk = 0) {
    const std::vector<Spec> specs(list);
    const size_t n = specs.size();
    Image im;
    t.console_objects.assign(n, 0);
    t.console_models.assign(n, 0);
    for (size_t i = 0; i < n; ++i) {
        const Spec& s = specs[i];
        t.console_objects[i] = im.at();
        im.u32(s.flags);
        im.u32(0);
        im.f32(s.pos.x), im.f32(s.pos.y), im.f32(s.pos.z);
        im.u32(0), im.u32(0), im.u32(0);
        im.f32(1), im.f32(1), im.f32(1);
        im.u32(0), im.u32(0);
        im.f32(1);
    }
    // The links: each node the child of its parent, or the sibling of its parent's last child.
    std::vector<int32_t> last_child(n, -1);
    std::vector<int32_t> child(n, -1), sibling(n, -1);
    for (size_t i = 1; i < n; ++i) {
        const int32_t p = specs[i].parent;
        if (last_child[p] < 0)
            child[p] = static_cast<int32_t>(i);
        else
            sibling[last_child[p]] = static_cast<int32_t>(i);
        last_child[p] = static_cast<int32_t>(i);
    }
    for (size_t i = 0; i < n; ++i) {
        if (child[i] >= 0)
            im.set32(t.console_objects[i] + 0x2C, t.console_objects[child[i]]);
        if (sibling[i] >= 0)
            im.set32(t.console_objects[i] + 0x30, t.console_objects[sibling[i]]);
    }
    for (size_t i = 0; i < n; ++i) {
        const Body body = specs[i].body;
        if (body == Body::none)
            continue;
        const uint32_t m = im.at();
        for (int w = 0; w < 6; ++w)
            im.u32(0);
        const uint32_t v = im.at();
        const float z = static_cast<float>(i);
        const auto at = [&](P p) { return place ? place(i, p) : p; };
        if (body == Body::square || body == Body::textured || body == Body::material)
            vertices_29(im, {at({0, 0, z}), at({1, 0, z}), at({0, 1, z}), at({1, 1, z})});
        else if (body == Body::weights_root)
            vertices_2c(im, 0, {{{2, 0, 0}, 128, 0}, {{2, 1, 0}, 64, 1}, {{2, 2, 0}, 256, 2}});
        else
            vertices_2c(im, 2, {{{1, 0, 0}, 128, 0}, {{1, 1, 0}, 192, 1}});
        vertices_end(im);
        uint32_t p = 0;
        if (body == Body::square) {
            p = im.at();
            strip(im, 0x01, {0, 1, 2, 3});
            polygons_end(im);
        } else if (body == Body::weights_child) {
            p = im.at();
            strip(im, 0, {0, 1, 2});
            polygons_end(im);
        } else if (body == Body::textured) {
            p = im.at();
            const bool written = scrolled.node == static_cast<int32_t>(i);
            const auto u = [&](int32_t x) { return static_cast<int16_t>(x + (written ? scrolled.s : 0)); };
            const auto v = [&](int32_t y) { return static_cast<int16_t>(y + (written ? scrolled.t : 0)); };
            textured_strip(im, written ? 0u : 0x3000u,
                           {{0, u(0), v(0)}, {1, u(256), v(0)}, {2, u(0), v(256)}, {3, u(256), v(256)}});
            polygons_end(im);
        } else if (body == Body::material) {
            p = im.at();
            const std::vector<uint8_t> bytes = i < t.lists.size() && !t.lists[i].empty() ? t.lists[i] : material_list();
            im.b.insert(im.b.end(), bytes.begin(), bytes.end());
            im.align();
        }
        im.set32(m, v);
        im.set32(m + 4, p);
        im.set32(t.console_objects[i] + 4, m);
        t.console_models[i] = m;
    }
    t.image = im;

    // The game's structures: the same tree, its models' bytes poisoned.
    t.objects.assign(n, NJS_OBJECT{});
    t.models.assign(n, NJS_CNK_MODEL{});
    std::memset(t.models.data(), poison, n * sizeof(NJS_CNK_MODEL));
    for (size_t i = 0; i < n; ++i) {
        NJS_OBJECT& o = t.objects[i];
        o.evalflags = specs[i].flags;
        o.model = specs[i].body != Body::none ? &t.models[i] : nullptr;
        o.pos[0] = specs[i].pos.x, o.pos[1] = specs[i].pos.y, o.pos[2] = specs[i].pos.z;
        o.ang[0] = o.ang[1] = o.ang[2] = 0;
        o.scl[0] = o.scl[1] = o.scl[2] = 1.0f;
        o.child = child[i] >= 0 ? &t.objects[child[i]] : nullptr;
        o.sibling = sibling[i] >= 0 ? &t.objects[sibling[i]] : nullptr;
        o.quat_w = 1.0f;
    }

    sl_ninja_buffer buffer{im.b.data(), im.b.size(), im.base};
    sl_ninja_source source{};
    source.memory = sl_ninja_buffer_memory;
    source.user = &buffer;
    if (sl_ninja_compile_chunk(&source, t.console_objects[0], SL_NINJA_COMPILE_ALL_NODES | walk, &t.compiled) !=
        SL_OK) {
        CHECK(!"the tree compiles");
        return false;
    }
    if (!bind)
        return true;
    const sl_ninja_model_node* nodes = nullptr;
    const uint32_t count = sl_ninja_model_nodes(t.compiled, &nodes);
    CHECK(count == n);
    std::vector<sl_ninja_binding_node> bound;
    for (uint32_t k = 0; k < count; ++k)
        for (size_t i = 0; i < n; ++i)
            if (t.console_objects[i] == nodes[k].address && t.objects[i].model != nullptr)
                bound.push_back(sl_ninja_binding_node{reinterpret_cast<uintptr_t>(t.objects[i].model), k, 0});
    t.bound = preburst_models_bind_compiled(t.root(), walk, t.compiled, bound.data(),
                                            static_cast<uint32_t>(bound.size()), hash) != 0;
    CHECK(t.bound);
    return t.bound;
}

// Compiles node i's model of a built tree alone (SL_NINJA_COMPILE_MODEL), as draw_chunk_model draws one, into
// alone, and binds it at its host model with the unit hash.
bool bind_alone(Tree& t, size_t i, Tree& alone, uint64_t hash) {
    sl_ninja_buffer buffer{t.image.b.data(), t.image.b.size(), t.image.base};
    sl_ninja_source source{};
    source.memory = sl_ninja_buffer_memory;
    source.user = &buffer;
    if (sl_ninja_compile_chunk(&source, t.console_models[i], SL_NINJA_COMPILE_MODEL, &alone.compiled) != SL_OK) {
        CHECK(!"the model compiles alone");
        return false;
    }
    const sl_ninja_binding_node node{reinterpret_cast<uintptr_t>(t.model(i)), 0, 0};
    alone.bound =
        preburst_models_bind_compiled(t.model(i), SL_NINJA_COMPILE_MODEL, alone.compiled, &node, 1, hash) != 0;
    CHECK(alone.bound);
    return alone.bound;
}

// --- The frame ----------------------------------------------------------------------------------------------------

// A 640 x 480 frame on the null sink, each frame captured with capture.
bool start(bool capture = false) {
    sl_init_desc init{};
    init.struct_size = sizeof init;
    init.app_name = "preburst_chunk";
    init.log_level = SL_LOG_ERROR;
    init.flags = SL_INIT_NO_LOG_FILE;
    if (sl_init(&init) != SL_OK)
        return false;
    sl_render_desc desc{};
    desc.struct_size = sizeof desc;
    desc.sink = SL_RENDER_SINK_NULL;
    desc.width = 640;
    desc.height = 480;
    desc.flags = SL_RENDER_HASH_FRAMES | (capture ? SL_RENDER_CAPTURE_FRAMES : 0u);
    return sl_render_init(&desc) == SL_OK;
}

int finish(const char* name, const std::vector<Tree*>& trees) {
    preburst_chunk_release();
    for (Tree* t : trees)
        sl_ninja_model_release(t->compiled);
    sl_shutdown();
    if (failures == 0)
        std::printf("preburst_%s: passed\n", name);
    return failures != 0;
}

// The game's matrix stack, GX's perspective at 4:3, the whole screen, and the camera, through the game's seams.
void scene() {
    init_matrix_stack(nullptr, 32);
    const float n = 1.0f, f = 21000.0f, y = 1.7320508f, x = y / (4.0f / 3.0f);
    float m[4][4] = {{x, 0, 0, 0}, {0, y, 0, 0}, {0, 0, -n / (f - n), -(f * n) / (f - n)}, {0, 0, -1, 0}};
    preburst_draw_projection(m, 0);
    preburst_draw_viewport(0, 0, 640, 480, 0, 1);
    preburst_draw_scissor(0, 0, 640, 480);
    preburst_draw_scissor_offset(0, 0);
    const Vec eye = {0.0f, 2.0f, 20.0f}, target = {0.0f, 0.0f, 0.0f}, up = {0.0f, 1.0f, 0.0f};
    set_camera_look_at(&eye, &target, &up);
}

// The frame ended as the game's copy ends it: the draws the present resolved.
uint32_t end_frame() {
    preburst_frame_end();
    sl_resolved_frame r{};
    if (sl_render_present_resolved(1.0f, &r) != SL_OK) {
        CHECK(!"sl_render_present_resolved");
        return 0;
    }
    return r.draw_count;
}

std::vector<uint64_t> frame_ids() {
    const uint64_t* ids = nullptr;
    const uint32_t count = preburst_chunk_frame_ids(&ids);
    return std::vector<uint64_t>(ids, ids + count);
}

preburst_chunk_counts counts() {
    preburst_chunk_counts c{};
    preburst_chunk_get_counts(&c);
    return c;
}

// The id of a tree's draw, its n'th in the frame.
uint64_t id_of(Tree& t, uint32_t n) { return sl_id_make(preburst_models_owner(preburst_models_find(t.root(), 0)), n); }

#define D(field) (after.field - before.field)

// A root with a square, its child moved 2 along x with a square, that child's child, and the root's second child moved
// 2 along y: four nodes, each with a model.
bool four_nodes(Tree& t, uint64_t hash) {
    return build(t,
                 {{0x7, {0, 0, 0}, -1, Body::square},
                  {0x6, {2, 0, 0}, 0, Body::square},
                  {0x17, {0, 0, 0}, 1, Body::square},
                  {0x16, {0, 2, 0}, 0, Body::square}},
                 hash);
}

bool two_nodes(Tree& t, uint64_t hash) {
    return build(t, {{0x7, {0, 0, 0}, -1, Body::square}, {0x16, {0, 0, 3}, 0, Body::square}}, hash);
}

} // namespace

// A tree is one kit call with a matrix a node, however many nodes it has, and each draw of it another; none reaches
// GX's stubs.
int preburst_check_chunk_one_call_per_tree() {
    if (!start())
        return 1;
    scene();
    Tree t;
    if (four_nodes(t, 0x17D0001)) {
        const uint64_t gx = preburst_gx_calls();
        preburst_chunk_counts before = counts();
        draw_chunk_object(t.root());
        preburst_chunk_counts after = counts();
        CHECK(D(trees) == 1);
        CHECK(D(bound_trees) == 1);
        CHECK(D(leaves) == 4);
        CHECK(D(nodes) == 4);
        CHECK(D(calls) == 1);
        CHECK(D(sections) == 4);
        CHECK(D(hidden_nodes) == 0);
        CHECK(D(unbound_draws) == 0);
        CHECK(D(failures) == 0);
        CHECK(D(no_view) == 0);
        CHECK(D(gx_calls) == 0);
        CHECK(preburst_gx_calls() == gx);
        CHECK(end_frame() == 4);

        // Twice in a frame: a call each.
        before = counts();
        draw_chunk_object(t.root());
        draw_chunk_object(t.root());
        after = counts();
        CHECK(D(calls) == 2);
        CHECK(D(nodes) == 8);
        CHECK(D(sections) == 8);
        CHECK(end_frame() == 8);
        std::printf("preburst_chunk_one_call_per_tree: 4 nodes, 1 call and 4 sections a draw, %" PRIu64 " GX calls\n",
                    after.gx_calls);
    }
    return finish("chunk_one_call_per_tree", {&t});
}

// A node the game hides, or whose parent's walk stops, is left out of the draw, which still draws once.
int preburst_check_chunk_hidden_node() {
    if (!start())
        return 1;
    scene();
    Tree t;
    if (build(
            t,
            {{0x7, {0, 0, 0}, -1, Body::square}, {0x6, {0, 0, 3}, 0, Body::square}, {0x17, {0, 0, 0}, 1, Body::square}},
            0x17D0002)) {
        struct Row {
            uint32_t root_flags, child_flags;
            uint64_t nodes, sections, hidden_sections, hidden_nodes;
        };
        const Row rows[] = {
            {0x7, 0x6, 3, 3, 0, 0},
            {0x7, 0x6 | SL_NINJA_EVAL_HIDE, 2, 2, 1, 1},  // the child hidden: its child still drawn
            {0x7 | SL_NINJA_EVAL_BREAK, 0x6, 1, 1, 2, 2}, // the root's walk stops: neither below it
            {0x7, 0x6, 3, 3, 0, 0},
        };
        for (const Row& r : rows) {
            t.objects[0].evalflags = r.root_flags;
            t.objects[1].evalflags = r.child_flags;
            const preburst_chunk_counts before = counts();
            draw_chunk_object(t.root());
            const preburst_chunk_counts after = counts();
            CHECK(D(calls) == 1);
            CHECK(D(nodes) == r.nodes);
            CHECK(D(sections) == r.sections);
            CHECK(D(hidden_sections) == r.hidden_sections);
            CHECK(D(hidden_nodes) == r.hidden_nodes);
            CHECK(D(unbound_draws) == 0);
            CHECK(end_frame() == r.sections);
        }
    }
    return finish("chunk_hidden_node", {&t});
}

// A tree drawn inside another's draw, as a node's callback draws one, is a draw of its own, recorded when it closes,
// and the outer draw goes on as one call.
int preburst_check_chunk_nested_draw() {
    if (!start())
        return 1;
    scene();
    Tree outer, inner;
    if (two_nodes(outer, 0x17D0003) && build(inner, {{0x17, {0, 0, 0}, -1, Body::square}}, 0x17D0004)) {
        const preburst_chunk_counts before = counts();
        preburst_chunk_open(outer.root(), PREBURST_CHUNK_STATIC, *current_matrix);
        draw_chunk_vertices_cached(outer.model(0));
        draw_chunk_object(inner.root());
        push_matrix();
        post_translate_matrix(outer.objects[1].pos);
        draw_chunk_vertices_cached(outer.model(1));
        pop_matrix();
        preburst_chunk_close();
        const preburst_chunk_counts after = counts();
        CHECK(D(trees) == 2);
        CHECK(D(nested) == 1);
        CHECK(D(calls) == 2);
        CHECK(D(nodes) == 3);
        CHECK(D(hidden_nodes) == 0);
        CHECK(D(unbound_draws) == 0);
        CHECK(end_frame() == 3);
        const std::vector<uint64_t> ids = frame_ids();
        CHECK(ids.size() == 2);
        if (ids.size() == 2) {
            CHECK(ids[0] == id_of(inner, 0));
            CHECK(ids[1] == id_of(outer, 0));
        }
    }
    return finish("chunk_nested_draw", {&outer, &inner});
}

// A draw's id is its tree's binding's owner and its count of that tree's draws in the frame: the same from frame to
// frame, its own for a second draw, and moved by no draw of another tree before it.
int preburst_check_chunk_ids_stable() {
    if (!start())
        return 1;
    scene();
    Tree a, b, c;
    if (two_nodes(a, 0x17D0005) && two_nodes(b, 0x17D0006) && two_nodes(c, 0x17D0007)) {
        draw_chunk_object(a.root());
        draw_chunk_object(b.root());
        draw_chunk_object(a.root());
        end_frame();
        const std::vector<uint64_t> first = frame_ids();
        CHECK(first.size() == 3);
        if (first.size() == 3) {
            CHECK(first[0] == id_of(a, 0));
            CHECK(first[1] == id_of(b, 0));
            CHECK(first[2] == id_of(a, 1));
            CHECK(first[0] != first[1] && first[0] != first[2] && first[1] != first[2]);
        }

        draw_chunk_object(a.root());
        draw_chunk_object(b.root());
        draw_chunk_object(a.root());
        end_frame();
        CHECK(frame_ids() == first);

        // Another tree drawn first moves none.
        draw_chunk_object(c.root());
        draw_chunk_object(a.root());
        draw_chunk_object(b.root());
        draw_chunk_object(a.root());
        end_frame();
        const std::vector<uint64_t> more = frame_ids();
        CHECK(more.size() == 4);
        if (more.size() == 4 && first.size() == 3) {
            CHECK(more[0] == id_of(c, 0));
            CHECK(std::vector<uint64_t>(more.begin() + 1, more.end()) == first);
        }

        // The second draw of a dropped, the first keeps its id.
        draw_chunk_object(a.root());
        draw_chunk_object(b.root());
        end_frame();
        CHECK(frame_ids() == std::vector<uint64_t>(first.begin(), first.begin() + 2));
    }
    return finish("chunk_ids_stable", {&a, &b, &c});
}

namespace {

// One of the game's objects that draws a tree moved x along x, as the game's walk draws it (TObject::render_nodes).
struct Drawer : TObject {
    Tree* tree;
    float x;
    Drawer(TObject* parent, Tree* t, float at) : TObject(parent), tree(t), x(at) {}
    void render() override {
        push_matrix();
        const f32 v[3] = {x, 0.0f, 0.0f};
        post_translate_matrix(v);
        draw_chunk_object(tree->root());
        pop_matrix();
    }
};

bool near(float a, float b) { return a - b < 1e-3f && b - a < 1e-3f; }

// The x of each transform the present resolved, in order.
std::vector<float> xs(const sl_resolved_frame& r) {
    std::vector<float> out;
    for (uint32_t i = 0; i < r.xform_count; ++i)
        out.push_back(r.xforms[i].m[0][3]);
    return out;
}

} // namespace

// Two of the game's objects that draw the same tree, walked by the game's TObject::render_nodes
// (override/TObject_render_nodes.cpp): each object's draws take ids of their own (seam/objects.cpp), none of them a
// draw's outside every object, and keep them when the walk takes the objects in the other order, so the present blends
// each object's matrices with its own last frame's, not with the other's. An object made where another ended takes
// ids of its own.
int preburst_check_chunk_object_owners() {
    if (!start())
        return 1;
    Tree a;
    if (two_nodes(a, 0x17D0008)) {
        TObject root(nullptr);
        Drawer one(&root, &a, 0.0f);
        Drawer two(&root, &a, 10.0f);
        scene();
        root.render_nodes();
        end_frame();
        const std::vector<uint64_t> first = frame_ids();
        CHECK(first.size() == 2);
        if (first.size() == 2) {
            CHECK(first[0] != first[1]);
            CHECK(first[0] != id_of(a, 0) && first[0] != id_of(a, 1));
            CHECK(first[1] != id_of(a, 0) && first[1] != id_of(a, 1));
        }

        // The next tick, the walk takes two first, and each moved 1 along x: halfway, each object's transforms lie
        // halfway along its own way, none snapped.
        one.set_parent(&root);
        one.x = 1.0f;
        two.x = 11.0f;
        scene();
        root.render_nodes();
        preburst_frame_end();
        sl_resolved_frame r{};
        CHECK(sl_render_present_resolved(0.5f, &r) == SL_OK);
        const std::vector<uint64_t> swapped = frame_ids();
        CHECK(swapped.size() == 2);
        if (first.size() == 2 && swapped.size() == 2) {
            CHECK(swapped[0] == first[1]);
            CHECK(swapped[1] == first[0]);
        }
        CHECK(r.xform_count == 4);
        for (uint32_t i = 0; i < r.xform_count; ++i)
            CHECK(r.snaps[i] == SL_SNAP_NONE && r.xform_history[i] == 1);
        const std::vector<float> x = xs(r);
        if (x.size() == 4) {
            CHECK(near(x[0], 10.5f) && near(x[1], 10.5f));
            CHECK(near(x[2], 0.5f) && near(x[3], 0.5f));
        }

        // One ends, and another is made where it lay: two keeps its ids, the new one takes its own.
        one.~Drawer();
        ::new (static_cast<void*>(&one)) Drawer(&root, &a, 1.0f);
        scene();
        root.render_nodes();
        end_frame();
        const std::vector<uint64_t> again = frame_ids();
        CHECK(again.size() == 2);
        if (first.size() == 2 && again.size() == 2) {
            CHECK(again[0] == first[1]);
            CHECK(again[1] != first[0] && again[1] != first[1]);
        }
    }
    return finish("chunk_object_owners", {&a});
}

// A draw transforms no vertex on the CPU: a triangle whose vertices two nodes weigh is skinned by core, and a tree
// nothing bound draws nothing, its leaves counted, without reading its models.
int preburst_check_chunk_no_cpu_vertices() {
    if (!start())
        return 1;
    scene();
    Tree weighed, unbound;
    if (build(weighed,
              {{0x7, {0, 0, 0}, -1, Body::weights_root},
               {SL_NINJA_EVAL_UNIT_ANG | SL_NINJA_EVAL_UNIT_SCL | SL_NINJA_EVAL_BREAK,
                {1, 0, 0},
                0,
                Body::weights_child}},
              0x17D0008) &&
        build(unbound, {{0x7, {0, 0, 0}, -1, Body::square}, {0x16, {0, 0, 3}, 0, Body::square}}, 0x17D0009, false)) {
        sl_ninja_model_counts compiled{};
        CHECK(sl_ninja_model_get_counts(weighed.compiled, &compiled) == SL_OK);
        CHECK(compiled.cpu_vertices == 0);
        const uint64_t gx = preburst_gx_calls();
        preburst_chunk_counts before = counts();
        draw_chunk_object(weighed.root());
        preburst_chunk_counts after = counts();
        CHECK(D(calls) == 1);
        CHECK(D(nodes) == 2);
        CHECK(D(sections) == 1);
        CHECK(D(cpu_vertices) == 0);
        CHECK(D(gx_calls) == 0);
        CHECK(D(unbound_draws) == 0);

        before = counts();
        draw_chunk_object(unbound.root());
        after = counts();
        CHECK(D(trees) == 1);
        CHECK(D(unbound_trees) == 1);
        CHECK(D(unbound_draws) == 2);
        CHECK(D(calls) == 0);
        CHECK(D(nodes) == 0);
        CHECK(preburst_gx_calls() == gx);
        CHECK(end_frame() == 1);
        std::printf("preburst_chunk_no_cpu_vertices: a weighted triangle of 2 nodes, %" PRIu64
                    " vertices summed on the CPU; an unbound tree, %" PRIu64 " draws counted unbound, none drawn\n",
                    after.cpu_vertices, D(unbound_draws));
    }
    return finish("chunk_no_cpu_vertices", {&weighed, &unbound});
}

namespace {

// The capture of a frame of the tree at root drawn alone.
sl_capture* capture_of(Tree& t) {
    draw_chunk_object(t.root());
    end_frame();
    return sl_capture_take();
}

// Whether two captures draw the same triangles, their positions within 1e-5 of clip space; destroys them. quiet: a
// difference is expected, and not printed.
bool same_capture(sl_capture* a, sl_capture* b, bool quiet = false) {
    sl_capture_tolerance tolerance{1e-5f, 1e-5f, 0, 1e-6f, 0};
    sl_capture_difference d{};
    const bool same =
        a != nullptr && b != nullptr && a->triangle_count != 0 && sl_capture_compare(a, b, &tolerance, &d) != 0;
    if (!same && !quiet && a != nullptr && b != nullptr)
        std::printf("game_chunk.cpp: the captures differ at triangle %u vertex %u, field %d\n", d.triangle, d.vertex,
                    static_cast<int>(d.field));
    sl_capture_destroy(a);
    sl_capture_destroy(b);
    return same;
}

preburst_models_counts model_counts() {
    preburst_models_counts c{};
    preburst_models_get_counts(&c);
    return c;
}

// A texture the game loaded: 4 x 4 texels of RGBA8, white, in a list of one, the current render context's.
struct GameTexture {
    u32 pixels[16];
    GinjaSurfaceState surface{};
    GinjaTextureState state{};
    NJS_TEXNAME name{};
    NJS_TEXLIST list{};
    GinjaSceneState context{};
    GinjaSceneState* saved = nullptr;

    GameTexture() {
        for (u32& p : pixels)
            p = 0xFFFFFFFFu;
        surface.id = 1;
        surface.header.format = GX_TF_RGBA8;
        surface.header.width = 4;
        surface.header.height = 4;
        surface.header.size = sizeof pixels;
        surface.header.pixels = pixels;
        surface.ref_count = 1;
        state.surface = &surface;
        state.ref_count = 1;
        name.texture = &state;
        list.textures = &name;
        list.nbTexture = 1;
        context.textures = &list;
        saved = current_render_context;
        current_render_context = &context;
    }
    ~GameTexture() { current_render_context = saved; }
    GameTexture(const GameTexture&) = delete;
    GameTexture& operator=(const GameTexture&) = delete;
};

// The game's blend of the three samples' corners at the weights, as blend_shape_chunk_vertices sums them.
P blended(const std::array<P, 3>& s, const float (&w)[3]) {
    return {w[2] * s[2].x + (w[0] * s[0].x + w[1] * s[1].x), w[2] * s[2].y + (w[0] * s[0].y + w[1] * s[1].y),
            w[2] * s[2].z + (w[0] * s[0].z + w[1] * s[1].z)};
}

} // namespace

// The proportions' blend (preburst_models_shaped, step 17g) draws the tree as a morph of its samples' compiled models
// at the weights, as the bytes the game's blend writes draw when compiled: every node blended, then the second node
// alone with the first drawn as the tree's own, and at other weights by the same morph. A blended model drawn alone
// and a sample nothing bound leave the draw on the game's path, and a free over the tree forgets the blend.
int preburst_check_chunk_shape_blend() {
    if (!start(true))
        return 1;
    scene();
    const std::initializer_list<Spec> specs = {{0x7, {0, 0, 0}, -1, Body::square}, {0x16, {0, 0, 3}, 0, Body::square}};
    const Place samples[3] = {
        [](size_t, P p) { return P{p.x * 1.5f, p.y, p.z}; },
        [](size_t i, P p) { return P{p.x, p.y * 0.5f + 0.25f * static_cast<float>(i), p.z}; },
        [](size_t i, P p) { return P{p.x + 0.125f, p.y * 1.75f, p.z - 0.5f * static_cast<float>(i)}; },
    };
    const auto of = [&](size_t i, P p) {
        std::array<P, 3> s;
        for (int k = 0; k < 3; ++k)
            s[k] = samples[k](i, p);
        return s;
    };
    const float w[3] = {0.2f, 0.3f, 0.5f};
    const float w2[3] = {0.625f, 0.125f, 0.25f};
    Tree tree, a, b, c, all, second, other, unbound_sample, alone, sample_alone;
    if (build(tree, specs, 0x17A0001) && build(a, specs, 0x17A0002, true, samples[0]) &&
        build(b, specs, 0x17A0003, true, samples[1]) && build(c, specs, 0x17A0004, true, samples[2]) &&
        build(all, specs, 0x17A0005, true, [&](size_t i, P p) { return blended(of(i, p), w); }) &&
        build(second, specs, 0x17A0006, true, [&](size_t i, P p) { return i == 0 ? p : blended(of(i, p), w); }) &&
        build(other, specs, 0x17A0007, true, [&](size_t i, P p) { return blended(of(i, p), w2); }) &&
        build(unbound_sample, specs, 0x17A0008, false)) {
        const void* roots[3] = {a.root(), b.root(), c.root()};
        const void* models[2] = {tree.model(0), tree.model(1)};
        preburst_models_counts mb = model_counts();
        preburst_chunk_counts before = counts();
        preburst_models_shaped(tree.root(), roots, w, models, 2);
        sl_capture* drawn = capture_of(tree);
        preburst_chunk_counts after = counts();
        preburst_models_counts ma = model_counts();
        CHECK(ma.shape_blends - mb.shape_blends == 1);
        CHECK(ma.shape_morphs - mb.shape_morphs == 1);
        CHECK(ma.shape_failures == 0);
        CHECK(ma.shape_unmatched_nodes == 0);
        CHECK(ma.shape_unmatched_models == 0);
        CHECK(ma.shape_shared == 0);
        CHECK(ma.shapes == 1);
        CHECK(D(shaped_trees) == 1);
        CHECK(D(calls) == 1);
        CHECK(D(written_trees) == 0);
        CHECK(D(written_draws) == 0);
        CHECK(D(gx_calls) == 0);
        CHECK(same_capture(drawn, capture_of(all)));

        // The second node alone: the first draws as the tree's own.
        preburst_models_shaped(tree.root(), roots, w, models + 1, 1);
        CHECK(same_capture(capture_of(tree), capture_of(second)));

        // A blended model drawn alone has no morph: the game's path draws it, counted, its lists emptied for that
        // draw, while a sample's model alone draws on the kit.
        if (bind_alone(tree, 1, alone, 0x17A0009) && bind_alone(a, 1, sample_alone, 0x17A000A)) {
            for (NJS_CNK_MODEL& m : tree.models)
                m.vertex_list = nullptr, m.polygon_list = nullptr;
            before = counts();
            draw_chunk_model(tree.model(1));
            after = counts();
            std::memset(tree.models.data(), poison, tree.models.size() * sizeof(NJS_CNK_MODEL));
            CHECK(D(shape_misses) == 1);
            CHECK(D(written_trees) == 1);
            CHECK(D(shaped_trees) == 0);
            CHECK(D(calls) == 0);
            before = counts();
            draw_chunk_model(a.model(1));
            after = counts();
            CHECK(D(shape_misses) == 0);
            CHECK(D(written_trees) == 0);
            CHECK(D(calls) == 1);
            end_frame();
            sl_capture_destroy(sl_capture_take());
        }

        // Every node again, at other weights: the first morph, no other made.
        mb = model_counts();
        preburst_models_shaped(tree.root(), roots, w2, models, 2);
        CHECK(same_capture(capture_of(tree), capture_of(other)));
        ma = model_counts();
        CHECK(ma.shape_morphs == mb.shape_morphs);
        CHECK(ma.shape_reused - mb.shape_reused == 1);
        CHECK(ma.shape_held == 2);

        // A sample nothing bound: the tree's walk takes the game's path, counted, until a blend of bound samples. The
        // game's path reads the models' lists, which are poisoned, so they are emptied for that draw alone.
        const void* unbound_roots[3] = {a.root(), unbound_sample.root(), c.root()};
        preburst_models_shaped(tree.root(), unbound_roots, w, models, 2);
        for (NJS_CNK_MODEL& m : tree.models)
            m.vertex_list = nullptr, m.polygon_list = nullptr;
        before = counts();
        draw_chunk_object(tree.root());
        after = counts();
        std::memset(tree.models.data(), poison, tree.models.size() * sizeof(NJS_CNK_MODEL));
        CHECK(model_counts().shape_failures == 1);
        CHECK(D(shape_misses) == 1);
        CHECK(D(written_trees) == 1);
        CHECK(D(written_draws) == 2);
        CHECK(D(calls) == 0);
        end_frame();
        sl_capture_destroy(sl_capture_take());
        preburst_models_shaped(tree.root(), roots, w2, models, 2);
        CHECK(same_capture(capture_of(tree), capture_of(other)));

        // A free over the tree forgets the blend: it draws as its own.
        preburst_models_free(tree.root(), sizeof(NJS_OBJECT));
        CHECK(model_counts().shapes == 0);
        CHECK(model_counts().shape_held == 0);
        before = counts();
        sl_capture* own = capture_of(tree);
        after = counts();
        CHECK(D(shaped_trees) == 0);
        CHECK(D(calls) == 1);
        CHECK(!same_capture(own, capture_of(other), true));
        std::printf("preburst_chunk_shape_blend: 2 nodes blended from 3 samples, %" PRIu64 " morphs made, %" PRIu64
                    " reused\n",
                    model_counts().shape_morphs, model_counts().shape_reused);
    }
    return finish("chunk_shape_blend",
                  {&tree, &a, &b, &c, &all, &second, &other, &unbound_sample, &alone, &sample_alone});
}

namespace {

// A shape motion as the import lays it out for the host (NjsShapeMotion): a row a node of the vertex keys' pointer and
// their count, one channel, each key the node's square's four corners as place gives them at its frame.
struct ShapeMotion {
    struct Row {
        NJS_MKEY_P* keys;
        u32 count;
    };
    std::vector<std::vector<f32>> values;
    std::vector<std::vector<NJS_MKEY_P>> keys;
    std::vector<Row> rows;
    NJS_MOTION motion{};

    // Node i's keys at frames, each corner of its square, at z i, where the k'th place puts it.
    ShapeMotion(size_t nodes, std::initializer_list<u32> frames, const std::vector<Place>& places)
        : ShapeMotion(std::vector<std::vector<u32>>(nodes, std::vector<u32>(frames)), places) {}
    // Node i's keys at frames[i], the k'th of each where the k'th place puts its corners.
    ShapeMotion(const std::vector<std::vector<u32>>& frames, const std::vector<Place>& places) {
        size_t total = 0;
        for (const std::vector<u32>& node : frames)
            total += node.size();
        values.resize(total);
        keys.resize(frames.size());
        size_t at_value = 0;
        for (size_t i = 0; i < frames.size(); ++i) {
            size_t k = 0;
            for (u32 frame : frames[i]) {
                std::vector<f32>& v = values[at_value++];
                const float z = static_cast<float>(i);
                for (P p : {P{0, 0, z}, P{1, 0, z}, P{0, 1, z}, P{1, 1, z}}) {
                    const P at = places[k](i, p);
                    v.insert(v.end(), {at.x, at.y, at.z});
                }
                keys[i].push_back(NJS_MKEY_P{frame, v.data()});
                ++k;
            }
        }
        for (std::vector<NJS_MKEY_P>& node : keys)
            rows.push_back(Row{node.data(), static_cast<u32>(node.size())});
        motion.mdata = rows.data();
        motion.nbFrame = 30;
        motion.type = NJD_MTYPE_VERT_4;
        motion.inp_fn = 1;
    }
    ShapeMotion(const ShapeMotion&) = delete;
    ShapeMotion& operator=(const ShapeMotion&) = delete;
};

// The capture of a frame of the tree drawn by the shape motion at frame.
sl_capture* shape_capture(Tree& t, ShapeMotion& shape, float frame) {
    draw_chunk_model_with_shape_motion(t.root(), nullptr, &shape.motion, frame);
    end_frame();
    return sl_capture_take();
}

} // namespace

// A shape motion's draw (draw_chunk_model_with_shape_motion, step 17g) draws the tree's binding under the motion walk
// as a morph whose keys are the motion's keys (preburst_models_shape_motion), made once for the motion and the tree, at
// the frame's weights: the two keys around it blended as Ninja's sampler blends them, as the bytes of that blend draw
// when compiled, by one kit call with no GX call and no model byte read. A shape motion that makes no morph leaves the
// draw on the game's path, counted, and a free over the motion forgets its morph.
int preburst_check_chunk_shape_motion() {
    if (!start(true))
        return 1;
    scene();
    const std::initializer_list<Spec> specs = {{0x7, {0, 0, 0}, -1, Body::square}, {0x16, {0, 0, 3}, 0, Body::square}};
    const std::vector<Place> places = {
        [](size_t, P p) { return p; },
        [](size_t, P p) { return P{p.x * 1.5f, p.y, p.z}; },
        [](size_t i, P p) { return P{p.x + 0.125f, p.y * 0.5f + 0.25f * static_cast<float>(i), p.z - 0.5f}; },
    };
    // Ninja's blend of keys a and b at rate r (interpolate_shape_vertices).
    const auto between = [&](int a, int b, float r) {
        return [&places, a, b, r](size_t i, P p) {
            const P from = places[a](i, p), to = places[b](i, p);
            return P{from.x + (to.x - from.x) * r, from.y + (to.y - from.y) * r, from.z + (to.z - from.z) * r};
        };
    };
    ShapeMotion shape(2, {0, 10, 20}, places);
    ShapeMotion empty(2, {}, {});
    Tree tree, at5, at17, own;
    if (build(tree, specs, 0x17A0101, true, {}, {}, SL_NINJA_COMPILE_MOTION) &&
        build(at5, specs, 0x17A0102, true, between(0, 1, 0.5f)) &&
        build(at17, specs, 0x17A0103, true, between(1, 2, 0.75f)) && build(own, specs, 0x17A0104)) {
        preburst_models_counts mb = model_counts();
        preburst_chunk_counts before = counts();
        const uint64_t gx = preburst_gx_calls();
        sl_capture* drawn = shape_capture(tree, shape, 5.0f);
        preburst_chunk_counts after = counts();
        preburst_models_counts ma = model_counts();
        CHECK(ma.shape_motions - mb.shape_motions == 1);
        CHECK(ma.shape_motion_morphs - mb.shape_motion_morphs == 1);
        CHECK(ma.shape_motion_failures == 0);
        CHECK(ma.shape_motion_held == 1);
        CHECK(D(shape_motion_trees) == 1);
        CHECK(D(shape_trees) == 0);
        CHECK(D(calls) == 1);
        CHECK(D(cpu_vertices) == 0);
        CHECK(preburst_gx_calls() == gx);
        CHECK(same_capture(drawn, capture_of(at5)));

        // Another frame, between the second key and the third: the same morph at other weights.
        CHECK(same_capture(shape_capture(tree, shape, 17.5f), capture_of(at17)));
        CHECK(model_counts().shape_motion_morphs == ma.shape_motion_morphs);

        // The first key's frame draws the tree's own corners.
        CHECK(same_capture(shape_capture(tree, shape, 0.0f), capture_of(own)));

        // A shape motion with no keys makes no morph: the game's path draws it, counted, once logged. The game's path
        // reads the models' lists, which are poisoned, so they are emptied for those draws.
        for (NJS_CNK_MODEL& m : tree.models)
            m.vertex_list = nullptr, m.polygon_list = nullptr;
        before = counts();
        draw_chunk_model_with_shape_motion(tree.root(), nullptr, &empty.motion, 5.0f);
        draw_chunk_model_with_shape_motion(tree.root(), nullptr, &empty.motion, 6.0f);
        after = counts();
        std::memset(tree.models.data(), poison, tree.models.size() * sizeof(NJS_CNK_MODEL));
        CHECK(model_counts().shape_motion_failures == 1);
        CHECK(D(shape_trees) == 2);
        CHECK(D(shape_motion_trees) == 0);
        CHECK(D(calls) == 0);
        end_frame();
        sl_capture_destroy(sl_capture_take());

        // A free over the motion forgets its morph; its next draw makes it again.
        preburst_models_free(&shape.motion, sizeof shape.motion);
        CHECK(model_counts().shape_motion_held == 0);
        mb = model_counts();
        CHECK(same_capture(shape_capture(tree, shape, 5.0f), capture_of(at5)));
        CHECK(model_counts().shape_motion_morphs - mb.shape_motion_morphs == 1);
        std::printf("preburst_chunk_shape_motion: 2 nodes moved by 3 keys, %" PRIu64 " morphs made, %" PRIu64
                    " failed\n",
                    model_counts().shape_motion_morphs, model_counts().shape_motion_failures);
    }
    return finish("chunk_shape_motion", {&tree, &at5, &at17, &own});
}

namespace {

// Node i's square's corners as the console's own shape blend writes them at frame: interpolate_shape_vertices, the
// game's (pso-decomp's middleware/ginja/src/ShapeMotionDraw.c), run on the node's keys and on a list of the square's
// NJD_CV_VN_D8 records in the host's order, into a buffer of the test's.
std::array<P, 4> console_shape_corners(const ShapeMotion& shape, size_t i, float frame) {
    constexpr u32 record_words = 7; // position, normal and colour
    u32 list[2 + 4 * record_words + 1] = {};
    list[0] = NJD_CV_VN_D8 | (1u + 4u * record_words) << 16;
    list[1] = 4u << 16;
    list[2 + 4 * record_words] = NJD_CE;
    u32 written[sizeof list / sizeof *list] = {};
    u32* const saved = shape_vertex_buffer;
    set_shape_vertex_buffer(written);
    void* out = nullptr;
    interpolate_shape_vertices(const_cast<NJS_MKEY_P*>(shape.keys[i].data()), static_cast<u32>(shape.keys[i].size()),
                               nullptr, 0, frame, list, &out);
    set_shape_vertex_buffer(saved);
    CHECK(out == written);
    std::array<P, 4> corners{};
    for (size_t c = 0; c < 4; ++c)
        std::memcpy(&corners[c], written + 2 + c * record_words, sizeof(P));
    return corners;
}

// Where the console's blend at frame puts node i's corner p, for a tree built of the console's bytes.
Place console_shape_place(const ShapeMotion& shape, float frame) {
    std::vector<std::array<P, 4>> nodes;
    for (size_t i = 0; i < shape.keys.size(); ++i)
        nodes.push_back(console_shape_corners(shape, i, frame));
    return [nodes](size_t i, P p) { return nodes[i][(p.x > 0.5f ? 1 : 0) + (p.y > 0.5f ? 2 : 0)]; };
}

} // namespace

// A shape motion's morph (step 17g) against the console's own blend. Two nodes move by keys at uneven frames, each
// node's its own: 0, 7, 19 and 40, and 0, 12 and 30. At 1,620 frames from 0 to past the motion's 48, whole, between
// keys and next to them, the kit's weights (preburst_models_shape_motion) are, bit for bit, 1 less the rate and the
// rate the console's find_motion_key_interval gives each node's keys, on the keys it finds: past a node's last key
// the last and the first, at the frames past it. At 9 frames the tree draws by one kit call as the bytes the console's
// interpolate_shape_vertices writes for them draw when compiled, with no vertex blended on the CPU.
int preburst_check_shape_motion_morph() {
    if (!start(true))
        return 1;
    scene();
    const std::initializer_list<Spec> specs = {{0x7, {0, 0, 0}, -1, Body::square}, {0x16, {0, 0, 3}, 0, Body::square}};
    const std::vector<Place> places = {
        [](size_t, P p) { return p; },
        [](size_t i, P p) { return P{p.x * 1.5f, p.y - 0.25f * static_cast<float>(i), p.z}; },
        [](size_t i, P p) { return P{p.x + 0.125f, p.y * 0.5f + 0.25f * static_cast<float>(i), p.z - 0.5f}; },
        [](size_t, P p) { return P{p.x * 0.75f - 0.25f, p.y * 1.25f, p.z + 0.25f}; },
    };
    ShapeMotion shape({{0, 7, 19, 40}, {0, 12, 30}}, places);
    shape.motion.nbFrame = 48;
    const uint32_t firsts[2] = {0, 4}; // each node's first target: its keys' frames differ, so each has its own
    // The frames drawn: the second node past its last key at the last three, by a little, as its blend runs far
    // off past it.
    const std::vector<float> drawn_at = {0.0f, 3.25f, 7.0f, 12.5f, 18.999f, 29.75f, 30.0f, 30.5f, 31.25f};
    std::deque<Tree> consoles;
    std::vector<Tree*> trees;
    Tree tree;
    trees.push_back(&tree);
    bool built = build(tree, specs, 0x17A0201, true, {}, {}, SL_NINJA_COMPILE_MOTION);
    for (size_t f = 0; built && f < drawn_at.size(); ++f) {
        consoles.emplace_back();
        trees.push_back(&consoles.back());
        built = build(consoles.back(), specs, 0x17A0210 + f, true, console_shape_place(shape, drawn_at[f]));
    }
    if (built) {
        // The first draw makes the morph.
        const preburst_models_counts mb = model_counts();
        CHECK(same_capture(shape_capture(tree, shape, drawn_at[0]), capture_of(consoles[0])));
        CHECK(model_counts().shape_motion_morphs - mb.shape_motion_morphs == 1);
        const sl_ninja_binding* binding = preburst_models_find(tree.root(), SL_NINJA_COMPILE_MOTION);
        CHECK(binding != nullptr);

        uint32_t frames = 0, bad = 0, past = 0;
        const auto weigh = [&](float frame) {
            float weights[SL_MESH_MAX_MORPH_TARGETS];
            const sl_ninja_morph* morph = nullptr;
            const uint32_t count = preburst_models_shape_motion(binding, &shape.motion, frame, &morph, weights);
            float console[SL_MESH_MAX_MORPH_TARGETS] = {};
            for (size_t i = 0; i < shape.keys.size(); ++i) {
                NJS_MKEY_P* keys = shape.keys[i].data();
                NJS_MKEY_P* a = nullptr;
                NJS_MKEY_P* b = nullptr;
                f32 rate = 0.0f;
                find_motion_key_interval(keys, sizeof(NJS_MKEY_P), static_cast<u32>(shape.keys[i].size()), frame, &a,
                                         &b, &rate);
                console[firsts[i] + (a - keys)] += 1.0f - rate;
                console[firsts[i] + (b - keys)] += rate;
                past += b < a ? 1u : 0u;
            }
            ++frames;
            if (count != 7 || morph == nullptr || std::memcmp(weights, console, count * sizeof(float)) != 0) {
                if (bad++ < 4)
                    std::printf("preburst_shape_motion_morph: at frame %.9g the kit's weights are not the console's\n",
                                static_cast<double>(frame));
            }
        };
        for (int k = 0; k <= 1500; ++k)
            weigh(static_cast<float>(k) * 0.0371f);
        for (const std::vector<NJS_MKEY_P>& node : shape.keys)
            for (const NJS_MKEY_P& key : node)
                for (float d : {-0.5f, -0.001f, 0.0f, 0.001f, 0.5f})
                    weigh(std::max(0.0f, static_cast<float>(key.keyframe) + d));
        for (float frame : {47.0f, 47.999f, 48.0f, 52.5f, 60.0f, 96.25f})
            weigh(frame);
        CHECK(frames == 1501 + 7 * 5 + 6);
        CHECK(bad == 0);
        CHECK(past > 0);

        // The draws at the frames, by the same morph, as the console's bytes draw.
        const preburst_models_counts ma = model_counts();
        size_t drawn_same = 0;
        for (size_t f = 0; f < drawn_at.size(); ++f) {
            const preburst_chunk_counts before = counts();
            sl_capture* drawn = shape_capture(tree, shape, drawn_at[f]);
            const preburst_chunk_counts after = counts();
            CHECK(D(calls) == 1);
            CHECK(D(shape_motion_trees) == 1);
            CHECK(D(cpu_vertices) == 0);
            if (same_capture(drawn, capture_of(consoles[f])))
                ++drawn_same;
            else
                std::printf("preburst_shape_motion_morph: the draw at frame %.9g is not the console's bytes'\n",
                            static_cast<double>(drawn_at[f]));
        }
        CHECK(drawn_same == drawn_at.size());
        CHECK(model_counts().shape_motion_morphs == ma.shape_motion_morphs);
        CHECK(model_counts().shape_motion_failures == 0);
        std::printf("preburst_shape_motion_morph: %u frames' weights the console's, %u past a last key, %zu drawn as "
                    "the console's bytes\n",
                    frames, past, drawn_same);
    }
    return finish("shape_motion_morph", trees);
}

// The game's scroll of a chunk list's coordinates (scroll_chunk_plist_uvs, step 17g) is a value its model's draws hand
// the kit: the tree draws as the bytes the console's write leaves draw when compiled, the clamps of the scrolled
// texture cleared and its strip's coordinates stepped, by one kit call, with no model byte read or written and none
// of the list's. The steps sum, each its remainder of 256 as the game takes it; the scroll of a list no bound model
// has is counted and moves nothing; and a free over the model forgets its values.
int preburst_check_chunk_written_values() {
    if (!start(true))
        return 1;
    scene();
    GameTexture texture;
    const std::initializer_list<Spec> specs = {{0x7, {0, 0, 0}, -1, Body::textured},
                                               {0x16, {0, 0, 3}, 0, Body::textured}};
    Tree tree, plain, once, twice;
    if (build(tree, specs, 0x17B0001) && build(plain, specs, 0x17B0002) &&
        build(once, specs, 0x17B0003, true, {}, {0, 64, -32}) &&
        build(twice, specs, 0x17B0004, true, {}, {0, 108, -64})) {
        // The host's list is never read: it is poison, and stays so. The model's pointer to it is read once, at the
        // list's first scroll, to find the model whose list it is.
        s16 list[8], other[8];
        std::memset(list, poison, sizeof list);
        std::memset(other, poison, sizeof other);
        tree.models[0].polygon_list = list;

        preburst_models_counts mb = model_counts();
        preburst_chunk_counts before = counts();
        CHECK(same_capture(capture_of(tree), capture_of(plain)));
        preburst_chunk_counts after = counts();
        CHECK(D(value_draws) == 0);

        // One scroll: the first node's strip moves by (64, -32) of 256 and its clamps go; the second node's stays.
        scroll_chunk_plist_uvs(list, 64, -32, 0);
        std::memset(tree.models.data(), poison, tree.models.size() * sizeof(NJS_CNK_MODEL));
        preburst_models_counts ma = model_counts();
        CHECK(ma.written - mb.written == 1);
        CHECK(ma.unresolved_writes == mb.unresolved_writes);
        before = counts();
        sl_capture* drawn = capture_of(tree);
        after = counts();
        CHECK(D(calls) == 1);
        CHECK(D(value_draws) == 1);
        CHECK(D(written_trees) == 0);
        CHECK(D(written_draws) == 0);
        CHECK(D(cpu_vertices) == 0);
        CHECK(D(gx_calls) == 0);
        CHECK(D(failures) == 0);
        CHECK(same_capture(drawn, capture_of(once)));
        CHECK(!same_capture(capture_of(tree), capture_of(plain), true));

        // A second, of 300 and -288: the game takes their remainders of 256, 44 and -32, and the steps sum.
        scroll_chunk_plist_uvs(list, 300, -288, 0);
        CHECK(model_counts().written - mb.written == 1);
        CHECK(same_capture(capture_of(tree), capture_of(twice)));

        // A texture the list's chunks do not name moves nothing; nor does a list no bound model has, which is counted.
        scroll_chunk_plist_uvs(list, 16, 16, 5);
        CHECK(same_capture(capture_of(tree), capture_of(twice)));
        scroll_chunk_plist_uvs(other, 16, 16, 0);
        CHECK(model_counts().unresolved_writes - mb.unresolved_writes == 1);
        CHECK(same_capture(capture_of(tree), capture_of(twice)));

        // Nothing wrote the lists.
        bool untouched = true;
        for (size_t i = 0; i < sizeof list; ++i)
            untouched = untouched && reinterpret_cast<const uint8_t*>(list)[i] == poison &&
                        reinterpret_cast<const uint8_t*>(other)[i] == poison;
        CHECK(untouched);

        // A free over the model forgets its values: the tree draws as bound.
        preburst_models_free(tree.model(0), sizeof(NJS_CNK_MODEL));
        CHECK(model_counts().written == mb.written);
        before = counts();
        CHECK(same_capture(capture_of(tree), capture_of(plain)));
        after = counts();
        CHECK(D(value_draws) == 0);
        std::printf("preburst_chunk_written_values: 3 scrolls of a list, 1 model's values held, %" PRIu64
                    " draws given them, %" PRIu64 " GX calls\n",
                    counts().value_draws, counts().gx_calls);
    }
    return finish("chunk_written_values", {&tree, &plain, &once, &twice});
}

namespace {

// scroll_chunk_plist_uvs as the console runs it (pso-decomp's src/pso/render/GinjaUvScroll.cpp), but for the cache's
// flush: the bytes the seam's values are checked against. It runs on a list's shorts in the host's order, which its
// 16-bit sums do not see; advance_chunk_plist is the game's own.
void console_scroll_chunk_plist_uvs(s16* p, s16 du, s16 dv, u16 texture_id) {
    s16 dy;
    s16 dx;
    s32 t;
    u16 n;
    s16 c;
    dx = du % 256;
    dy = dv % 256;
    while ((t = (u8)*p) != 0xFF) {
        if (t == 8 && (p[1] & 0x1FFF) == texture_id) {
            *p &= ~0x3000;
            advance_chunk_plist(&p);
            p += 2;
            n = *p & 0x1FFF;
            p++;
            while (n != 0) {
                c = *p;
                if (c < 0) {
                    c = -c;
                }
                p++;
                while (c != 0) {
                    c--;
                    *++p += dx;
                    *++p += dy;
                    p++;
                }
                n--;
            }
        } else {
            advance_chunk_plist(&p);
        }
    }
}

// Steps of the scrolls, the same in every run: mostly of one sign, so that the sums wrap the 16 bits again and again
// that way; at times any 16-bit step, and the edges' among them.
struct Steps {
    uint64_t x;
    explicit Steps(uint64_t seed) : x(seed) {}
    uint32_t next() {
        x = x * 6364136223846793005u + 1442695040888963407u;
        return static_cast<uint32_t>(x >> 33);
    }
    int16_t step(int32_t sign) {
        static const int16_t edges[] = {32767, -32768, -1, 1, 255, -255, 256, -256, 300, -288, 0};
        const uint32_t r = next() % 16;
        if (r == 0)
            return edges[next() % (sizeof edges / sizeof edges[0])];
        if (r < 4)
            return static_cast<int16_t>(next());
        return static_cast<int16_t>(sign * static_cast<int32_t>(next() % 32768));
    }
};

// The index of the node of the binding that draws the host model.
uint32_t node_of(const sl_ninja_binding* binding, const void* model) {
    for (uint32_t i = 0; binding != nullptr && i < binding->node_count; ++i)
        if (static_cast<uintptr_t>(binding->nodes[i].model) == reinterpret_cast<uintptr_t>(model))
            return binding->nodes[i].index;
    return ~0u;
}

// Whether the tree's capture as its values draw it, a, and the capture of the console's bytes compiled, b, draw the
// same triangles, textures and samplers, each vertex at the console's coordinates 0, or a whole 65536 of its 256ths
// from them where its own 16-bit sum wrapped on the console and the draw's sum did not (sl_ninja_uv_offset): those
// vertices are counted into wrapped. Destroys both.
// x to the nearest whole number. (The game's libc headers make std's float functions its own.)
long long whole(double x) { return static_cast<long long>(x < 0 ? x - 0.5 : x + 0.5); }

bool same_but_wraps(sl_capture* a, sl_capture* b, uint32_t& wrapped) {
    sl_capture_tolerance tolerance{1e-5f, 1e-5f, 0, 0, SL_CAPTURE_IGNORE_TEXCOORDS};
    sl_capture_difference d{};
    bool same = a != nullptr && b != nullptr && a->triangle_count != 0 && sl_capture_compare(a, b, &tolerance, &d) != 0;
    if (!same && a != nullptr && b != nullptr)
        std::printf("game_chunk.cpp: the captures differ at triangle %u vertex %u, field %d\n", d.triangle, d.vertex,
                    static_cast<int>(d.field));
    for (uint32_t k = 0; same && k < a->triangle_count; ++k)
        for (uint32_t j = 0; j < a->triangles[k].vertex_count; ++j)
            for (int c = 0; c < 2; ++c) {
                const double x = a->triangles[k].v[j].texcoord[0][c] * 256.0;
                const double y = b->triangles[k].v[j].texcoord[0][c] * 256.0;
                const long long ux = whole(x), uy = whole(y), off = ux - uy;
                const double ex = x - static_cast<double>(ux), ey = y - static_cast<double>(uy);
                if (ex > 1e-3 || ex < -1e-3 || ey > 1e-3 || ey < -1e-3 || (off != 0 && off != 65536 && off != -65536)) {
                    std::printf(
                        "game_chunk.cpp: triangle %u vertex %u's coordinate %d is %g 256ths, the console's %g\n", k, j,
                        c, x, y);
                    same = false;
                } else if (off != 0) {
                    ++wrapped;
                }
            }
    sl_capture_destroy(a);
    sl_capture_destroy(b);
    return same;
}

} // namespace

// The chunk scroll's values (scroll_chunk_plist_uvs, step 17g) against the bytes the console's own scroll writes,
// over 4,000 steps whose sums wrap the 16 bits several times each way, an eighth of them of a texture the list does
// not name. After each step, every coordinate of the scrolled strip is its corner plus the value's sum, wrapped to 16
// bits, as the console's own sum for that vertex, and the value clears the texture's clamps once the console's write
// cleared them. At every 400th step, and at the first steps where a vertex's own sum wraps, the tree draws by one kit
// call as the console's bytes compiled draw, but for those vertices' coordinates, a whole 65536 256ths off (the
// kit's sl_ninja_uv_offset says why). The host's list stays poison: no byte is written.
int preburst_check_uv_scroll_offset_chunk() {
    if (!start(true))
        return 1;
    scene();
    GameTexture texture;
    const std::initializer_list<Spec> specs = {{0x7, {0, 0, 0}, -1, Body::textured},
                                               {0x16, {0, 0, 3}, 0, Body::textured}};
    Tree tree;
    std::deque<Tree> consoles;
    std::vector<Tree*> trees{&tree};
    if (build(tree, specs, 0x17B1000)) {
        s16 list[8];
        std::memset(list, poison, sizeof list);
        tree.models[0].polygon_list = list;
        // The first node's list as the console holds it (textured_strip's), in the host's order: the texture chunk
        // with its clamps, the strip's chunk, its one run of 4, each vertex its index and coordinates, and the end.
        s16 console[] = {0x3008, 0, 0x0141, 14, 1, 4, 0, 0, 0, 1, 256, 0, 2, 0, 256, 3, 256, 256, 0x00FF};
        const int32_t corners[4][2] = {{0, 0}, {256, 0}, {0, 256}, {256, 256}};
        const preburst_models_counts mb = model_counts();
        preburst_chunk_counts before{}, after{};
        Steps steps(0x17B5EEDu);
        int64_t sums[2] = {0, 0}; // the steps of texture 0, summed without the wrap
        uint32_t wraps[2] = {0, 0}, bad = 0, drawn = 0, wrapped = 0, crossings = 0;
        const int steps_run = 4000;
        for (int k = 0; k < steps_run; ++k) {
            const s16 du = steps.step(1), dv = steps.step(-1);
            const u16 id = k == 0 || steps.next() % 8 != 0 ? 0 : 5;
            console_scroll_chunk_plist_uvs(console, du, dv, id);
            scroll_chunk_plist_uvs(list, du, dv, id);
            // The seam reads the model's pointer to its list (and nothing else of it) at the list's first scroll, and
            // again at the first after a bind, which may have bound another model of the list: the draws below bind.
            if (id == 0) {
                // The 16-bit range a sum lies in: a step from one to another wraps.
                const auto range = [](int64_t x) {
                    const int64_t y = x + 32768;
                    return y >= 0 ? y / 65536 : -((65535 - y) / 65536);
                };
                const int64_t was[2] = {sums[0], sums[1]};
                sums[0] += du % 256;
                sums[1] += dv % 256;
                for (int c = 0; c < 2; ++c)
                    wraps[c] += range(was[c]) != range(sums[c]) ? 1u : 0u;
            }

            const sl_ninja_binding* binding = preburst_models_find(tree.root(), 0);
            preburst_models_values values{};
            preburst_models_tree_values(binding, &values);
            const sl_ninja_uv_offset* o = nullptr;
            uint32_t found = 0;
            for (uint32_t i = 0; i < values.uv_offset_count; ++i)
                if (values.uv_offsets[i].texture == 0) {
                    o = &values.uv_offsets[i];
                    ++found;
                }
            bool ok = found == 1 && o->node == node_of(binding, tree.model(0)) &&
                      ((o->flags & SL_NINJA_UV_UNCLAMP) != 0) == ((console[0] & 0x3000) == 0);
            bool crossing = false;
            for (int j = 0; ok && j < 4; ++j) {
                ok = static_cast<int16_t>(corners[j][0] + o->s) == console[7 + 3 * j] &&
                     static_cast<int16_t>(corners[j][1] + o->t) == console[8 + 3 * j];
                for (int c = 0; c < 2; ++c) {
                    const int32_t at = corners[j][c] + (c == 0 ? o->s : o->t);
                    crossing = crossing || at > 32767 || at < -32768;
                }
            }
            if (!ok && bad++ == 0)
                std::printf(
                    "game_chunk.cpp: step %d (%d, %d of texture %u): the values (%d of texture 0, node %u, "
                    "flags %#x, sums %d, %d) differ from the console's list (clamps %#x, first vertex %d, %d)\n",
                    k, du, dv, id, static_cast<int>(found), o != nullptr ? o->node : ~0u, o != nullptr ? o->flags : 0u,
                    o != nullptr ? o->s : 0, o != nullptr ? o->t : 0, console[0] & 0x3000, console[7], console[8]);
            if (!ok)
                continue;

            // The draw, against the console's bytes compiled.
            if (k % 400 == 399 || (crossing && crossings < 4)) {
                consoles.emplace_back();
                Tree& bytes = consoles.back();
                trees.push_back(&bytes);
                if (build(bytes, specs, 0x17B1001 + drawn, true, {}, {0, console[7], console[8]})) {
                    uint32_t w = 0;
                    before = counts();
                    sl_capture* a = capture_of(tree);
                    after = counts();
                    CHECK(D(calls) == 1);
                    CHECK(D(value_draws) == 1);
                    CHECK(D(cpu_vertices) == 0);
                    CHECK(D(failures) == 0);
                    CHECK(same_but_wraps(a, capture_of(bytes), w));
                    CHECK((w != 0) == crossing);
                    wrapped += w;
                    crossings += crossing ? 1u : 0u;
                }
                ++drawn;
            }
        }
        CHECK(bad == 0);
        CHECK(wraps[0] >= 4 && wraps[1] >= 4);
        CHECK(crossings != 0);
        CHECK(model_counts().written - mb.written == 1);
        CHECK(model_counts().unresolved_writes == mb.unresolved_writes);
        bool untouched = true;
        for (size_t i = 0; i < sizeof list; ++i)
            untouched = untouched && reinterpret_cast<const uint8_t*>(list)[i] == poison;
        CHECK(untouched);
        std::printf("preburst_uv_scroll_offset_chunk: %d steps, the sums wrapped %u and %u times, each step's values "
                    "the console's list; %u draws as the console's bytes, %u of them with %u vertices a whole wrap "
                    "off\n",
                    steps_run, wraps[0], wraps[1], drawn, crossings, wrapped);
    }
    return finish("uv_scroll_offset_chunk", trees);
}

// TObjEneMe1Gee.cpp's pointer to its model's node 4's diffuse, which no header declares.
extern s32* gee_node4_diffuse;

namespace {

// A list's bytes in the console's order, stored and loaded as the console's stb, sth, stw, lbz, lhz and lwz do them:
// big-endian.
struct ConsoleList {
    std::vector<uint8_t> b;
    void stb(uint32_t at, uint8_t x) { b.at(at) = x; }
    void sth(uint32_t at, uint16_t x) { stb(at, static_cast<uint8_t>(x >> 8)), stb(at + 1, static_cast<uint8_t>(x)); }
    void stw(uint32_t at, uint32_t x) {
        sth(at, static_cast<uint16_t>(x >> 16)), sth(at + 2, static_cast<uint16_t>(x));
    }
    uint8_t lbz(uint32_t at) const { return b.at(at); }
    uint16_t lhz(uint32_t at) const { return static_cast<uint16_t>(lbz(at) << 8 | lbz(at + 1)); }
    uint32_t lwz(uint32_t at) const { return uint32_t{lhz(at)} << 16 | lhz(at + 2); }
};

// A list as the host holds it once loaded (sl_ninja_chunk_list_to_host): each 16-bit word in the host's order.
std::vector<s16> host_list(const std::vector<uint8_t>& console) {
    std::vector<s16> h(console.size() / 2);
    for (size_t k = 0; k < h.size(); ++k)
        h[k] = static_cast<s16>(console[2 * k] << 8 | console[2 * k + 1]);
    return h;
}

// The byte the console stores for a float: fctiwz's integer's low byte, as CodeWarrior converts (sonar/legacy/fp.h).
uint8_t console_byte(float f) { return static_cast<uint8_t>(sl_fp_fctiwz_i32(f)); }

// TObjEneEpsilonBody::set_guard_part_colors as the console runs it (pso-decomp's
// src/pso/enemy/epsilon/TObjEneEpsilonBody.cpp, 0x80362638: fctiwz, stb), on one part's list.
void console_set_guard_part_colors(ConsoleList& part, const NJS_ARGB& color) {
    part.stb(7, console_byte(color.r));
    part.stb(4, console_byte(color.g));
    part.stb(5, console_byte(color.b));
}

// TObjEneMe1Gee::apply_model_color as the console runs it (src/pso/enemy/gee/TObjEneMe1Gee.cpp), its node's list's
// diffuse at gee_node4_diffuse, the list's start and 4.
void console_apply_model_color(ConsoleList& node4, s32 core_color_packed) {
    node4.stw(4, static_cast<uint32_t>(core_color_packed));
}

// TBoss2Joint::apply_flash_color as the console runs it (src/pso/boss/derolle/TBoss2Joint.cpp), the body's and the
// rim's materials each at its list's 4 (TBoss2JointMaterial: the diffuse, then the strip's head 16 on).
void console_apply_flash_color(ConsoleList& body, ConsoleList& rim, bool broken, u32 color) {
    u32 c;
    u32 low_mask = ~0xFF000000u;
    if (broken) {
        c = color;
        body.stw(4, ((((c >> 16) & low_mask) | ((c << 16) & 0xFF000000u)) & ~0xFF0000u) | ((c << 16) & 0xFF0000u));
        body.sth(20, static_cast<uint16_t>(body.lhz(20) | NJD_FST_UA));
        body.sth(0, 0x2517);
        rim.stw(4, (rim.lwz(4) & ~0xFF00u) | ((color >> 16) & 0xFF00u));
        return;
    }
    c = color;
    body.stw(4, ((((c >> 16) & low_mask) | ((c << 16) & 0xFF000000u)) & ~0xFF0000u) | ((c << 16) & 0xFF0000u));
    body.sth(20, static_cast<uint16_t>(body.lhz(20) & ~NJD_FST_UA));
    body.sth(0, 0x2517);
    rim.stw(4, rim.lwz(4) | 0xFF00u);
}

// Storage for a game object whose function the test calls without constructing it: the functions called read only
// the fields the test sets, as their console copies above show.
template <typename T>
struct Raw {
    alignas(T) unsigned char bytes[sizeof(T)] = {};
    T* operator->() { return reinterpret_cast<T*>(bytes); }
};

} // namespace

// The writes of material colours into chunk lists (the models' seam's preburst_models_store8 and the rest, step 17g)
// against the bytes the console's own writers store: the game's TObjEneEpsilonBody::set_guard_part_colors,
// TObjEneMe1Gee::apply_model_color and TBoss2Joint::apply_flash_color, called on two nodes' lists bound to a tree,
// beside copies of the console's code on the lists in the console's order, the colours' floats at fctiwz's edges, then
// 3,000 stores of 8, 16 and 32 bits of every byte a draw follows, each with a load of the console's bytes. After each,
// the tree's values are the console's bytes, and every load reads the console's; at each writer's step and every 300th
// store the tree draws by one kit call as the console's bytes compiled draw, with no byte unfollowed; a store that
// lights the strip, which the compile kept no normals to light, is counted unfollowed. The host's lists stay as
// loaded: no byte is written.
int preburst_check_chunk_material_writes() {
    if (!start(true))
        return 1;
    scene();
    GameTexture texture;
    const std::initializer_list<Spec> specs = {{0x7, {0, 0, 0}, -1, Body::material},
                                               {0x16, {0, 0, 3}, 0, Body::material}};
    Tree tree, plain;
    std::deque<Tree> consoles;
    std::vector<Tree*> trees{&tree, &plain};
    if (build(tree, specs, 0x17C2000) && build(plain, specs, 0x17C2001)) {
        const std::vector<uint8_t> own = material_list();
        std::vector<s16> hosts[2] = {host_list(own), host_list(own)};
        const std::vector<s16> loaded = hosts[0];
        ConsoleList consoles_now[2] = {{own}, {own}};
        tree.models[0].polygon_list = hosts[0].data();
        tree.models[1].polygon_list = hosts[1].data();
        const auto host_at = [&](int node, uint32_t offset) {
            return reinterpret_cast<const uint8_t*>(hosts[node].data()) + offset;
        };
        const preburst_models_counts mb = model_counts();
        preburst_chunk_counts before{}, after{};
        uint32_t bad = 0, drawn = 0, loads = 0, bad_loads = 0;

        // The tree's values against the console's lists: each node's list as loaded with its writes, in their order.
        const auto values_match = [&](const char* what) {
            const sl_ninja_binding* binding = preburst_models_find(tree.root(), 0);
            preburst_models_values values{};
            preburst_models_tree_values(binding, &values);
            const uint32_t nodes[2] = {node_of(binding, tree.model(0)), node_of(binding, tree.model(1))};
            std::vector<uint8_t> drawn_lists[2] = {own, own};
            bool ok = nodes[0] != ~0u && nodes[1] != ~0u;
            for (uint32_t i = 0; ok && i < values.list_write_count; ++i) {
                const sl_ninja_list_write& w = values.list_writes[i];
                const int n = w.node == nodes[0] ? 0 : w.node == nodes[1] ? 1 : -1;
                ok = n >= 0 && w.mask != 0 && w.mask <= 0xF && w.reserved[0] == 0 && w.reserved[1] == 0 &&
                     w.reserved[2] == 0;
                for (uint32_t k = 0; ok && k < 4; ++k)
                    if ((w.mask >> k & 1u) != 0) {
                        ok = w.offset + k < own.size();
                        if (ok)
                            drawn_lists[n][w.offset + k] = w.bytes[k];
                    }
            }
            ok = ok && drawn_lists[0] == consoles_now[0].b && drawn_lists[1] == consoles_now[1].b;
            if (!ok && bad++ == 0)
                std::printf("game_chunk.cpp: after %s, the values (%u writes) differ from the console's lists\n", what,
                            values.list_write_count);
            return values.list_write_count;
        };
        // The tree drawn by one kit call as the console's lists compiled draw, no byte of the values unfollowed.
        const auto draws_match = [&](uint32_t writes) {
            consoles.emplace_back();
            Tree& bytes = consoles.back();
            trees.push_back(&bytes);
            bytes.lists = {consoles_now[0].b, consoles_now[1].b};
            if (build(bytes, specs, 0x17C2100 + drawn)) {
                before = counts();
                sl_capture* a = capture_of(tree);
                after = counts();
                CHECK(D(calls) == 1);
                CHECK(D(value_draws) == (writes != 0 ? 1u : 0u));
                CHECK(D(unfollowed_writes) == 0);
                CHECK(D(cpu_vertices) == 0);
                CHECK(D(failures) == 0);
                if (!same_capture(a, capture_of(bytes))) {
                    CHECK(false);
                    std::printf("game_chunk.cpp: draw %u, the strips' flags %#x and %#x\n", drawn,
                                consoles_now[0].lbz(20), consoles_now[1].lbz(20));
                }
            }
            ++drawn;
        };

        // The game's writers.
        const NJS_ARGB colors[] = {{0.0f, 255.0f, 0.0f, 128.0f},
                                   {1.0f, 300.0f, -1.0f, 127.9f},
                                   {0.0f, 3e9f, -3e9f, __builtin_nanf("")},
                                   {0.0f, -129.5f, 256.0f, 255.99f}};
        u8* const table_was[9] = {
            epsilon_guard_part_color_table[0], epsilon_guard_part_color_table[1], epsilon_guard_part_color_table[2],
            epsilon_guard_part_color_table[3], epsilon_guard_part_color_table[4], epsilon_guard_part_color_table[5],
            epsilon_guard_part_color_table[6], epsilon_guard_part_color_table[7], epsilon_guard_part_color_table[8]};
        for (u8*& part : epsilon_guard_part_color_table)
            part = reinterpret_cast<u8*>(hosts[0].data());
        Raw<TObjEneEpsilonBody> epsilon;
        bool differs = false;
        for (const NJS_ARGB& color : colors) {
            NJS_ARGB c = color;
            epsilon->TObjEneEpsilonBody::set_guard_part_colors(&c);
            console_set_guard_part_colors(consoles_now[0], color);
            draws_match(values_match("set_guard_part_colors"));
            if (!differs)
                differs = !same_capture(capture_of(tree), capture_of(plain), true);
        }
        for (int i = 0; i < 9; ++i)
            epsilon_guard_part_color_table[i] = table_was[i];

        s32* const gee_was = gee_node4_diffuse;
        gee_node4_diffuse = reinterpret_cast<s32*>(hosts[0].data() + 2);
        Raw<TObjEneMe1Gee> gee;
        for (const uint32_t packed : {0x80FF4020u, 0x4060FF20u, 0x00000000u}) {
            gee->core_color_packed = static_cast<s32>(packed);
            gee->TObjEneMe1Gee::apply_model_color();
            console_apply_model_color(consoles_now[0], static_cast<s32>(packed));
            draws_match(values_match("apply_model_color"));
        }
        gee_node4_diffuse = gee_was;

        Raw<TBoss2Joint> joint;
        joint->body_material = reinterpret_cast<TBoss2JointMaterial*>(hosts[0].data() + 2);
        joint->rim_material = reinterpret_cast<TBoss2JointMaterial*>(hosts[1].data() + 2);
        const std::pair<bool, uint32_t> flashes[] = {
            {true, 0x7F123456u}, {false, 0xFFABCDEFu}, {true, 0x00000000u}, {false, 0x80FF00FFu}};
        for (const auto& [broken, color] : flashes) {
            joint->joint_flags = broken ? TBoss2Joint::SHELL_BROKEN : 0;
            joint->color = color;
            joint->apply_flash_color();
            console_apply_flash_color(consoles_now[0], consoles_now[1], broken, color);
            draws_match(values_match("apply_flash_color"));
        }

        // Stores of every byte a draw follows: the material's blend (its head's first byte) and diffuse, the
        // texture's byte, and the strip's flags (alpha, double-sided and the rest of the low five but unlit, which
        // stays the model's own: the compile kept no normals to light it, below), at times the byte held or the
        // model's own; a 16-bit store at a head keeps its type.
        Steps steps(0x17C5EEDu);
        const int stores_run = 3000;
        for (int k = 0; k < stores_run; ++k) {
            const int n = static_cast<int>(steps.next() % 2);
            ConsoleList& c = consoles_now[n];
            const uint32_t pick = steps.next() % 13;
            uint32_t value = steps.next();
            const uint32_t r = steps.next() % 8;
            const auto byte_at = [&](uint32_t at, uint32_t x) { return at == 20 ? (x & 0x1Eu) | 0x01u : x & 0xFFu; };
            if (pick < 7) {
                static const uint32_t at8[7] = {0, 4, 5, 6, 7, 16, 20};
                const uint32_t at = at8[pick];
                const uint8_t x = static_cast<uint8_t>(r == 0 ? c.lbz(at) : r == 1 ? own[at] : byte_at(at, value));
                preburst_models_store8(host_at(n, at), x);
                c.stb(at, x);
            } else if (pick < 12) {
                static const uint32_t at16[5] = {4, 6, 0, 16, 20};
                const uint32_t at = at16[pick - 7];
                uint16_t x = static_cast<uint16_t>(r == 0 ? c.lhz(at) : r == 1 ? (own[at] << 8 | own[at + 1]) : value);
                if (at == 0 || at == 16 || at == 20)
                    x = static_cast<uint16_t>(byte_at(at, x >> 8) << 8 | own[at + 1]);
                preburst_models_store16(host_at(n, at), x);
                c.sth(at, x);
            } else {
                const uint32_t x = r == 0 ? c.lwz(4) : r == 1 ? ConsoleList{own}.lwz(4) : value;
                preburst_models_store32(host_at(n, 4), x);
                c.stw(4, x);
            }
            // A load anywhere in the list, of 8, 16 or 32 bits at its own alignment, reads the console's bytes.
            const uint32_t width = 1u << (steps.next() % 3);
            const uint32_t at = (steps.next() % static_cast<uint32_t>(own.size() - 4)) & ~(width - 1);
            const int m = static_cast<int>(steps.next() % 2);
            const uint32_t got = width == 1   ? preburst_models_load8(host_at(m, at))
                                 : width == 2 ? preburst_models_load16(host_at(m, at))
                                              : preburst_models_load32(host_at(m, at));
            const uint32_t want = width == 1   ? consoles_now[m].lbz(at)
                                  : width == 2 ? consoles_now[m].lhz(at)
                                               : consoles_now[m].lwz(at);
            ++loads;
            if (got != want && bad_loads++ == 0)
                std::printf("game_chunk.cpp: store %d: a load of %u bytes at %u of list %d read %#x, the console's "
                            "%#x\n",
                            k, width, at, m, got, want);
            const uint32_t writes = values_match("a store");
            if (k % 300 == 299)
                draws_match(writes);
        }
        // A store that lights the strip, which the compile kept no normals to light, is drawn with the compile's
        // lighting and counted as not followed.
        preburst_models_store8(host_at(0, 20), static_cast<uint8_t>(consoles_now[0].lbz(20) & ~0x01u));
        before = counts();
        sl_capture_destroy(capture_of(tree));
        after = counts();
        CHECK(D(unfollowed_writes) == 1);
        preburst_models_store8(host_at(0, 20), consoles_now[0].lbz(20));
        CHECK(bad == 0);
        CHECK(bad_loads == 0);
        CHECK(differs);
        const preburst_models_counts ma = model_counts();
        CHECK(ma.unresolved_list_bytes == mb.unresolved_list_bytes);
        CHECK(ma.list_stores - mb.list_stores != 0);
        CHECK(hosts[0] == loaded && hosts[1] == loaded);
        std::printf("preburst_chunk_material_writes: 3 writers' %u calls and %d stores, each leaving the values the "
                    "console's lists; %u loads the console's bytes; %u draws as the console's bytes, %" PRIu64
                    " list stores, the lists unwritten; a store lighting the strip unfollowed\n",
                    static_cast<unsigned>(std::size(colors) + 3 + std::size(flashes)), stores_run, loads, drawn,
                    ma.list_stores - mb.list_stores);
    }
    return finish("chunk_material_writes", trees);
}

namespace {

// StripBufferPair as the console runs it (pso-decomp's src/pso/render/ChunkTextureStripCollector.cpp): its count, its
// collect and its scroll, on lists in the host's order, which its 16-bit sums do not see; the bytes the seam's values
// are checked against. The constructor's walk takes the lists in the tree's order.
struct ConsolePair {
    s32 uv_count = 0;
    s32 strip_count = 0;
    std::vector<StripUvRef> strips;
    std::vector<s16> uvs;
    s32 plist_texture_matches_filter = 0;
    StripUvRef* plist_strip_write_ptr = nullptr;
    s16* plist_strip_uv_write_ptr = nullptr;

    ConsolePair(const std::vector<s16*>& lists, s32 texture_filter) {
        plist_texture_matches_filter = 0;
        for (s16* plist : lists)
            count_plist_strips_by_texture(plist, texture_filter);
        strips.resize(static_cast<size_t>(strip_count));
        uvs.resize(static_cast<size_t>(uv_count) * 2);
        plist_strip_write_ptr = strips.data();
        plist_strip_uv_write_ptr = uvs.data();
        plist_texture_matches_filter = 0;
        for (s16* plist : lists)
            collect_plist_strips_by_texture(plist, texture_filter);
    }
    void count_plist_strips_by_texture(s16* plist, s32 texture_filter) {
        s16 c;
        s32 skip;
        u32 n;
        u32 i;
        s16 len;
        while ((c = *plist++) != 0xFF) {
            if ((c & 0xFF) < 8) {
                continue;
            }
            c = c & 0xFF;
            if (c < 0x10) {
                if ((*plist++ & 0x1FFF) == texture_filter) {
                    plist_texture_matches_filter = 1;
                } else {
                    plist_texture_matches_filter = 0;
                }
            } else if (c < 0x40) {
                skip = *(u16*)plist;
                plist++;
                plist += skip;
            } else {
                s32 size = *(u16*)plist;
                plist++;
                if (plist_texture_matches_filter != 0 && c == 0x41) {
                    strip_count++;
                    n = *plist++ & 0x3FFF;
                    for (i = 0; i < n; i++) {
                        len = *plist++;
                        if (len < 0) {
                            len = -len;
                        }
                        uv_count += len;
                        plist += len * 3;
                    }
                } else {
                    plist += size;
                }
            }
        }
    }
    void collect_plist_strips_by_texture(s16* plist, s32 texture_filter) {
        s16 c;
        s16 type;
        u32 n;
        u32 i;
        s16 len;
        s32 k;
        while ((c = *plist++) != 0xFF) {
            if ((c & 0xFF) < 8) {
                continue;
            }
            type = c & 0xFF;
            if (type < 0x10) {
                if ((*plist++ & 0x1FFF) == texture_filter) {
                    plist_texture_matches_filter = 1;
                } else {
                    plist_texture_matches_filter = 0;
                }
            } else if (type < 0x40) {
                s32 skip = *(u16*)plist;
                plist++;
                plist += skip;
            } else {
                s32 skip = *(u16*)plist;
                plist++;
                if (plist_texture_matches_filter != 0 && type == 0x41) {
                    plist_strip_write_ptr->strip = plist;
                    plist_strip_write_ptr->uv = plist_strip_uv_write_ptr;
                    plist_strip_write_ptr++;
                    n = *plist++ & 0x3FFF;
                    for (i = 0; i < n; i++) {
                        len = *plist++;
                        if (len < 0) {
                            len = -len;
                        }
                        for (k = 0; k < len; k++) {
                            *plist_strip_uv_write_ptr++ = plist[1];
                            *plist_strip_uv_write_ptr++ = plist[2];
                            plist += 3;
                        }
                    }
                } else {
                    plist += skip;
                }
            }
        }
    }
    void scroll_uvs(s16 scroll_u, s16 scroll_v) {
        s32 i;
        s16* strip;
        s16* uv;
        u32 n;
        u32 j;
        s32 len;
        s32 k;
        scroll_u %= 256;
        scroll_v %= 256;
        for (i = 0; i < strip_count; i++) {
            strip = strips[i].strip;
            uv = strips[i].uv;
            n = *strip++ & 0x3FFF;
            for (j = 0; j < n; j++) {
                len = *strip++;
                if (len < 0) {
                    len = -len;
                }
                for (k = 0; k < len; k++) {
                    strip[1] = uv[0] + scroll_u;
                    strip[2] = uv[1] + scroll_v;
                    uv += 2;
                    strip += 3;
                }
            }
        }
    }
};

// A list in the host's order as the console's bytes: each 16-bit word high byte first.
std::vector<uint8_t> console_bytes(const std::vector<s16>& host) {
    std::vector<uint8_t> b;
    for (const s16 w : host)
        b.push_back(static_cast<uint8_t>(static_cast<uint16_t>(w) >> 8)), b.push_back(static_cast<uint8_t>(w));
    return b;
}

// A list of two strips of texture 0, each after a texture chunk of it, the first clamped, with a plain strip between
// them, which no scroll moves; the second strip's run of 3, its chunk padded, which the console's walk reads past.
std::vector<uint8_t> two_strip_list() {
    Image im;
    textured_strip(im, 0x3000u, {{0, 0, 0}, {1, 256, 0}, {2, 0, 256}, {3, 256, 256}});
    strip(im, 0x01, {0, 1, 2});
    textured_strip(im, 0u, {{1, 512, 0}, {3, 512, 256}, {0, 256, 0}}, true);
    polygons_end(im);
    return im.b;
}

// A list whose strip follows a material chunk after its texture chunk: the console's pair takes it, as the texture
// chunk's match lasts, but no uv offset moves a strip that is not right after its texture chunk.
std::vector<uint8_t> material_between_list() {
    Image im;
    im.u16(0x08u | 0x3000u);
    im.u16(0);
    im.u16(0x2417);
    im.u16(6);
    im.u32(0x4060FF20u);
    im.u32(0x101080FFu);
    im.u32(0x202040FFu);
    im.u16(0x41u | 0x01u << 8);
    im.u16(1u + 1u + 3u * 4u);
    im.u16(1);
    im.u16(4);
    for (const std::array<int16_t, 3>& v : {std::array<int16_t, 3>{0, 0, 0}, std::array<int16_t, 3>{1, 256, 0},
                                            std::array<int16_t, 3>{2, 0, 256}, std::array<int16_t, 3>{3, 256, 256}})
        for (int16_t s : v)
            im.u16(static_cast<uint16_t>(s));
    polygons_end(im);
    return im.b;
}

} // namespace

// A StripBufferPair's scrolls (collect_plist_strips_by_texture and StripBufferPair::scroll_uvs, step 17g, Olga Flow's
// and the others') against the bytes the console's own pair writes: the game's constructor over a tree of two nodes,
// the first's list scrolled before by scroll_chunk_plist_uvs to near the 16 bits' edge, the second's of two strips of
// the texture and a plain one, beside a copy of the console's pair on the lists in the host's order; then 3,000 of the
// pair's scrolls, a sixteenth of them scroll_chunk_plist_uvs's of the first list in their place, and again with a
// second pair. After each step, every coordinate of a strip the pair took is its loaded value plus its node's value,
// wrapped to 16 bits, as the console's; the first node's value clears its clamps, the second's does not. At every
// 500th step and the first steps a vertex's own sum wraps, the tree draws by one kit call as the console's lists
// compiled draw, but for those vertices' coordinates, a whole 65536 256ths off. A pair over a list whose strip the
// console takes but no uv offset moves is counted unfollowed. The host's lists stay as loaded: no byte is written.
int preburst_check_uv_scroll_offset_pair() {
    if (!start(true))
        return 1;
    scene();
    GameTexture texture;
    const std::initializer_list<Spec> specs = {{0x7, {0, 0, 0}, -1, Body::material},
                                               {0x16, {0, 0, 3}, 0, Body::material}};
    Tree tree, odd;
    std::deque<Tree> consoles;
    std::vector<Tree*> trees{&tree, &odd};
    const std::vector<uint8_t> own[2] = {material_list(), two_strip_list()};
    tree.lists = {own[0], own[1]};
    odd.lists = {material_between_list()};
    if (build(tree, specs, 0x17E1000) && build(odd, {{0x7, {0, 0, 0}, -1, Body::material}}, 0x17E1001)) {
        std::vector<s16> hosts[2] = {host_list(own[0]), host_list(own[1])};
        const std::vector<s16> loaded[2] = {hosts[0], hosts[1]};
        std::vector<s16> console[2] = {hosts[0], hosts[1]};
        tree.models[0].polygon_list = hosts[0].data();
        tree.models[1].polygon_list = hosts[1].data();
        const preburst_models_counts mb = model_counts();
        preburst_chunk_counts before{}, after{};
        Steps steps(0x17E5EEDu);
        uint32_t bad = 0, drawn = 0, wrapped = 0, crossings = 0, plists = 0, scrolls = 0;

        // The first list's strip scrolled by the console's own scroll and the game's, to near the 16 bits' edge.
        const auto plist_scroll = [&](s16 du, s16 dv) {
            console_scroll_chunk_plist_uvs(console[0].data(), du, dv, 0);
            scroll_chunk_plist_uvs(hosts[0].data(), du, dv, 0);
            ++plists;
        };
        // The console reduces each step mod 256: 128 steps of 255 bring s and t to +-32640.
        for (int i = 0; i < 128; ++i) {
            plist_scroll(255, -255);
        }

        // Each coordinate a pair takes: its list, and its s's word (t's the next).
        std::vector<std::pair<int, size_t>> taken;
        const auto take = [&](const ConsolePair& pair) {
            taken.clear();
            for (const StripUvRef& r : pair.strips) {
                const int n = r.strip >= console[1].data() && r.strip < console[1].data() + console[1].size() ? 1 : 0;
                size_t at = static_cast<size_t>(r.strip - console[n].data());
                for (u32 j = 0, runs = static_cast<u32>(console[n][at++]) & 0x3FFFu; j < runs; ++j) {
                    const s16 len = console[n][at++];
                    for (s32 k = 0; k < (len < 0 ? -len : len); ++k, at += 3)
                        taken.emplace_back(n, at + 1);
                }
            }
        };

        // The tree's values against the console's lists, and, when draw is set or a vertex's own sum wrapped for one
        // of the first few times, the tree's draw against the console's lists compiled.
        const auto against = [&](const char* what, int k, bool draw) {
            const sl_ninja_binding* binding = preburst_models_find(tree.root(), 0);
            preburst_models_values values{};
            preburst_models_tree_values(binding, &values);
            const uint32_t nodes[2] = {node_of(binding, tree.model(0)), node_of(binding, tree.model(1))};
            const sl_ninja_uv_offset* o[2] = {nullptr, nullptr};
            uint32_t found[2] = {0, 0};
            for (uint32_t i = 0; i < values.uv_offset_count; ++i)
                for (int n = 0; n < 2; ++n)
                    if (values.uv_offsets[i].node == nodes[n] && values.uv_offsets[i].texture == 0) {
                        o[n] = &values.uv_offsets[i];
                        ++found[n];
                    }
            bool ok = found[0] == 1 && found[1] == 1 && (o[0]->flags & SL_NINJA_UV_UNCLAMP) != 0 &&
                      (o[1]->flags & SL_NINJA_UV_UNCLAMP) == 0;
            bool crossing = false;
            std::vector<s16> expected[2] = {console[0], console[1]};
            for (const auto& [n, at] : taken) {
                if (!ok)
                    break;
                for (int c = 0; c < 2; ++c) {
                    const int32_t sum = loaded[n][at + c] + (c == 0 ? o[n]->s : o[n]->t);
                    expected[n][at + c] = static_cast<s16>(sum);
                    crossing = crossing || sum > 32767 || sum < -32768;
                }
            }
            // Every word as the console's, the clamps of the first list's texture chunk as its scroll cleared them.
            ok = ok && expected[0] == console[0] && expected[1] == console[1];
            if (!ok && bad++ == 0)
                std::printf("game_chunk.cpp: %s %d: the values (%u and %u of texture 0) differ from the console's "
                            "lists\n",
                            what, k, found[0], found[1]);
            if (!ok || !(draw || (crossing && crossings < 4)))
                return;
            consoles.emplace_back();
            Tree& bytes = consoles.back();
            trees.push_back(&bytes);
            bytes.lists = {console_bytes(console[0]), console_bytes(console[1])};
            if (build(bytes, specs, 0x17E1100 + drawn)) {
                uint32_t w = 0;
                before = counts();
                sl_capture* a = capture_of(tree);
                after = counts();
                CHECK(D(calls) == 1);
                CHECK(D(value_draws) == 1);
                CHECK(D(unfollowed_writes) == 0);
                CHECK(D(cpu_vertices) == 0);
                CHECK(D(failures) == 0);
                CHECK(same_but_wraps(a, capture_of(bytes), w));
                CHECK((w != 0) == crossing);
                wrapped += w;
                crossings += crossing ? 1u : 0u;
            }
            ++drawn;
        };

        for (int round = 0; round < 2; ++round) {
            StripBufferPair* pair = new StripBufferPair(tree.root(), 0);
            ConsolePair* model = new ConsolePair({console[0].data(), console[1].data()}, 0);
            CHECK(pair->strip_count == 3 && pair->uv_count == 11);
            CHECK(model->strip_count == 3 && model->uv_count == 11);
            take(*model);
            const int run = round == 0 ? 3000 : 500;
            for (int k = 0; k < run; ++k) {
                // The first step is the pair's, which gives the second list its value.
                if (k != 0 && steps.next() % 16 == 0) {
                    plist_scroll(steps.step(1), steps.step(-1));
                } else {
                    const s16 du = steps.step(1), dv = steps.step(-1);
                    pair->scroll_uvs(du, dv);
                    model->scroll_uvs(du, dv);
                    ++scrolls;
                }
                against("step", k, k % 500 == 499);
            }
            delete pair;
            delete model;
        }

        // A pair over a list whose strip no uv offset moves: counted, and drawn as compiled.
        std::vector<s16> odd_host = host_list(odd.lists[0]);
        const std::vector<s16> odd_loaded = odd_host;
        odd.models[0].polygon_list = odd_host.data();
        const preburst_models_counts mo = model_counts();
        StripBufferPair* unmoved = new StripBufferPair(odd.root(), 0);
        CHECK(unmoved->strip_count == 1);
        unmoved->scroll_uvs(100, 100);
        delete unmoved;
        const preburst_models_counts ma = model_counts();
        CHECK(ma.pair_unfollowed - mo.pair_unfollowed == 1);
        CHECK(ma.pair_lists == mo.pair_lists);
        CHECK(ma.pair_scrolls == mo.pair_scrolls);
        preburst_models_values values{};
        preburst_models_tree_values(preburst_models_find(odd.root(), 0), &values);
        CHECK(values.uv_offset_count == 0);

        CHECK(bad == 0);
        CHECK(crossings != 0);
        CHECK(mo.pair_lists - mb.pair_lists == 4);
        CHECK(mo.pair_unfollowed == mb.pair_unfollowed);
        CHECK(mo.pair_scrolls - mb.pair_scrolls == scrolls);
        CHECK(mo.unresolved_writes == mb.unresolved_writes);
        CHECK(hosts[0] == loaded[0] && hosts[1] == loaded[1] && odd_host == odd_loaded);
        std::printf("preburst_uv_scroll_offset_pair: %u scrolls of 2 pairs and %u of a list, each step's values the "
                    "console's lists; %u draws as the console's bytes, %u of them with %u vertices a whole wrap off; "
                    "a list whose strip no offset moves unfollowed\n",
                    scrolls, plists, drawn, crossings, wrapped);
    }
    return finish("uv_scroll_offset_pair", trees);
}

// GX's swap on a model, as the Gol Dragon's flash draws it (TBoss8Dragon's render: set_tev_swap_channels(3, 3, 3, 3),
// its motion's draw, init_tev_swap): the draw reads stage 0's color and sample alpha in every channel, in a material of
// its own, and the tree drawn again after init_tev_swap reads each channel as itself.
int preburst_check_chunk_swap() {
    if (!start(true))
        return 1;
    scene();
    Tree t;
    if (two_nodes(t, 0x17D000A)) {
        preburst_chunk_counts before = counts();
        set_tev_swap_channels(3, 3, 3, 3);
        draw_chunk_object(t.root());
        init_tev_swap();
        draw_chunk_object(t.root());
        preburst_chunk_counts after = counts();
        CHECK(D(calls) == 2 && D(failures) == 0);
        end_frame();
        sl_capture* c = sl_capture_take();
        CHECK(c != nullptr && c->draw_count >= 2);
        const uint8_t alpha[4] = {3, 3, 3, 3};
        uint32_t swapped = 0, plain = 0;
        for (uint32_t i = 0; c != nullptr && i < c->draw_count; ++i) {
            const sl_combiner_desc& x = c->draws[i].combiner;
            const uint8_t ras = x.stages[0].ras_swap, tex = x.stages[0].tex_swap;
            if (x.stage_count != 0 && ras == 0 && tex == 0)
                plain++;
            else if (x.stage_count != 0 && ras < 4 && tex < 4 && std::memcmp(x.swap[ras], alpha, sizeof alpha) == 0 &&
                     std::memcmp(x.swap[tex], alpha, sizeof alpha) == 0)
                swapped++;
        }
        CHECK(c != nullptr && swapped != 0 && swapped == plain && swapped + plain == c->draw_count);
        sl_capture_destroy(c);
        std::printf("preburst_chunk_swap: %u draws swapped to alpha in every channel, %u after init_tev_swap as "
                    "themselves\n",
                    swapped, plain);
    }
    return finish("chunk_swap", {&t});
}

namespace {

// A tree of the game's code, as debug_cylinder_object's is: host structures in the executable's data, which no load
// binds, the same tree as two_nodes builds, with its words in the host's order.
struct CodeVertices {
    uint32_t head[2];
    float v[4][6];
    uint32_t end;
};
CodeVertices code_vertices_a = {{0x29u | (1u + 4u * 6u) << 16, 4u << 16},
                                {{0, 0, 0, 0, 1, 0}, {1, 0, 0, 0, 1, 0}, {0, 1, 0, 0, 1, 0}, {1, 1, 0, 0, 1, 0}},
                                0xFFu};
CodeVertices code_vertices_b = {{0x29u | (1u + 4u * 6u) << 16, 4u << 16},
                                {{0, 0, 1, 0, 1, 0}, {1, 0, 1, 0, 1, 0}, {0, 1, 1, 0, 1, 0}, {1, 1, 1, 0, 1, 0}},
                                0xFFu};
int16_t code_strips[] = {0x40 | 0x01 << 8, 1 + 1 + 4, 1, 4, 0, 1, 2, 3, 0x00FF, 0};
NJS_CNK_MODEL code_model_a = {&code_vertices_a, code_strips, {0.0f, 0.0f, 0.0f}, 0.0f};
NJS_CNK_MODEL code_model_b = {&code_vertices_b, code_strips, {0.0f, 0.0f, 0.0f}, 0.0f};
NJS_OBJECT code_child = {0x16,    &code_model_b, {0.0f, 0.0f, 3.0f}, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, nullptr,
                         nullptr, 1.0f};
NJS_OBJECT code_root = {0x7,     &code_model_a, {0.0f, 0.0f, 0.0f}, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, &code_child,
                        nullptr, 1.0f};

} // namespace

// A tree of the game's code, which no load binds, is compiled from its host structures at its first draw, once, as the
// same model a load of its console bytes binds, and drawn by the kit from then on; a tree on the host's heap is not
// compiled, and its poisoned models are not read.
int preburst_check_chunk_code_tree() {
    if (!start())
        return 1;
    scene();
    Tree console, heap;
    if (two_nodes(console, 0x17D0010) &&
        build(heap, {{0x7, {0, 0, 0}, -1, Body::square}, {0x16, {0, 0, 3}, 0, Body::square}}, 0x17D0011, false)) {
        const uint64_t gx = preburst_gx_calls();
        const preburst_models_counts mb = model_counts();
        preburst_chunk_counts before = counts();
        draw_chunk_object(&code_root);
        draw_chunk_object(&code_root);
        preburst_chunk_counts after = counts();
        const preburst_models_counts ma = model_counts();
        CHECK(D(trees) == 2);
        CHECK(D(bound_trees) == 2);
        CHECK(D(unbound_trees) == 0);
        CHECK(D(unbound_draws) == 0);
        CHECK(D(calls) == 2);
        CHECK(D(nodes) == 4);
        CHECK(preburst_gx_calls() == gx);
        CHECK(ma.host_tries - mb.host_tries == 1);
        CHECK(ma.host_compiles - mb.host_compiles == 1);
        CHECK(ma.host_failures == mb.host_failures);
        const sl_ninja_binding* code = preburst_models_find(&code_root, 0);
        CHECK(code != nullptr);
        CHECK(code != nullptr && sl_ninja_model_key(code->model) == sl_ninja_model_key(console.compiled));
        // A walk the game begins at the child draws the tree's node.
        CHECK(preburst_models_find(&code_child, 0) == code);
        CHECK(preburst_models_owner(code) != preburst_models_owner(preburst_models_find(console.root(), 0)));

        before = counts();
        draw_chunk_object(heap.root());
        draw_chunk_object(heap.root());
        after = counts();
        const preburst_models_counts mh = model_counts();
        CHECK(D(unbound_trees) == 2);
        CHECK(D(calls) == 0);
        CHECK(mh.host_tries - ma.host_tries == 1);
        CHECK(mh.host_compiles == ma.host_compiles);
        CHECK(mh.host_failures == ma.host_failures);
        CHECK(preburst_gx_calls() == gx);
        CHECK(end_frame() != 0);
        std::printf("preburst_chunk_code_tree: a tree of the executable's data compiled at its first draw, %" PRIu64
                    " compile for 2 draws of %" PRIu64 " kit calls; a tree on the heap left unbound\n",
                    ma.host_compiles - mb.host_compiles, uint64_t{2});
    }
    return finish("chunk_code_tree", {&console, &heap});
}
