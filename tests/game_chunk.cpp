// SPDX-License-Identifier: GPL-3.0-or-later
// The chunk draws' seam (seam/chunk.cpp, step 17d) on the null sink, through the game's own entry point,
// draw_chunk_object, its walk and its leaf. Each fixture is a small tree built twice: in the console's layout and byte
// order, which the Ninja kit compiles as the importer does (SL_NINJA_COMPILE_ALL_NODES), and as the game's host
// structures, NJS_OBJECTs whose models are poisoned bytes, bound to the compile by preburst_models_bind_compiled as a
// load binds a file's. A draw that read a model's bytes would read the poison. Each check runs in a process of its own,
// as the seams' state lives for the program: chunk_one_call_per_tree, chunk_hidden_node, chunk_nested_draw,
// chunk_ids_stable and chunk_no_cpu_vertices (preburst_chunk_*).
#include "types.h"
#include "pso/render/ChunkMaterialState.h"
#include "pso/render/ChunkModelDraw.h"
#include "pso/render/GinjaView.h"
#include "pso/render/RenderSbssGlobals.h"
#include "pso/system/MatrixStack.h"
#include "pso/system/NinjaTypes.h"
#include <dolphin/mtx.h>

#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/dev/render.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/render.h>
#include <sonar/render/frame.h>
#include <sonar/sonar.h>

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <initializer_list>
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
void polygons_end(Image& im) {
    im.u16(0x00FF);
    im.align();
}

// --- The fixtures -------------------------------------------------------------------------------------------------

// What a node's model holds: a square, unlit; or the two halves of a triangle whose vertices two nodes weigh.
enum class Body { none, square, weights_root, weights_child };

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
    sl_ninja_model* compiled = nullptr;
    bool bound = false;

    NJS_OBJECT* root() { return &objects[0]; }
    void* model(size_t i) { return objects[i].model; }
};

// Builds and compiles the tree of specs (each node's parent before it), and binds it under the static walk at its
// host root with the unit hash, unless bind is false.
bool build(Tree& t, std::initializer_list<Spec> list, uint64_t hash, bool bind = true) {
    const std::vector<Spec> specs(list);
    const size_t n = specs.size();
    Image im;
    t.console_objects.assign(n, 0);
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
        if (body == Body::square)
            vertices_29(im, {{0, 0, z}, {1, 0, z}, {0, 1, z}, {1, 1, z}});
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
        }
        im.set32(m, v);
        im.set32(m + 4, p);
        im.set32(t.console_objects[i] + 4, m);
    }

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
    if (sl_ninja_compile_chunk(&source, t.console_objects[0], SL_NINJA_COMPILE_ALL_NODES, &t.compiled) != SL_OK) {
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
    t.bound = preburst_models_bind_compiled(t.root(), 0, t.compiled, bound.data(), static_cast<uint32_t>(bound.size()),
                                            hash) != 0;
    CHECK(t.bound);
    return t.bound;
}

// --- The frame ----------------------------------------------------------------------------------------------------

// A 640 x 480 frame on the null sink.
bool start() {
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
    desc.flags = SL_RENDER_HASH_FRAMES;
    return sl_render_init(&desc) == SL_OK;
}

int finish(const char* name, std::initializer_list<Tree*> trees) {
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
