// SPDX-License-Identifier: GPL-3.0-or-later
// The Ginja draws' seam (seam/chunk.cpp, step 17e) on the null sink, through the game's own entry points,
// draw_ginja_object and draw_ginja_model, their walks, Ginja's model queue and draw_ginja_model_lists. Each fixture is
// a small tree or model built twice: in the console's layout and byte order (big-endian parameters, records and
// 32-byte display lists), which the Ninja kit compiles as the importer does (SL_NINJA_COMPILE_ALL_NODES), and as the
// game's host structures, NJS_OBJECTs whose Ginja models are poisoned bytes, bound to the compile by
// preburst_models_bind_compiled as a load binds a file's. A draw that read a model's bytes would read the poison. Each
// check runs in a process of its own, as the seams' state lives for the program: ginja_queue_one_call,
// ginja_texture_matrix4, ginja_post_stages, ginja_lists_mask, ginja_ids_stable, ginja_lights_fog, ginja_radar_view
// ginja_written_values and ginja_swap (preburst_ginja_*).
#include "types.h"
#include "pso/camera/RadarMapViewState.h"
#include "pso/camera/TCameraCtrl.h"
#include "ginja/AngleLookup.h"
#include "ginja/ChunkMaterialState.h"
#include "ginja/ChunkModelDraw.h"
#include "ginja/GinjaMaterial.h"
#include "ginja/GinjaMaterialState.h"
#include "pso/render/GinjaMaterialTextureSlot.h"
#include "ginja/GinjaModel.h"
#include "pso/render/GinjaUvScroll.h"
#include "pso/render/ScrolledStripCount.h"
#include "pso/system/scene/UvScrollBuffer.h"
#include "ginja/GinjaView.h"
#include "ginja/RenderSbssGlobals.h"
#include "pso/render/render_util.h"
#include "pso/render/psoLoadTexture.h"
#include "pso/render/TTextureWave.h"
#include "pso/system/scene/OfflineGameScene.h"
#include "ginja/SceneFog.h"
#include "ginja/gjLight.h"
#include "ginja/gjSystem.h"
#include "pso/render/model_render_state.h"
#include "ginja/MatrixStack.h"
#include "pso/system/NinjaTypes.h"
#include "pso/ui/hud/TRaderMapCore.h"
#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/dev/render.h>
#include <sonar/dev/render_capture.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/render.h>
#include <sonar/render/combiner.h>
#include <sonar/render/frame.h>
#include <sonar/sonar.h>

#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <new>
#include <initializer_list>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_ginja.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

bool near(float a, float b) { return a - b < 1e-5f && b - a < 1e-5f; }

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
    void pad32() {
        while (at() % 32)
            b.push_back(0);
    }
    void set32(uint32_t address, uint32_t x) {
        uint8_t* p = b.data() + (address - base);
        for (int i = 0; i < 4; ++i)
            p[i] = static_cast<uint8_t>(x >> (24 - 8 * i));
    }
};

// Parameter kinds, as ginja_parameter_handlers numbers them, and the words the fixtures set (kits/ninja's
// tests/ginja_test.cpp names each): positions and normals of F32, direct; one unlit channel, no generator and one
// stage; one generator and one stage; or one lit channel, no generator and one stage; PASSCLR of the channel's color,
// the material register's unlit, and lit by the ambient and the lights; MODULATE of map 0 at coordinates 0;
// texture 0 on map 0; SRCALPHA onto ONE; and the generator of coordinates 0, GX_TG_MTX2x4 of the normal through
// GX_TEXMTX4.
constexpr uint32_t k_format = 0, k_descriptor = 1, k_counts = 2, k_blend = 4, k_material = 5, k_texture = 8,
                   k_stage = 9, k_texgen = 10;
constexpr uint32_t pos_f32 = 0x11400, nrm_f32 = 0x20400;
constexpr uint32_t direct_pos = 0x4, direct_nrm = 0x10;
constexpr uint32_t untextured_counts = 0x10101, textured_counts = 0x10111, lit_counts = 0x10001;
constexpr uint32_t pass_colour = 0x884, modulate = 0x004, texture0 = 0x50000, blend_add = 0x6100;
constexpr uint32_t normal_through_matrix4 = 0x1014;
// Coordinates 0 of S16 with 8 fraction bits, read by an 8-bit index, through GX_IDENTITY.
constexpr uint32_t tex0_s16_8 = 0x51308, index8_tex0 = 0x800, texcoord0 = 0x104A;

struct GinjaParam {
    uint32_t kind, value;
};
struct Rec {
    uint32_t params = 0, count = 0, list = 0, size = 0;
};

// Parameters in the console's layout: the kind's byte, then the word at 4.
void params(Image& im, Rec& r, std::initializer_list<GinjaParam> ps) {
    im.align();
    r.params = im.at();
    r.count = static_cast<uint32_t>(ps.size());
    for (const GinjaParam& q : ps) {
        im.b.push_back(static_cast<uint8_t>(q.kind));
        im.b.insert(im.b.end(), 3, 0);
        im.u32(q.value);
    }
}

// A display list of one triangle at z = -5, with the normal (1, 0, 0) at each vertex when normals: at a 32-byte
// boundary, padded with NOPs to a multiple of 32 bytes.
void triangle(Image& im, Rec& r, bool normals) {
    im.pad32();
    r.list = im.at();
    im.b.push_back(static_cast<uint8_t>(GX_TRIANGLES));
    im.u16(3);
    const float points[3][3] = {{0, 0, -5}, {1, 0, -5}, {0, 1, -5}};
    for (const auto& p : points) {
        im.f32(p[0]), im.f32(p[1]), im.f32(p[2]);
        if (normals)
            im.f32(1), im.f32(0), im.f32(0);
    }
    im.pad32();
    r.size = im.at() - r.list;
}

// A display list of one triangle at z = -5 whose coordinates 0 are entries 0, 1 and 2 of their array.
void indexed_triangle(Image& im, Rec& r) {
    im.pad32();
    r.list = im.at();
    im.b.push_back(static_cast<uint8_t>(GX_TRIANGLES));
    im.u16(3);
    const float points[3][3] = {{0, 0, -5}, {1, 0, -5}, {0, 1, -5}};
    for (uint8_t k = 0; k < 3; ++k) {
        im.f32(points[k][0]), im.f32(points[k][1]), im.f32(points[k][2]);
        im.b.push_back(k);
    }
    im.pad32();
    r.size = im.at() - r.list;
}

uint32_t records(Image& im, const std::vector<Rec>& rs) {
    if (rs.empty())
        return 0;
    im.align();
    const uint32_t a = im.at();
    for (const Rec& r : rs) {
        im.u32(r.params);
        im.u32(r.count);
        im.u32(r.list);
        im.u32(r.size);
    }
    return a;
}

// What a node's model draws: an unlit triangle; a textured triangle whose coordinates are its normal through texture
// matrix 4; an unlit triangle in the primary list and a blended one in the secondary; or a lit triangle with normals,
// its ambient and material colors from the registers; or a textured triangle whose coordinates are its corners', 256 a
// texture, in an array of 16-bit pairs its list reads by index.
enum class Body { none, plain, environment, two_lists, lit, indexed };

// An indexed model's bytes as the game's writes leave them on the console: the word of its record's texture
// parameter (0 is texture 0, clamped both ways) and the sum of the steps on its array's coordinates.
struct Written {
    uint32_t texture = 0;
    int16_t s = 0, t = 0;
};

// A Ginja model's header: its vertex arrays (none where the lists' attributes are direct), its records and their
// counts.
uint32_t ginja_model(Image& im, Body body, const Written& written = {}) {
    std::vector<Rec> primary, secondary;
    Rec r;
    uint32_t arrays = 0;
    if (body == Body::indexed) {
        im.align();
        const uint32_t uvs = im.at();
        const int32_t corners[3][2] = {{0, 0}, {256, 0}, {0, 256}};
        for (const auto& c : corners) {
            im.u16(static_cast<uint16_t>(c[0] + written.s));
            im.u16(static_cast<uint16_t>(c[1] + written.t));
        }
        // The arrays' list: attribute 5 (coordinates 0), 4 bytes an entry, 3 entries; ended by 0xFF.
        im.align();
        arrays = im.at();
        im.b.push_back(5);
        im.b.push_back(4);
        im.u16(3);
        im.u32(0);
        im.u32(uvs);
        im.u32(12);
        im.b.push_back(0xFF);
        im.b.insert(im.b.end(), 15, 0);
        params(im, r,
               {{k_descriptor, direct_pos | index8_tex0},
                {k_format, pos_f32},
                {k_format, tex0_s16_8},
                {k_counts, textured_counts},
                {k_texture, written.texture},
                {k_stage, modulate},
                {k_texgen, texcoord0}});
        indexed_triangle(im, r);
        primary.push_back(r);
    } else if (body == Body::environment) {
        params(im, r,
               {{k_descriptor, direct_pos | direct_nrm},
                {k_format, pos_f32},
                {k_format, nrm_f32},
                {k_counts, textured_counts},
                {k_texture, texture0},
                {k_stage, modulate},
                {k_texgen, normal_through_matrix4}});
        triangle(im, r, true);
        primary.push_back(r);
    } else if (body == Body::lit) {
        params(im, r,
               {{k_descriptor, direct_pos | direct_nrm},
                {k_format, pos_f32},
                {k_format, nrm_f32},
                {k_counts, lit_counts},
                {k_stage, pass_colour},
                {k_material, 0x804020FFu}});
        triangle(im, r, true);
        primary.push_back(r);
    } else {
        params(im, r,
               {{k_descriptor, direct_pos},
                {k_format, pos_f32},
                {k_counts, untextured_counts},
                {k_stage, pass_colour},
                {k_material, 0x804020FFu}});
        triangle(im, r, false);
        primary.push_back(r);
        if (body == Body::two_lists) {
            Rec s;
            params(im, s,
                   {{k_descriptor, direct_pos},
                    {k_format, pos_f32},
                    {k_counts, untextured_counts},
                    {k_stage, pass_colour},
                    {k_material, 0x20FF40FFu},
                    {k_blend, blend_add}});
            triangle(im, s, false);
            secondary.push_back(s);
        }
    }
    const uint32_t p = records(im, primary), s = records(im, secondary);
    im.align();
    const uint32_t m = im.at();
    im.u32(arrays);
    im.u32(0);
    im.u32(p);
    im.u32(s);
    im.u16(static_cast<uint32_t>(primary.size()));
    im.u16(static_cast<uint32_t>(secondary.size()));
    return m;
}

// --- The fixtures -------------------------------------------------------------------------------------------------

struct P {
    float x, y, z;
};

struct Spec {
    uint32_t flags; // evalflags
    P pos;
    P scl;
    int32_t parent; // -1 for the root
    Body body;
};

constexpr uint8_t poison = 0xA5;

// A tree as the console lays it out, compiled, and as the game's host structures, bound; or one model alone.
struct Tree {
    std::vector<NJS_OBJECT> objects; // the walk's nodes: never resized once built
    std::vector<GinjaModel> models;  // poisoned: nothing may read them
    std::vector<uint32_t> console_objects;
    sl_ninja_model* compiled = nullptr;
    bool bound = false;
    uint32_t walk = 0; // the binding's walk: 0, the static walk, or SL_NINJA_COMPILE_MODEL

    const void* key() { return walk == SL_NINJA_COMPILE_MODEL ? static_cast<const void*>(&models[0]) : &objects[0]; }
    NJS_OBJECT* root() { return &objects[0]; }
    void* model(size_t i) { return &models[i]; }
};

bool compile(Tree& t, Image& im, uint32_t address, uint32_t flags) {
    sl_ninja_buffer buffer{im.b.data(), im.b.size(), im.base};
    sl_ninja_source source{};
    source.memory = sl_ninja_buffer_memory;
    source.user = &buffer;
    if (sl_ninja_compile_ginja(&source, address, flags, &t.compiled) != SL_OK) {
        CHECK(!"the Ginja model compiles");
        return false;
    }
    return true;
}

// Builds and compiles the tree of specs (each node's parent before it), and binds it under the static walk at its
// host root with the unit hash, unless bind is false; node i's indexed model is laid out as written[i] says.
bool build(Tree& t, std::initializer_list<Spec> list, uint64_t hash, bool bind = true,
           const std::vector<Written>& written = {}) {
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
        im.f32(s.scl.x), im.f32(s.scl.y), im.f32(s.scl.z);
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
    for (size_t i = 0; i < n; ++i)
        if (specs[i].body != Body::none)
            im.set32(t.console_objects[i] + 4,
                     ginja_model(im, specs[i].body, i < written.size() ? written[i] : Written{}));

    // The game's structures: the same tree, its models' bytes poisoned.
    t.objects.assign(n, NJS_OBJECT{});
    t.models.assign(n, GinjaModel{});
    std::memset(static_cast<void*>(t.models.data()), poison, n * sizeof(GinjaModel));
    for (size_t i = 0; i < n; ++i) {
        NJS_OBJECT& o = t.objects[i];
        o.evalflags = specs[i].flags;
        o.model = specs[i].body != Body::none ? &t.models[i] : nullptr;
        o.pos[0] = specs[i].pos.x, o.pos[1] = specs[i].pos.y, o.pos[2] = specs[i].pos.z;
        o.ang[0] = o.ang[1] = o.ang[2] = 0;
        o.scl[0] = specs[i].scl.x, o.scl[1] = specs[i].scl.y, o.scl[2] = specs[i].scl.z;
        o.child = child[i] >= 0 ? &t.objects[child[i]] : nullptr;
        o.sibling = sibling[i] >= 0 ? &t.objects[sibling[i]] : nullptr;
        o.quat_w = 1.0f;
    }

    if (!compile(t, im, t.console_objects[0], SL_NINJA_COMPILE_ALL_NODES))
        return false;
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

// Builds and compiles one model alone (SL_NINJA_COMPILE_MODEL), as draw_ginja_model draws one, and binds it at its
// host model with the unit hash.
bool build_model(Tree& t, Body body, uint64_t hash) {
    Image im;
    const uint32_t m = ginja_model(im, body);
    t.walk = SL_NINJA_COMPILE_MODEL;
    t.models.assign(1, GinjaModel{});
    std::memset(static_cast<void*>(t.models.data()), poison, sizeof(GinjaModel));
    if (!compile(t, im, m, SL_NINJA_COMPILE_MODEL))
        return false;
    const sl_ninja_binding_node node{reinterpret_cast<uintptr_t>(t.model(0)), 0, 0};
    t.bound = preburst_models_bind_compiled(t.model(0), SL_NINJA_COMPILE_MODEL, t.compiled, &node, 1, hash) != 0;
    CHECK(t.bound);
    return t.bound;
}

// --- The frame ----------------------------------------------------------------------------------------------------

// A 640 x 480 frame on the null sink, its frames captured with capture.
bool start(bool capture = false) {
    sl_init_desc init{};
    init.struct_size = sizeof init;
    init.app_name = "preburst_ginja";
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
    if (sl_render_init(&desc) != SL_OK)
        return false;
    set_ginja_draw_list_mask(1);
    return true;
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
uint64_t id_of(Tree& t, uint32_t n) {
    return sl_id_make(preburst_models_owner(preburst_models_find(t.key(), t.walk)), n);
}

#define D(field) (after.field - before.field)

// A root and its eleven children, moved along x, each with a triangle: twelve nodes, more than Ginja's queue holds.
bool twelve_nodes(Tree& t, uint64_t hash, bool bind = true) {
    const P one = {1, 1, 1};
    return build(t,
                 {{0x7, {0, 0, 0}, one, -1, Body::plain},
                  {0x16, {1, 0, 0}, one, 0, Body::plain},
                  {0x16, {2, 0, 0}, one, 0, Body::plain},
                  {0x16, {3, 0, 0}, one, 0, Body::plain},
                  {0x16, {4, 0, 0}, one, 0, Body::plain},
                  {0x16, {5, 0, 0}, one, 0, Body::plain},
                  {0x16, {6, 0, 0}, one, 0, Body::plain},
                  {0x16, {7, 0, 0}, one, 0, Body::plain},
                  {0x16, {8, 0, 0}, one, 0, Body::plain},
                  {0x16, {9, 0, 0}, one, 0, Body::plain},
                  {0x16, {10, 0, 0}, one, 0, Body::plain},
                  {0x16, {11, 0, 0}, one, 0, Body::plain}},
                 hash, bind);
}

bool two_nodes(Tree& t, uint64_t hash) {
    const P one = {1, 1, 1};
    return build(t, {{0x7, {0, 0, 0}, one, -1, Body::plain}, {0x16, {0, 0, 3}, one, 0, Body::plain}}, hash);
}

// Textures the game loaded: 4 x 4 texels of RGBA8, the first white and the second not, so that a draw's capture tells
// them apart, in a list of count (one, or two), the current render context's.
struct GameTexture {
    u32 pixels[2][16];
    GinjaSurfaceState surface[2]{};
    GinjaTextureState state[2]{};
    NJS_TEXNAME name[2]{};
    NJS_TEXLIST list{};
    GinjaSceneState context{};
    GinjaSceneState* saved = nullptr;

    explicit GameTexture(u32 count = 1) {
        for (u32 i = 0; i < 2; ++i) {
            for (u32& p : pixels[i])
                p = i == 0 ? 0xFFFFFFFFu : 0xFF8040FFu;
            surface[i].id = 1 + i;
            surface[i].header.format = GX_TF_RGBA8;
            surface[i].header.width = 4;
            surface[i].header.height = 4;
            surface[i].header.size = sizeof pixels[i];
            surface[i].header.pixels = pixels[i];
            surface[i].ref_count = 1;
            state[i].surface = &surface[i];
            state[i].ref_count = 1;
            name[i].texture = &state[i];
        }
        list.textures = name;
        list.nbTexture = count;
        context.textures = &list;
        saved = current_render_context;
        current_render_context = &context;
    }
    ~GameTexture() { current_render_context = saved; }
    GameTexture(const GameTexture&) = delete;
    GameTexture& operator=(const GameTexture&) = delete;
};

// Each vertex of draw i of the capture has coordinates 0 of (s, t).
bool coordinates(const sl_capture* c, uint32_t i, float s, float t) {
    uint32_t seen = 0;
    for (uint32_t k = 0; k < c->triangle_count; ++k) {
        const sl_capture_triangle& tri = c->triangles[k];
        if (tri.draw != i)
            continue;
        for (const sl_capture_vertex& v : tri.v) {
            ++seen;
            if (!near(v.texcoord[0][0], s) || !near(v.texcoord[0][1], t)) {
                std::printf("game_ginja.cpp: draw %u's coordinates are (%g, %g), not (%g, %g)\n", i, v.texcoord[0][0],
                            v.texcoord[0][1], s, t);
                return false;
            }
        }
    }
    return seen != 0;
}

// The capture of a frame of the tree at root drawn alone.
sl_capture* capture_of(Tree& t) {
    draw_ginja_object(t.root());
    end_frame();
    return sl_capture_take();
}

// Whether two captures draw the same triangles with the same textures, samplers and coordinates; destroys them.
// quiet: a difference is expected, and not printed.
bool same_capture(sl_capture* a, sl_capture* b, bool quiet = false) {
    sl_capture_tolerance tolerance{1e-5f, 1e-5f, 0, 1e-6f, 0};
    sl_capture_difference d{};
    const bool same =
        a != nullptr && b != nullptr && a->triangle_count != 0 && sl_capture_compare(a, b, &tolerance, &d) != 0;
    if (!same && !quiet && a != nullptr && b != nullptr)
        std::printf("game_ginja.cpp: the captures differ at triangle %u vertex %u, field %d\n", d.triangle, d.vertex,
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

bool rows_are(const float (*m)[4], std::initializer_list<std::initializer_list<float>> rows) {
    int i = 0;
    for (const auto& row : rows) {
        int j = 0;
        for (const float x : row)
            if (!near(m[i][j++], x))
                return false;
        ++i;
    }
    return true;
}

} // namespace

// A tree through Ginja's queue is one kit call with a matrix a node, however many nodes it has: the queue draws nothing
// at ten, its flush hands the last two to the draw. A tree nothing bound draws nothing, its leaves counted, without
// reading its models.
int preburst_check_ginja_queue_one_call() {
    if (!start())
        return 1;
    scene();
    Tree t, unbound;
    if (twelve_nodes(t, 0x17E0001) && twelve_nodes(unbound, 0x17E0002, false)) {
        preburst_chunk_counts before = counts();
        draw_ginja_object(t.root());
        preburst_chunk_counts after = counts();
        CHECK(D(ginja_trees) == 1);
        CHECK(D(ginja_bound_trees) == 1);
        CHECK(D(ginja_leaves) == 12);
        CHECK(D(ginja_queued) == 12);
        CHECK(D(ginja_nodes) == 12);
        CHECK(D(ginja_flushes) == 1);
        CHECK(D(ginja_calls) == 1);
        CHECK(D(ginja_sections) == 12);
        CHECK(D(ginja_hidden_nodes) == 0);
        CHECK(D(ginja_unbound_draws) == 0);
        CHECK(D(ginja_failures) == 0);
        CHECK(D(ginja_no_view) == 0);
        CHECK(end_frame() == 12);
        CHECK(frame_ids().size() == 1);
        std::printf("preburst_ginja_queue_one_call: 12 nodes through the queue, %" PRIu64 " call, %" PRIu64
                    " sections\n",
                    D(ginja_calls), D(ginja_sections));

        before = counts();
        draw_ginja_object(unbound.root());
        after = counts();
        CHECK(D(ginja_trees) == 1);
        CHECK(D(ginja_unbound_trees) == 1);
        CHECK(D(ginja_unbound_draws) == 12);
        CHECK(D(ginja_calls) == 0);
        CHECK(D(ginja_nodes) == 0);
        CHECK(end_frame() == 0);
    }
    return finish("ginja_queue_one_call", {&t, &unbound});
}

// Texture matrix 4: with model_render_flags & 0x100000 each node's normal is drawn through its own environment matrix
// (Trans(0.5, 0.5, 1) Scale(-0.5, -0.5, 0) of its matrix's inverse transpose), and GX's matrix 4 is left the last
// node's, as queue_model_draw_matrix leaves it; without it, through the matrix 4 the game loaded, as its load hands it
// to the draws' seam (preburst_draw_texture_matrix).
int preburst_check_ginja_texture_matrix4() {
    if (!start(true))
        return 1;
    scene();
    GameTexture texture;
    Tree t;
    // The root under the identity, its child scaled 2 along x.
    if (build(t,
              {{0x7, {0, 0, 0}, {1, 1, 1}, -1, Body::environment}, {0x13, {0, 0, 0}, {2, 1, 1}, 0, Body::environment}},
              0x17E0003)) {
        PSMTXIdentity(*current_matrix);
        model_render_flags = 0x100000;
        preburst_chunk_counts before = counts();
        draw_ginja_object(t.root());
        preburst_chunk_counts after = counts();
        CHECK(D(ginja_calls) == 1);
        CHECK(D(ginja_sections) == 2);
        CHECK(D(ginja_missing_textures) == 0);
        const float (*kept)[3][4] = preburst_draw_texture_matrices(nullptr);
        CHECK(rows_are(kept[4], {{-0.25f, 0, 0, 0.5f}, {0, -0.5f, 0, 0.5f}, {0, 0, 0, 1}}));
        CHECK(end_frame() == 2);
        sl_capture* c = sl_capture_take();
        CHECK(c != nullptr);
        if (c != nullptr) {
            CHECK(c->draw_count == 2);
            CHECK(coordinates(c, 0, 0.0f, 0.5f));  // the normal (1, 0, 0) under the identity
            CHECK(coordinates(c, 1, 0.25f, 0.5f)); // under a scale of 2: its inverse transpose halves it
            sl_capture_destroy(c);
        }

        // The game's matrix 4: a translation of 0.25 along s, loaded as 2 x 4, which keeps row 2.
        model_render_flags = 0;
        float m[3][4] = {{1, 0, 0, 0.25f}, {0, 1, 0, 0}, {9, 9, 9, 9}};
        preburst_draw_texture_matrix(GX_TEXMTX4, m, GX_MTX2x4);
        before = counts();
        draw_ginja_object(t.root());
        after = counts();
        CHECK(D(ginja_calls) == 1);
        CHECK(D(ginja_sections) == 2);
        CHECK(D(ginja_texture_matrix_ignored) == 0);
        CHECK(rows_are(kept[4], {{1, 0, 0, 0.25f}, {0, 1, 0, 0}, {0, 0, 0, 1}}));
        CHECK(end_frame() == 2);
        c = sl_capture_take();
        CHECK(c != nullptr);
        if (c != nullptr) {
            CHECK(c->draw_count == 2);
            CHECK(coordinates(c, 0, 1.25f, 0.0f));
            CHECK(coordinates(c, 1, 1.25f, 0.0f));
            sl_capture_destroy(c);
        }
        std::printf("preburst_ginja_texture_matrix4: matrix 4 the node's environment matrix with 0x100000, the "
                    "game's without\n");
    }
    return finish("ginja_texture_matrix4", {&t});
}

// GX's TEV the game set on the TEV seams, as the receivers and the refractions set it: under the render flag 0x80000
// with the post counts at 1 and 1, each record draws one stage and one generator more, the stage DECAL of map 1's
// texture by coordinates 1 and the generator the positions through texture matrix 0, as the game's load set it; with
// no stage set, the records alone, counted so; with the counts at 0 again, as apply_single_screen_state sets them, the
// records alone, not counted. With an indirect stage and stage 1's use of it, as setup_indirect_tev_ordinary sets them,
// the added stage's coordinates are offset by its lookup of map 5, until GXSetTevDirect's.
alignas(32) uint8_t ginja_lookup[64 * 64];

int preburst_check_ginja_post_stages() {
    if (!start(true))
        return 1;
    scene();
    GameTexture texture;
    Tree t;
    // Map 1's texture: 4 x 4 texels of IA4, the shadow map's format. GX lays IA4 in tiles of 8 x 4 texels, a byte
    // each, so a 4 x 4 texture is one tile, 32 bytes.
    static uint8_t shadow[32];
    std::memset(shadow, 0x8F, sizeof shadow);
    if (build(t, {{0x17, {0, 0, 0}, {1, 1, 1}, -1, Body::environment}}, 0x17E000A)) {
        PSMTXIdentity(*current_matrix);
        preburst_draw_texture(1, shadow, 4, 4, GX_TF_IA4, GX_CLAMP, GX_CLAMP, 0, -1);
        float m[3][4] = {{1, 0, 0, 0.5f}, {0, 1, 0, 0.25f}, {0, 0, 0, 1}};
        preburst_draw_texture_matrix(GX_TEXMTX0, m, GX_MTX3x4);
        model_render_flags = 0x80000;
        set_ginja_post_tev_stage_count(1);
        set_ginja_post_texgen_count(1);

        // Counts and no stage set: the record alone.
        preburst_chunk_counts before = counts();
        draw_ginja_object(t.root());
        preburst_chunk_counts after = counts();
        CHECK(D(ginja_calls) == 1);
        CHECK(D(ginja_sections) == 1);
        CHECK(D(ginja_extra_stages) == 1);
        CHECK(D(ginja_extra_drawn) == 0);
        CHECK(end_frame() == 1);
        sl_capture* c = sl_capture_take();
        CHECK(c != nullptr && c->draw_count == 1 && c->draws[0].combiner.stage_count == 1);
        sl_capture_destroy(c);

        // The receiver's stage and generator set: one stage more, sampling map 1 by the positions through matrix 0.
        preburst_draw_tev_stage(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP1, GX_COLOR0A0, GX_DECAL);
        preburst_draw_texgen(GX_TEXCOORD1, GX_TG_MTX3x4, GX_TG_POS, GX_TEXMTX0);
        before = counts();
        draw_ginja_object(t.root());
        after = counts();
        CHECK(D(ginja_calls) == 1);
        CHECK(D(ginja_extra_stages) == 0);
        CHECK(D(ginja_extra_drawn) == 1);
        CHECK(D(ginja_failures) == 0);
        CHECK(end_frame() == 1);
        c = sl_capture_take();
        CHECK(c != nullptr);
        if (c != nullptr) {
            CHECK(c->draw_count == 1);
            if (c->draw_count == 1) {
                const sl_capture_draw& d = c->draws[0];
                CHECK(d.combiner.stage_count == 2);
                CHECK(d.texture_count >= 2);
                CHECK(d.combiner.indirect_count == 0);
            }
            // The triangle's corners (0, 0), (1, 0) and (0, 1) moved by (0.5, 0.25).
            uint32_t seen = 0;
            for (uint32_t k = 0; k < c->triangle_count; ++k) {
                const sl_capture_triangle& tri = c->triangles[k];
                const float corners[3][2] = {{0.5f, 0.25f}, {1.5f, 0.25f}, {0.5f, 1.25f}};
                for (uint32_t v = 0; v < tri.vertex_count; ++v, ++seen)
                    if (!near(tri.v[v].texcoord[1][0], corners[v][0]) ||
                        !near(tri.v[v].texcoord[1][1], corners[v][1])) {
                        std::printf("game_ginja.cpp: vertex %u's coordinates 1 are (%g, %g), not (%g, %g)\n", v,
                                    tri.v[v].texcoord[1][0], tri.v[v].texcoord[1][1], corners[v][0], corners[v][1]);
                        ++failures;
                    }
            }
            CHECK(seen == 3);
            sl_capture_destroy(c);
        }

        // The refraction's lookup: stage 1's coordinates offset by map 5's texels through matrix 0.
        preburst_draw_indirect_stages(1);
        preburst_draw_indirect(GX_INDTEXSTAGE0, GX_TEXCOORD0, GX_TEXMAP5, GX_ITS_1, GX_ITS_1);
        preburst_draw_tev_indirect(GX_TEVSTAGE1, GX_INDTEXSTAGE0, GX_ITF_8, GX_ITB_NONE, GX_ITM_0, GX_ITW_OFF,
                                   GX_ITW_OFF, GX_FALSE, GX_FALSE, GX_ITBA_OFF);
        const float half[2][3] = {{0.5f, 0, 0}, {0, 0.5f, 0}};
        preburst_draw_indirect_matrix(GX_ITM_0, half, -2);
        preburst_draw_texture(GX_TEXMAP5, ginja_lookup, 64, 64, GX_TF_I8, GX_REPEAT, GX_REPEAT, 0, -1);
        before = counts();
        draw_ginja_object(t.root());
        after = counts();
        CHECK(D(ginja_extra_drawn) == 1);
        CHECK(D(ginja_missing_textures) == 0);
        CHECK(end_frame() == 1);
        c = sl_capture_take();
        CHECK(c != nullptr && c->draw_count == 1);
        if (c != nullptr && c->draw_count == 1) {
            const sl_combiner_desc& cd = c->draws[0].combiner;
            CHECK(cd.stage_count == 2 && cd.indirect_count == 1);
            CHECK(cd.indirect_count == 1 && cd.stages[1].indirect.matrix == SL_ITM_0 &&
                  cd.stages[0].indirect.matrix == SL_ITM_OFF);
            CHECK(c->draws[0].params.ind_scale_exp[0] == -2);
        }
        sl_capture_destroy(c);

        // GXSetTevDirect's and no indirect stage: no lookup.
        preburst_draw_tev_direct(GX_TEVSTAGE1);
        preburst_draw_indirect_stages(0);
        draw_ginja_object(t.root());
        CHECK(end_frame() == 1);
        c = sl_capture_take();
        CHECK(c != nullptr && c->draw_count == 1 && c->draws[0].combiner.indirect_count == 0);
        sl_capture_destroy(c);

        // The counts at 0 and the flag off, as apply_single_screen_state sets them: the record alone again, the stage
        // still set as GX holds it.
        model_render_flags = 0;
        set_ginja_post_tev_stage_count(0);
        set_ginja_post_texgen_count(0);
        before = counts();
        draw_ginja_object(t.root());
        after = counts();
        CHECK(D(ginja_extra_stages) == 0);
        CHECK(D(ginja_extra_drawn) == 0);
        CHECK(end_frame() == 1);
        c = sl_capture_take();
        CHECK(c != nullptr && c->draw_count == 1 && c->draws[0].combiner.stage_count == 1);
        sl_capture_destroy(c);
        std::printf("preburst_ginja_post_stages: GX's stages and lookup drawn with the records, and alone without\n");
    }
    return finish("ginja_post_stages", {&t});
}

// The lists set_ginja_draw_list_mask sets, through draw_ginja_model: none draws nothing and makes no call; 1 runs the
// primary list and then the secondary, as draw_ginja_model_lists does; 2 the secondary alone; 3 both. The records are
// untextured, which no pass leaves out.
int preburst_check_ginja_lists_mask() {
    if (!start())
        return 1;
    scene();
    Tree t;
    if (build_model(t, Body::two_lists, 0x17E0004)) {
        struct Row {
            int32_t mask;
            uint64_t calls, no_lists, sections, passed_over;
        };
        const Row rows[] = {
            {0, 0, 1, 0, 0},
            {1, 1, 0, 2, 0},
            {2, 1, 0, 1, 0},
            {3, 1, 0, 2, 0},
        };
        for (const Row& r : rows) {
            set_ginja_draw_list_mask(r.mask);
            const preburst_chunk_counts before = counts();
            draw_ginja_model(t.model(0));
            const preburst_chunk_counts after = counts();
            CHECK(D(ginja_trees) == 1);
            CHECK(D(ginja_bound_trees) == 1);
            CHECK(D(ginja_nodes) == 1);
            CHECK(D(ginja_calls) == r.calls);
            CHECK(D(ginja_no_lists) == r.no_lists);
            CHECK(D(ginja_sections) == r.sections);
            CHECK(D(ginja_passed_over) == r.passed_over);
            CHECK(D(ginja_unbound_draws) == 0);
            CHECK(end_frame() == r.sections);
            CHECK(frame_ids().size() == r.calls);
        }
        std::printf("preburst_ginja_lists_mask: masks 0 to 3 draw 0, 2, 1 and 2 sections\n");
    }
    return finish("ginja_lists_mask", {&t});
}

// A Ginja draw's id is its tree's binding's owner and its count of that tree's draws in the frame: the same from frame
// to frame, its own for a second draw, and moved by no draw of another tree before it.
int preburst_check_ginja_ids_stable() {
    if (!start())
        return 1;
    scene();
    Tree a, b, c;
    if (two_nodes(a, 0x17E0005) && two_nodes(b, 0x17E0006) && two_nodes(c, 0x17E0007)) {
        draw_ginja_object(a.root());
        draw_ginja_object(b.root());
        draw_ginja_object(a.root());
        end_frame();
        const std::vector<uint64_t> first = frame_ids();
        CHECK(first.size() == 3);
        if (first.size() == 3) {
            CHECK(first[0] == id_of(a, 0));
            CHECK(first[1] == id_of(b, 0));
            CHECK(first[2] == id_of(a, 1));
            CHECK(first[0] != first[1] && first[0] != first[2] && first[1] != first[2]);
        }

        draw_ginja_object(a.root());
        draw_ginja_object(b.root());
        draw_ginja_object(a.root());
        end_frame();
        CHECK(frame_ids() == first);

        // Another tree drawn first moves none.
        draw_ginja_object(c.root());
        draw_ginja_object(a.root());
        draw_ginja_object(b.root());
        draw_ginja_object(a.root());
        end_frame();
        const std::vector<uint64_t> more = frame_ids();
        CHECK(more.size() == 4);
        if (more.size() == 4 && first.size() == 3) {
            CHECK(more[0] == id_of(c, 0));
            CHECK(std::vector<uint64_t>(more.begin() + 1, more.end()) == first);
        }

        // The second draw of a dropped, the first keeps its id.
        draw_ginja_object(a.root());
        draw_ginja_object(b.root());
        end_frame();
        CHECK(frame_ids() == std::vector<uint64_t>(first.begin(), first.begin() + 2));

        // Shared template model drawn under one container object with per-part owners (as TScene draws map sections):
        // culling or reordering one part must never pair another part's transform on interpolated subframes (alpha 0.5).
        int container = 0, sec_a = 0, sec_b = 0;
        const auto draw_at = [&](const void* sec, uint64_t part, bool use_part, float x, float z) {
            if (use_part)
                preburst_object_begin_part(sec, part);
            else
                preburst_object_begin(sec);
            push_matrix();
            const f32 pos[3] = {x, 0.0f, z};
            post_translate_matrix(pos);
            draw_ginja_object(a.root());
            pop_matrix();
            preburst_object_end();
        };
        preburst_object_begin(&container);
        draw_at(&sec_a, 0, true, 45.0f, -1225.0f);
        draw_at(&sec_b, 0, true, 565.0f, -825.0f);
        draw_at(&sec_a, 1, true, 200.0f, -400.0f);
        draw_at(&sec_a, 0, false, 300.0f, -600.0f);
        preburst_object_end();
        end_frame();
        const std::vector<uint64_t> part_ids = frame_ids();
        CHECK(part_ids.size() == 4);
        if (part_ids.size() == 4) {
            for (size_t i = 0; i < 4; ++i)
                for (size_t j = i + 1; j < 4; ++j)
                    CHECK(part_ids[i] != part_ids[j]);
        }

        // Frame 2: sec_a culled, only sec_b drawn. At alpha = 0.5, sec_b must stay at (565, 0, -825), not blend from sec_a.
        preburst_object_begin(&container);
        draw_at(&sec_b, 0, true, 565.0f, -825.0f);
        preburst_object_end();
        preburst_frame_end();
        sl_resolved_frame r{};
        CHECK(sl_render_present_resolved(0.5f, &r) == SL_OK);
        CHECK(frame_ids().size() == 1 && part_ids.size() == 4 && frame_ids()[0] == part_ids[1]);
        CHECK(r.xform_count >= 1);
        if (r.xform_count >= 1) {
            CHECK(r.snaps[0] == SL_SNAP_NONE);
            CHECK(fabs(r.xforms[0].m[0][3] - 565.0f) < 1e-2f);
            CHECK(fabs(r.xforms[0].m[2][3] - (-825.0f)) < 1e-2f);
        }

        // Frame 3: sec_b drawn before sec_a (reordered). Neither may blend from the other at alpha = 0.5.
        preburst_object_begin(&container);
        draw_at(&sec_b, 0, true, 565.0f, -825.0f);
        draw_at(&sec_a, 0, true, 45.0f, -1225.0f);
        preburst_object_end();
        preburst_frame_end();
        r = {};
        CHECK(sl_render_present_resolved(0.5f, &r) == SL_OK);
        const std::vector<uint64_t> reordered = frame_ids();
        CHECK(reordered.size() == 2 && part_ids.size() == 4 && reordered[0] == part_ids[1] &&
              reordered[1] == part_ids[0]);
        CHECK(r.xform_count >= 4);
        if (r.xform_count >= 4) {
            CHECK(fabs(r.xforms[0].m[0][3] - 565.0f) < 1e-2f);
            CHECK(fabs(r.xforms[0].m[2][3] - (-825.0f)) < 1e-2f);
            CHECK(fabs(r.xforms[2].m[0][3] - 45.0f) < 1e-2f);
            CHECK(fabs(r.xforms[2].m[2][3] - (-1225.0f)) < 1e-2f);
        }
    }
    return finish("ginja_ids_stable", {&a, &b, &c});
}

// A Ginja draw takes the lights of the mask Ginja's records set their channels by (gx_chan_ctrl_light_mask, as
// submit_light0 sets it), both channels' colors and the fog as GX holds them at its close, and its binding's class:
// the scene's light the game's own gjLight functions set up, lighting a lit record's triangle with the ambient
// set_light_ambient_color set, the scene's fog as apply_scene_fog hands it to GX, and the class a seam sets over the
// draws. With the mask empty the triangle is lit by the ambient alone. In the shadow pass (ginja_draw_flags & 2) the
// triangle takes the shadow's color unlit and no fog, and draw_ginja_object's end sets the scene's fog on again, as
// the game's lines do. The capture keeps the lighting as the vertices' colors.
int preburst_check_ginja_lights_fog() {
    if (!start(true))
        return 1;
    scene();
    Tree t;
    if (build(t, {{0x17, {0, 0, 0}, {1, 1, 1}, -1, Body::lit}}, 0x17F0001)) {
        // Light 0 far along +x in the camera's space, where the triangle's normal (1, 0, 0) points, so it adds its
        // whole color; the ambient on COLOR0A0.
        light_position_distance = 100000000.0f; // ChunkMaterialState's
        set_light_ambient_color(0.25f, 0.25f, 0.25f);
        set_gx_light_color(0, 0.5f, 0.25f, 0.125f);
        init_distant_light(0, -1.0f, 0.0f, 0.0f);
        load_gx_light_slot(0);
        submit_light0(0, 1);
        scene_projection_state.near_z = 1.0f;
        scene_projection_state.far_z = 21000.0f;
        set_scene_fog_color(0x80A0C0FFu);
        set_scene_fog_distances(100.0f, 1000.0f);
        set_scene_fog_type(GX_FOG_PERSP_LIN);
        enable_scene_fog();
        apply_scene_fog();
        ginja_draw_flags = 0;
        // The material register 0x804020FF times the ambient (63, 63, 63) and the light (127, 63, 31) added; times
        // the ambient alone; and the shadow's color. The alpha channel is unlit: the material's.
        const uint8_t lit[4] = {95, 32, 12, 255}, ambient_only[4] = {32, 16, 8, 255}, shadow[4] = {0, 0, 0, 0x7F};
        const uint8_t light_color[4] = {127, 63, 31, 255};
        // Every vertex of the frame's one triangle within 2 of `want` in color 0.
        auto colored = [](const sl_capture* c, const uint8_t want[4]) {
            if (c == nullptr || c->triangle_count != 1)
                return false;
            for (uint32_t k = 0; k < c->triangles[0].vertex_count; ++k)
                for (int i = 0; i < 4; ++i) {
                    const int d = int(c->triangles[0].v[k].color[0][i]) - int(want[i]);
                    if (d < -2 || d > 2) {
                        std::printf("vertex %u channel %d: %u, not %u\n", k, i, c->triangles[0].v[k].color[0][i],
                                    want[i]);
                        return false;
                    }
                }
            return true;
        };

        // Lit by light 0, fogged, classed WORLD by the seam over the draws.
        const sl_draw_class was = preburst_draw_class_over(SL_DRAW_CLASS_WORLD);
        preburst_chunk_counts before = counts();
        draw_ginja_object(t.root());
        preburst_chunk_counts after = counts();
        preburst_draw_class_over(was);
        CHECK(D(ginja_calls) == 1 && D(ginja_sections) == 1 && D(ginja_failures) == 0);
        preburst_frame_end();
        sl_resolved_frame r{};
        CHECK(sl_render_present_resolved(1.0f, &r) == SL_OK);
        sl_capture* c = sl_capture_take();
        CHECK(r.draw_count == 1 && c != nullptr && c->draw_count == 1);
        if (r.draw_count == 1 && c != nullptr && c->draw_count == 1) {
            const sl_draw_desc& d = r.draws[0].desc;
            CHECK(d.cls == SL_DRAW_CLASS_WORLD);
            CHECK(d.light_count >= 1 && d.lights != nullptr && d.lights[0].id != 0);
            if (d.light_count >= 1 && d.lights != nullptr && d.lights[0].id != 0) {
                const uint32_t n = sl_frame_number(d.lights[0].id);
                CHECK(n >= 1 && n <= r.light_count);
                if (n >= 1 && n <= r.light_count)
                    CHECK(std::memcmp(r.lights[n - 1].color, light_color, 4) == 0);
            }
            CHECK(colored(c, lit));
            const sl_capture_draw& cd = c->draws[0];
            CHECK(cd.combiner.fog == SL_FOG_LINEAR);
            CHECK(cd.params.fog_color[0] == 0x80 && cd.params.fog_color[1] == 0xA0 && cd.params.fog_color[2] == 0xC0);
            CHECK(cd.params.fog_a != 0.0f);
        }
        sl_capture_destroy(c);

        // The mask empty: lit by the ambient alone, the binding's own class.
        submit_light0(0, 0);
        draw_ginja_object(t.root());
        preburst_frame_end();
        r = sl_resolved_frame{};
        CHECK(sl_render_present_resolved(1.0f, &r) == SL_OK);
        c = sl_capture_take();
        CHECK(r.draw_count == 1 && c != nullptr && c->draw_count == 1);
        if (r.draw_count == 1 && c != nullptr && c->draw_count == 1) {
            CHECK(r.draws[0].desc.cls == SL_DRAW_CLASS_UNKNOWN);
            CHECK(r.draws[0].desc.light_count == 0);
            CHECK(colored(c, ambient_only));
            CHECK(c->draws[0].combiner.fog == SL_FOG_LINEAR);
        }
        sl_capture_destroy(c);

        // The shadow pass: unlit and without fog, the scene's fog on again after it.
        submit_light0(0, 1);
        ginja_draw_flags = 2;
        draw_ginja_object(t.root());
        ginja_draw_flags = 0;
        uint8_t fog = 0xFF, range = 0xFF;
        sl_combiner_params params{};
        preburst_fog_for_draw(&fog, &range, &params);
        CHECK(fog == SL_FOG_LINEAR);
        preburst_frame_end();
        r = sl_resolved_frame{};
        CHECK(sl_render_present_resolved(1.0f, &r) == SL_OK);
        c = sl_capture_take();
        CHECK(c != nullptr && c->draw_count == 1);
        if (c != nullptr && c->draw_count == 1) {
            CHECK(colored(c, shadow));
            CHECK(c->draws[0].combiner.fog == SL_FOG_NONE);
        }
        sl_capture_destroy(c);
        std::printf("preburst_ginja_lights_fog: light 0 and the scene's fog in the draw, the ambient alone without "
                    "the light, unlit and unfogged in the shadow pass\n");
    }
    return finish("ginja_lights_fog", {&t});
}

// The radar's map and markers, as TRaderMapCore::render draws them in each of its three modes: begin_map_view puts the
// draws after it in a view of the radar's box, the whole screen's viewport and the box set_view_scissor sets, both
// placed by the scissor box offset configure_viewport sets, which lands them on radar_backdrop_origin's and
// radar_backdrop_size's box, where draw_backdrop draws the radar's frame; setup_view puts the draws after it back in
// the whole screen. A draw before, the marker draw_player_markers draws and a draw after are each in a view of their
// own, in that order, the radar's in perspective and opened with no clear, so depth is kept as GX keeps it. The radar's
// object and the camera's are zeroed storage with the fields these functions read set, as their constructors load the
// game's files; the angles' table is init_sin_cos_table's, which the boot builds in the game's arena, and the render
// mode NTSC's, as the boot sets it.
int preburst_check_ginja_radar_view() {
    if (!start())
        return 1;
    static SinCosPair angles[0x10000];
    for (int32_t i = 0; i < 0x10000; i++) {
        const float a = (3.14159203f * (float)(2 * i)) / 65536.0f;
        angles[i] = SinCosPair{(float)sin(a), (float)cos(a)}; // the console's, as the game's units take them
    }
    sin_cos_table = angles;
    active_gx_render_mode = static_cast<GXRenderModeObj*>(preburst_render_mode(PREBURST_RENDER_MODE_NTSC_480_INT_DF));
    scene();
    Tree t;
    if (build(t, {{0x17, {0, 0, 0}, {1, 1, 1}, -1, Body::plain}}, 0x17F0002)) {
        // The camera setup_view's setup_default_view sets up: ninja_camera's eye along z, looking at the origin.
        alignas(TCameraCtrl) static unsigned char camera_storage[sizeof(TCameraCtrl)];
        TCameraCtrl* camera = reinterpret_cast<TCameraCtrl*>(camera_storage);
        camera->fov = 0x3555; // 75 degrees, as at reset
        camera_ctrl_instance = camera;
        ninja_camera = NJS_CAMERA{0.0f, 2.0f, 20.0f, 0.0f, 0.0f, -1.0f, 0, 0x3555, -1.0f, -21000.0f};
        TCameraCtrl::up_vector = Vec{0.0f, 1.0f, 0.0f};
        // The radar's overhead cameras, above the origin looking down.
        for (RadarMapViewState& v : radar_map_view_state)
            v.camera = NJS_CAMERA{0.0f, 500.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0, 0x3555, -1.0f, -10000.0f};
        // One player's marker, the tree, at the origin; the other slots empty.
        alignas(TRaderMapCore) static unsigned char core_storage[sizeof(TRaderMapCore)];
        TRaderMapCore* core = reinterpret_cast<TRaderMapCore*>(core_storage);
        for (RadarPlayerMarker& m : core->player_marker_records)
            m.id = -1;
        core->player_marker_records[0].id = 0;
        core->player_marker_records[0].scale = 1.0f;
        core->player_marker_records[0].color = NJS_ARGB{1.0f, 1.0f, 0.0f, 0.0f};
        core->player_marker_model = t.root();
        core->radar_render_flags = 0x800810; // the constructor's

        // radar_backdrop_origin's and radar_backdrop_size's box, and the whole screen's viewport moved as far: by the
        // radar's centre (radar_map_view_rect_table) less the screen's, (320, 240).
        struct Box {
            float x, y;
            int32_t left, top;
            uint32_t width, height;
        };
        const Box boxes[3] = {{224, -112, 480, 64, 128, 128}, {-64, 112, 32, 288, 448, 128}, {0, 0, 96, 176, 448, 128}};
        auto viewport_is = [](const sl_viewport& v, float x, float y) {
            return v.x == x && v.y == y && v.width == 640.0f && v.height == 480.0f && v.min_depth == 0.0f &&
                   v.max_depth == 1.0f;
        };
        auto scissor_is = [](const sl_rect& s, int32_t x, int32_t y, uint32_t w, uint32_t h) {
            return s.x == x && s.y == y && s.width == w && s.height == h;
        };
        for (int mode = 0; mode < 3; mode++) {
            draw_ginja_object(t.root());
            core->begin_map_view(mode);
            core->draw_player_markers();
            core->setup_view(mode);
            draw_ginja_object(t.root());
            preburst_frame_end();
            sl_resolved_frame r{};
            CHECK(sl_render_present_resolved(1.0f, &r) == SL_OK);
            CHECK(r.draw_count == 3);
            if (r.draw_count != 3)
                continue;
            uint32_t at[3];
            for (int i = 0; i < 3; i++)
                at[i] = sl_frame_number(r.draws[i].view.id);
            CHECK(at[0] >= 1 && at[0] < at[1] && at[1] < at[2] && at[2] <= r.view_count);
            if (!(at[0] >= 1 && at[0] < at[1] && at[1] < at[2] && at[2] <= r.view_count))
                continue;
            const sl_view_desc& first = r.views[at[0] - 1];
            const sl_view_desc& radar = r.views[at[1] - 1];
            const sl_view_desc& last = r.views[at[2] - 1];
            const Box& b = boxes[mode];
            CHECK(viewport_is(first.viewport, 0, 0) && scissor_is(first.scissor, 0, 0, 640, 480));
            CHECK(viewport_is(radar.viewport, b.x, b.y));
            CHECK(scissor_is(radar.scissor, b.left, b.top, b.width, b.height));
            if (!viewport_is(radar.viewport, b.x, b.y) || !scissor_is(radar.scissor, b.left, b.top, b.width, b.height))
                std::printf("mode %d: the radar's view at (%g, %g), scissor (%d, %d, %u, %u)\n", mode, radar.viewport.x,
                            radar.viewport.y, radar.scissor.x, radar.scissor.y, radar.scissor.width,
                            radar.scissor.height);
            CHECK(radar.camera.projection.m[3][2] != 0.0f);
            CHECK((radar.flags & (SL_VIEW_CLEAR_COLOR | SL_VIEW_CLEAR_DEPTH)) == 0);
            CHECK(viewport_is(last.viewport, 0, 0) && scissor_is(last.scissor, 0, 0, 640, 480));
        }
        std::printf("preburst_ginja_radar_view: the radar's marker in a view of the radar's box in modes 0 to 2, the "
                    "draws before and after it in the whole screen's\n");
    }
    return finish("ginja_radar_view", {&t});
}

// The game's writes into a Ginja model (scroll_ginja_mesh_uvs and set_ginja_model_texture_slot, step 17g) are values
// its draws hand the kit: the tree draws as the bytes the console's writes leave draw when compiled, its array's
// coordinates stepped, its record's wraps set to repeat and its texture changed, by one kit call, with no byte of
// the model read by the draw and none of its coordinates or wraps written. A scroll of a texture the records lack
// gives nothing, a slot the parameters hold gives nothing, and a free over the model forgets its values.
int preburst_check_ginja_written_values() {
    if (!start(true))
        return 1;
    scene();
    GameTexture texture(2);
    const P one = {1, 1, 1};
    const std::initializer_list<Spec> specs = {{0x7, {0, 0, 0}, one, -1, Body::indexed},
                                               {0x16, {0, 0, 3}, one, 0, Body::indexed}};
    Tree tree, plain, stepped, repeated, slotted;
    if (build(tree, specs, 0x17C0001) && build(plain, specs, 0x17C0002) &&
        build(stepped, specs, 0x17C0003, true, {{0, 64, -128}}) &&
        build(repeated, specs, 0x17C0004, true, {{texture0, 96, -128}}) &&
        build(slotted, specs, 0x17C0005, true, {{texture0 | 1u, 96, -128}})) {
        // The game's record of the first node's model, which its writers test and write: one texture parameter,
        // texture 0. The model's arrays stay poison: no writer here reads or steps them.
        GinjaParameter parameter{};
        parameter.kind = 8;
        GinjaDrawRecord record{};
        record.parameters = &parameter;
        record.parameter_count = 1;
        const auto with_record = [&](const std::function<void(GinjaModel*)>& write) {
            GinjaModel& m = tree.models[0];
            m.primary = &record;
            m.secondary = nullptr;
            write(&m);
            std::memset(static_cast<void*>(tree.models.data()), poison, tree.models.size() * sizeof(GinjaModel));
        };

        preburst_models_counts mb = model_counts();
        preburst_chunk_counts before = counts();
        CHECK(same_capture(capture_of(tree), capture_of(plain)));
        preburst_chunk_counts after = counts();
        CHECK(D(ginja_value_draws) == 0);

        // A scroll of a texture the record lacks gives nothing.
        with_record([](GinjaModel* m) { scroll_ginja_mesh_uvs(m, 64, -128, 3, 1); });
        CHECK(model_counts().written == mb.written);

        // A scroll without the rewrite: the first node's coordinates move by (64, -128) of 256, its wraps stay.
        with_record([](GinjaModel* m) { scroll_ginja_mesh_uvs(m, 64, -128, 0, 0); });
        CHECK(model_counts().written - mb.written == 1);
        before = counts();
        sl_capture* drawn = capture_of(tree);
        after = counts();
        CHECK(D(ginja_calls) == 1);
        CHECK(D(ginja_value_draws) == 1);
        CHECK(D(ginja_failures) == 0);
        CHECK(D(ginja_unbound_draws) == 0);
        CHECK(same_capture(drawn, capture_of(stepped)));
        CHECK(!same_capture(capture_of(tree), capture_of(plain), true));

        // A second with the rewrite: the steps sum, and the record's wraps repeat.
        with_record([](GinjaModel* m) { scroll_ginja_mesh_uvs(m, 32, 0, 0, 1); });
        CHECK(same_capture(capture_of(tree), capture_of(repeated)));
        CHECK(parameter.value == 0);

        // The slot: the record's texture is the list's second. The game's own write of the parameter stays, as the
        // game reads it back; a slot the parameter holds gives nothing more.
        with_record([](GinjaModel* m) { set_ginja_model_texture_slot(m, 1); });
        CHECK((parameter.value & 0x1FFFu) == 1);
        before = counts();
        drawn = capture_of(tree);
        after = counts();
        CHECK(D(ginja_value_draws) == 1);
        CHECK(D(ginja_missing_textures) == 0);
        CHECK(same_capture(drawn, capture_of(slotted)));
        CHECK(!same_capture(capture_of(tree), capture_of(repeated), true));
        with_record([](GinjaModel* m) { set_ginja_model_texture_slot(m, 1); });
        CHECK(same_capture(capture_of(tree), capture_of(slotted)));
        CHECK(model_counts().written - mb.written == 1);

        // A free over the model forgets its values: the tree draws as bound.
        preburst_models_free(tree.model(0), sizeof(GinjaModel));
        CHECK(model_counts().written == mb.written);
        before = counts();
        CHECK(same_capture(capture_of(tree), capture_of(plain)));
        after = counts();
        CHECK(D(ginja_value_draws) == 0);
        std::printf("preburst_ginja_written_values: 2 scrolls and a slot of 1 model, %" PRIu64
                    " draws given its values\n",
                    counts().ginja_value_draws);
    }
    return finish("ginja_written_values", {&tree, &plain, &stepped, &repeated, &slotted});
}

namespace {

// scroll_ginja_mesh_uvs as the console runs it (pso-decomp's src/pso/render/GinjaUvScroll.cpp), but for the cache's
// flush: the bytes the seam's values are checked against. has_texture_scroll_entry and set_ginja_texture_wrap_repeat
// are the game's own.
void console_scroll_ginja_mesh_uvs(GinjaModel* model, s32 du, s32 dv, u16 cmd, s32 rewrite) {
    s32 found = 0;
    GinjaVertexArray* a;
    if (model->primary != 0 && has_texture_scroll_entry(model->primary, cmd) == 1) {
        found = 1;
        if (rewrite != 0) {
            set_ginja_texture_wrap_repeat(model->primary);
        }
    }
    if (model->secondary != 0 && has_texture_scroll_entry(model->secondary, cmd) == 1) {
        found = 1;
        if (rewrite != 0) {
            set_ginja_texture_wrap_repeat(model->secondary);
        }
    }
    if (found != 0) {
        for (a = model->vertices; a != 0 && a->attribute != 0xFF; a++) {
            if (a->attribute == 5 || a->attribute == 6) {
                u16 n = a->count;
                s16* uv = static_cast<s16*>(a->data); // NJS_TEX pairs, u then v
                s32 i;
                for (i = 0; i < n; i++) {
                    uv[0] = static_cast<s16>(static_cast<u32>(uv[0]) + static_cast<u32>(du));
                    uv[1] = static_cast<s16>(static_cast<u32>(uv[1]) + static_cast<u32>(dv));
                    uv += 2;
                }
            }
        }
    }
}

// UvScrollBuffer as the console runs it (pso-decomp's src/pso/system/scene/UvScrollBuffer.cpp, and
// collect_scroll_uv_entries of src/pso/object/mine/ScrollUvEntries.cpp), but for the cache's flush, over the models in
// its walk's order. count_scrolled_texture_strips, has_texture_scroll_entry and set_ginja_texture_wrap_repeat are the
// game's own.
struct ConsoleBuffer {
    ScrolledStripTotals totals{};
    std::vector<UvScrollEntry> entries;
    std::vector<s16> source_uvs;
    UvScrollEntry* entry_cursor = nullptr;
    s16* uv_cursor = nullptr;
    s16 u = 0, v = 0;

    ConsoleBuffer(std::initializer_list<GinjaModel*> walk, s32 texture_id) {
        for (GinjaModel* m : walk)
            count_scrolled_texture_strips(&totals, m, texture_id);
        if (totals.count > 0) {
            entries.resize(static_cast<size_t>(totals.count));
            source_uvs.resize(static_cast<size_t>(totals.sum) * 2);
            entry_cursor = entries.data();
            uv_cursor = source_uvs.data();
            for (GinjaModel* m : walk)
                collect(m, texture_id);
        }
    }
    void collect(GinjaModel* model, s32 id) {
        s32 hit;
        GinjaVertexArray* e;
        s16* q;
        s32 i;
        u16 n;
        hit = 0;
        if (model->primary != 0 && has_texture_scroll_entry(model->primary, (u16)id) == 1) {
            set_ginja_texture_wrap_repeat(model->primary);
            hit = 1;
        }
        if (model->secondary != 0 && has_texture_scroll_entry(model->secondary, (u16)id) == 1) {
            set_ginja_texture_wrap_repeat(model->secondary);
            hit = 1;
        }
        if (hit != 0) {
            for (e = model->vertices; e != 0 && e->attribute != 0xFF; e++) {
                if (e->attribute == 5 || e->attribute == 6) {
                    entry_cursor->array = e;
                    entry_cursor->source = uv_cursor;
                    entry_cursor++;
                    n = e->count;
                    q = static_cast<s16*>(e->data);
                    for (i = 0; i < n; i++) {
                        *uv_cursor++ = q[0];
                        *uv_cursor++ = q[1];
                        q += 2;
                    }
                }
            }
        }
    }
    void offset_position(s32 du, s32 dv) {
        u = (s16)(u + du);
        v = (s16)(v + dv);
        apply_uv_offset(u, v);
    }
    void apply_uv_offset(s16 du, s16 dv) {
        s16 dx = du % 256;
        s16 dy = dv % 256;
        s32 i;
        for (i = 0; i < totals.count; i++) {
            GinjaVertexArray* array = entries[i].array;
            s16* src = entries[i].source;
            s16* dst = static_cast<s16*>(array->data);
            s32 j;
            for (j = 0; j < array->count; j++) {
                dst[0] = src[0] + dx;
                dst[1] = src[1] + dy;
                src += 2;
                dst += 2;
            }
        }
    }
};

// A Ginja model's structures as the game's scrolls read and write them: its record of one texture parameter, texture 0
// clamped both ways, and its one array of coordinates 0, the indexed body's corners as 16-bit pairs.
struct ModelData {
    GinjaParameter parameter{};
    GinjaDrawRecord record{};
    s16 uvs[3][2] = {{0, 0}, {256, 0}, {0, 256}};
    GinjaVertexArray arrays[2]{};

    void into(GinjaModel& m) {
        parameter.kind = 8;
        record.parameters = &parameter;
        record.parameter_count = 1;
        arrays[0].attribute = 5;
        arrays[0].stride = 4;
        arrays[0].count = 3;
        arrays[0].data = uvs;
        arrays[0].size = sizeof uvs;
        arrays[1].attribute = 0xFF;
        m = GinjaModel{};
        m.vertices = arrays;
        m.primary = &record;
        m.primary_count = 1;
    }
};

const int32_t corners[3][2] = {{0, 0}, {256, 0}, {0, 256}};

// Steps of the scrolls, the same in every run: mostly of one sign, so that the sums wrap the 16 bits again and again
// that way; at times any step up to 2^30 either way, and the edges' among them, with the 32 bits' own where extremes.
struct Steps {
    uint64_t x;
    explicit Steps(uint64_t seed) : x(seed) {}
    uint32_t next() {
        x = x * 6364136223846793005u + 1442695040888963407u;
        return static_cast<uint32_t>(x >> 33);
    }
    int32_t step(int32_t sign, bool extremes) {
        static const int32_t edges[] = {1 << 30, -(1 << 30), 65536, -65536, 65535, 32768,     -32768,
                                        32767,   300,        -1,    1,      0,     INT32_MAX, INT32_MIN};
        const uint32_t r = next() % 16;
        if (r == 0)
            return edges[next() % (extremes ? 14u : 12u)];
        if (r < 4)
            return static_cast<int32_t>(next()) - (1 << 30);
        return sign * static_cast<int32_t>(next() % 4096);
    }
};

uint32_t node_of(const sl_ninja_binding* binding, const void* model) {
    for (uint32_t i = 0; binding != nullptr && i < binding->node_count; ++i)
        if (static_cast<uintptr_t>(binding->nodes[i].model) == reinterpret_cast<uintptr_t>(model))
            return binding->nodes[i].index;
    return ~0u;
}

// Whether the seam's values of the tree's two models give the console's bytes of them: each coordinate its corner
// plus the model's sum, wrapped to 16 bits, as the console's own sum of that vertex, and the record's wraps repeating
// in the values where the console's write set them, as nothing else. crossing: a vertex's own sum wraps.
bool values_are_console(Tree& t, GinjaModel* const (&console)[2], bool& crossing) {
    const sl_ninja_binding* binding = preburst_models_find(t.root(), 0);
    preburst_models_values values{};
    preburst_models_tree_values(binding, &values);
    crossing = false;
    for (uint32_t m = 0; m < 2; ++m) {
        const uint32_t node = node_of(binding, t.model(m));
        int32_t s = 0, tt = 0;
        uint32_t found = 0;
        bool repeat = false;
        for (uint32_t i = 0; i < values.uv_offset_count; ++i)
            if (values.uv_offsets[i].node == node) {
                s = values.uv_offsets[i].s;
                tt = values.uv_offsets[i].t;
                ++found;
            }
        for (uint32_t i = 0; i < values.texture_write_count; ++i)
            if (values.texture_writes[i].node == node) {
                if (values.texture_writes[i].record != 0 ||
                    values.texture_writes[i].flags != SL_NINJA_TEXTURE_WRITE_REPEAT)
                    return false;
                repeat = true;
            }
        const s16* uv = static_cast<const s16*>(console[m]->vertices[0].data);
        for (int j = 0; j < 3; ++j) {
            if (static_cast<int16_t>(corners[j][0] + s) != uv[2 * j] ||
                static_cast<int16_t>(corners[j][1] + tt) != uv[2 * j + 1])
                return false;
            crossing = crossing || corners[j][0] + s > 32767 || corners[j][1] + tt > 32767 ||
                       corners[j][0] + s < -32768 || corners[j][1] + tt < -32768;
        }
        const bool console_repeat = (console[m]->primary->parameters[0].value & 0xF0000u) == 0x50000u;
        if (found > 1 || node == ~0u || repeat != console_repeat)
            return false;
    }
    return true;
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
        std::printf("game_ginja.cpp: the captures differ at triangle %u vertex %u, field %d\n", d.triangle, d.vertex,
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
                        "game_ginja.cpp: triangle %u vertex %u's coordinate %d is %g 256ths, the console's %g\n", k, j,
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

// The Ginja scrolls' values against the bytes the console's own functions write: scroll_ginja_mesh_uvs (step 17g)
// over 2,000 steps of either of a tree's two models, some of a texture the record lacks and from the 1,000th a
// quarter with the rewrite to repeat, whose sums wrap the 16 bits many times; then a UvScrollBuffer over the tree
// (collect_scroll_uv_entries and UvScrollBuffer::apply_uv_offset), made by the game's constructor and moved by its
// offset_position 3,000 times, with a scroll of a model now and then; then a buffer made again over the models' sums,
// 500 times more. The game's models hold their records and arrays, as its functions read them. After each step,
// every coordinate of both models is its corner plus its model's value, wrapped to 16 bits, as the console's own sum
// for that vertex, and a model's wraps repeat in the values once the console's write set them; the buffer's own sums
// are the console's. At every 400th or 500th step, and at the first where a vertex's own sum wraps, the tree draws by
// one kit call as the console's bytes compiled draw, but for those vertices' coordinates, a whole 65536 256ths off
// (the kit's sl_ninja_uv_offset says why). No byte of the models' records or arrays is written.
int preburst_check_uv_scroll_offset_ginja() {
    if (!start(true))
        return 1;
    scene();
    GameTexture texture(1);
    const P one = {1, 1, 1};
    const std::initializer_list<Spec> specs = {{0x7, {0, 0, 0}, one, -1, Body::indexed},
                                               {0x16, {0, 0, 3}, one, 0, Body::indexed}};
    Tree tree;
    std::deque<Tree> consoles;
    std::vector<Tree*> trees{&tree};
    if (build(tree, specs, 0x17C1000)) {
        ModelData host[2], console_data[2];
        GinjaModel console_models[2]{};
        for (int i = 0; i < 2; ++i) {
            host[i].into(tree.models[i]);
            console_data[i].into(console_models[i]);
        }
        GinjaModel* const console[2] = {&console_models[0], &console_models[1]};
        const preburst_models_counts mb = model_counts();
        preburst_chunk_counts before{}, after{};
        Steps steps(0x17C5EEDu);
        int64_t sums[2][2] = {{0, 0}, {0, 0}}; // each model's scrolls, summed without the wrap
        uint32_t wraps = 0, bad = 0, drawn = 0, wrapped = 0, crossings = 0, offsets = 0;
        const auto range = [](int64_t x) {
            const int64_t y = x + 32768;
            return y >= 0 ? y / 65536 : -((65535 - y) / 65536);
        };
        const auto against = [&](const char* what, int k, bool draw) {
            bool crossing = false;
            const bool ok = values_are_console(tree, console, crossing);
            if (!ok && bad++ == 0)
                std::printf("game_ginja.cpp: %s step %d: the values differ from the console's bytes\n", what, k);
            if (!ok || !(draw || (crossing && crossings < 4)))
                return;
            consoles.emplace_back();
            Tree& bytes = consoles.back();
            trees.push_back(&bytes);
            const s16* uv[2] = {static_cast<const s16*>(console[0]->vertices[0].data),
                                static_cast<const s16*>(console[1]->vertices[0].data)};
            if (build(bytes, specs, 0x17C1001 + drawn, true,
                      {{console[0]->primary->parameters[0].value, uv[0][0], uv[0][1]},
                       {console[1]->primary->parameters[0].value, uv[1][0], uv[1][1]}})) {
                uint32_t w = 0;
                before = counts();
                sl_capture* a = capture_of(tree);
                after = counts();
                CHECK(D(ginja_calls) == 1);
                CHECK(D(ginja_value_draws) == 1);
                CHECK(D(ginja_unbound_draws) == 0);
                CHECK(D(ginja_failures) == 0);
                CHECK(same_but_wraps(a, capture_of(bytes), w));
                CHECK((w != 0) == crossing);
                wrapped += w;
                crossings += crossing ? 1u : 0u;
            }
            ++drawn;
        };
        const auto scroll = [&](int k) {
            const uint32_t m = steps.next() % 2;
            const s32 du = steps.step(1, true), dv = steps.step(-1, true);
            const u16 cmd = steps.next() % 8 != 0 ? 0 : 3;
            const s32 rewrite = k >= 1000 && steps.next() % 4 == 0 ? 1 : 0;
            console_scroll_ginja_mesh_uvs(console[m], du, dv, cmd, rewrite);
            scroll_ginja_mesh_uvs(&tree.models[m], du, dv, cmd, rewrite);
            if (cmd == 0)
                for (int c = 0; c < 2; ++c) {
                    const int64_t was = sums[m][c];
                    sums[m][c] += static_cast<int64_t>(c == 0 ? du : dv);
                    wraps += range(was) != range(sums[m][c]) ? 1u : 0u;
                }
        };

        for (int k = 0; k < 2000; ++k) {
            scroll(k);
            against("scroll", k, k % 400 == 399);
        }

        for (int round = 0; round < 2; ++round) {
            UvScrollBuffer* buffer = new UvScrollBuffer(tree.root(), 0);
            ConsoleBuffer* model = new ConsoleBuffer({console[0], console[1]}, 0);
            CHECK(buffer->totals.count == 2 && buffer->totals.sum == 6);
            CHECK(model->totals.count == 2 && model->totals.sum == 6);
            against("collect", round, false);
            const int run = round == 0 ? 3000 : 500;
            for (int k = 0; k < run; ++k) {
                if (steps.next() % 16 == 0) {
                    scroll(1000);
                } else {
                    const s32 du = steps.step(1, false), dv = steps.step(-1, false);
                    buffer->offset_position(du, dv);
                    model->offset_position(du, dv);
                    ++offsets;
                    if (buffer->u != model->u || buffer->v != model->v) {
                        if (bad++ == 0)
                            std::printf("game_ginja.cpp: buffer step %d: the buffer's sums (%d, %d) are not the "
                                        "console's (%d, %d)\n",
                                        k, buffer->u, buffer->v, model->u, model->v);
                    }
                }
                against("buffer", k, k % 500 == 499);
            }
            delete buffer;
            delete model;
        }

        const preburst_models_counts ma = model_counts();
        CHECK(bad == 0);
        CHECK(wraps >= 8);
        CHECK(crossings != 0);
        CHECK(ma.written - mb.written == 2);
        CHECK(ma.buffer_models - mb.buffer_models == 4);
        CHECK(ma.buffer_offsets - mb.buffer_offsets == offsets);
        bool untouched = true;
        for (const ModelData& h : host) {
            untouched = untouched && h.parameter.value == 0;
            for (int j = 0; j < 3; ++j)
                untouched = untouched && h.uvs[j][0] == corners[j][0] && h.uvs[j][1] == corners[j][1];
        }
        CHECK(untouched);
        std::printf("preburst_uv_scroll_offset_ginja: 2000 scrolls and %u offsets of 2 buffers, the sums wrapped %u "
                    "times, each step's values the console's bytes; %u draws as the console's bytes, %u of them with "
                    "%u vertices a whole wrap off\n",
                    offsets, wraps, drawn, crossings, wrapped);
    }
    return finish("uv_scroll_offset_ginja", trees);
}

namespace {

// TTextureWave::distort_image as the console runs it (pso-decomp's src/pso/render/psoLoadTexture.cpp), on the
// console's big-endian bytes: each texel of out, in GX's 4 x 4 tiles, the image's texel the displacement map points
// it to at the phase, made opaque. calc_gx_tile_index is the game's own.
void console_distort_image(const uint8_t* image, const uint8_t* map, s32 width, s32 height, s32 phase, uint8_t* out) {
    const uint8_t* dx = map;
    const uint8_t* dy = dx + height * width;
    for (s32 y = 0; y < height; y++) {
        for (s32 x = 0; x < width; x++) {
            s32 at = phase + x;
            if (at >= width)
                at -= width;
            const s32 idx = at + y * width;
            const u8 ox = dx[idx];
            const u8 oy = dy[idx];
            u16 sx = ox + x;
            if (sx >= width)
                sx -= width;
            u16 sy = oy + y;
            if (sy >= height)
                sy -= height;
            const u32 from = 2u * static_cast<u32>(sx + sy * width);
            const u16 color = static_cast<u16>((image[from] << 8 | image[from + 1]) | 0x8000);
            const u32 to = 2u * calc_gx_tile_index(static_cast<u32>(x), static_cast<u32>(y), static_cast<s16>(width));
            out[to] = static_cast<uint8_t>(color >> 8);
            out[to + 1] = static_cast<uint8_t>(color);
        }
    }
}

// The content hash of the first texture of a capture's first draw, or 0; destroys the capture.
uint64_t first_texture(sl_capture* c) {
    const uint64_t hash =
        c != nullptr && c->draw_count != 0 && c->draws[0].texture_count != 0 ? c->draws[0].textures[0].hash : 0;
    sl_capture_destroy(c);
    return hash;
}

} // namespace

// TTextureWave's texels (step 17g): a 32 x 32 wave, as Forest 1's water has, updated by the game's
// update_texture_wave_image for 70 frames, its phase wrapping twice. The wave's fields and its texture's slot are set
// as its init_image_buffer and the texture's load (load_texture_from_memory) leave them: the slot holds texels of its
// own, which each frame's reload (reload_texture_num, copy_texture_data_and_flush) copies the wave's output to. Each
// frame, the phase, the output and the slot are the console's bytes (distort_image above), and a model drawn with the
// wave's texture draws the texture the console's bytes make, by content, a new one each frame: the reload's write
// reaches preburst_draw_texels_changed, which drops the hash the texture seam kept for the slot. From the 35th frame
// every drawn texture's texels are hashed again (preburst_texture_check) and none is stale; then a write of the slot
// that nothing reports is found stale, so the check sees a write the seams miss.
int preburst_check_texture_wave_dirty() {
    if (!start(true))
        return 1;
    scene();
    constexpr s32 W = 32, H = 32;
    constexpr size_t texel_bytes = static_cast<size_t>(W) * H * 2;
    GameTexture wave_texture(1), console_texture(1);
    const P one = {1, 1, 1};
    Tree tree;
    if (build(tree, {{0x17, {0, 0, 0}, one, -1, Body::indexed}}, 0x17D1000)) {
        // The GVRs, 16-bit aligned as the game's are: the image, the output (its init allocates both) and the slots.
        std::vector<u16> image_words((0x20 + texel_bytes) / 2), output_words((0x20 + texel_bytes) / 2);
        std::vector<u32> slot(texel_bytes / 4, 0), console_slot(texel_bytes / 4, 0);
        std::vector<uint8_t> map(2 * static_cast<size_t>(W) * H), console_out(texel_bytes, 0);
        GvrTexture* image = reinterpret_cast<GvrTexture*>(image_words.data());
        GvrTexture* output = reinterpret_cast<GvrTexture*>(output_words.data());
        uint8_t* image_texels = reinterpret_cast<uint8_t*>(image->texels);
        Steps random(0x17D5EEDu);
        for (size_t i = 0; i < texel_bytes; ++i)
            image_texels[i] = static_cast<uint8_t>(random.next());
        for (uint8_t& m : map)
            m = static_cast<uint8_t>(random.next() % W);
        for (GameTexture* t : {&wave_texture, &console_texture}) {
            GinjaTextureHeader& h = t->surface[0].header;
            h.format = GX_TF_RGB5A3;
            h.width = W;
            h.height = H;
            h.size = static_cast<u32>(texel_bytes);
            h.pixels = t == &wave_texture ? slot.data() : console_slot.data();
        }
        alignas(TTextureWave) unsigned char storage[sizeof(TTextureWave)];
        TTextureWave* wave = new (storage) TTextureWave(&wave_texture.list); // never freed: its texels are the test's
        wave->image_data = image;
        wave->output = output;
        wave->displacement_map = map.data();
        wave->width = W;
        wave->height = H;
        const int views = split_screen_view_count;
        split_screen_view_count = 1;

        const auto draw = [&](GameTexture& t) {
            current_render_context = &t.context;
            return first_texture(capture_of(tree));
        };
        uint64_t last = draw(wave_texture); // the slot's first texels, their hash kept
        CHECK(last != 0);
        const uint64_t stale = preburst_texture_stale();
        s32 phase = 0;
        uint32_t bad = 0, changed = 0;
        for (int frame = 0; frame < 70; ++frame) {
            if (frame == 35)
                preburst_texture_check(1);
            phase = phase + 1 >= W ? phase + 1 - W : phase + 1;
            console_distort_image(image_texels, map.data(), W, H, phase, console_out.data());
            std::memcpy(console_slot.data(), console_out.data(), texel_bytes);
            preburst_draw_texels_changed(console_slot.data(), static_cast<uint32_t>(texel_bytes));
            current_render_context = &wave_texture.context;
            wave->update_texture_wave_image();
            const bool same = wave->phase == phase &&
                              std::memcmp(output->texels, console_out.data(), texel_bytes) == 0 &&
                              std::memcmp(slot.data(), console_out.data(), texel_bytes) == 0;
            const uint64_t drawn = draw(wave_texture), console = draw(console_texture);
            if ((!same || drawn != console || drawn == 0) && bad++ == 0)
                std::printf("game_ginja.cpp: frame %d: the wave's phase %d (the console's %d), its bytes %s the "
                            "console's, its texture %016" PRIx64 " (the console's %016" PRIx64 ")\n",
                            frame, wave->phase, phase, same ? "are" : "are not", drawn, console);
            changed += drawn != last ? 1u : 0u;
            last = drawn;
        }
        CHECK(bad == 0);
        CHECK(changed == 70);
        CHECK(preburst_texture_stale() == stale);
        // A write of the slot's texels that no seam reports: the check finds the bind stale.
        reinterpret_cast<uint8_t*>(slot.data())[1] ^= 0x01;
        (void)draw(wave_texture);
        CHECK(preburst_texture_stale() == stale + 1);
        preburst_texture_check(0);
        split_screen_view_count = views;
        current_render_context = &console_texture.context;
        std::printf("preburst_texture_wave_dirty: 70 frames of a %d x %d wave, the phase wrapped twice, each frame "
                    "the console's bytes and a texture new by content, the console's; none stale; an unreported "
                    "write found stale\n",
                    W, H);
    }
    return finish("texture_wave_dirty", {&tree});
}

// The models' check (--check-models, seam/model_check.cpp, step 17g) on a bound Ginja model whose bytes the game holds:
// its draws hash them, a scroll (a value: no byte written) changes nothing, a texture slot the seam reported is taken
// as the model's new bytes, and a write of a texture coordinate that no seam reports is found, once. A free over the
// model forgets its hash, so a write after it is not counted. With the check off, nothing is hashed.
int preburst_check_model_check() {
    if (!start(true))
        return 1;
    scene();
    GameTexture texture(1);
    const P one = {1, 1, 1};
    Tree tree;
    if (build(tree, {{0x17, {0, 0, 0}, one, -1, Body::indexed}}, 0x17D2000)) {
        ModelData host;
        host.into(tree.models[0]);
        current_render_context = &texture.context;
        const auto draw = [&] { sl_capture_destroy(capture_of(tree)); };
        const auto now = [] {
            preburst_model_check_counts c{};
            preburst_model_check_get_counts(&c);
            return c;
        };
        draw();
        const preburst_model_check_counts off = now();
        CHECK(off.draws == 0 && off.models == 0);
        preburst_model_check(1);
        draw(); // the model's first hash
        draw();
        const preburst_model_check_counts kept = now();
        CHECK(kept.draws == off.draws + 2 && kept.models == off.models + 2);
        CHECK(kept.bytes - off.bytes == 2 * (sizeof(GinjaModel) + 2 * sizeof(GinjaVertexArray) + sizeof host.uvs +
                                             sizeof(GinjaDrawRecord) + sizeof(GinjaParameter)));
        CHECK(kept.unreported == off.unreported && kept.reported == off.reported && kept.unwalked == off.unwalked);
        scroll_ginja_mesh_uvs(&tree.models[0], 300, -40, 0, 1);
        draw();
        const preburst_model_check_counts scrolled = now();
        CHECK(scrolled.unreported == kept.unreported && scrolled.reported == kept.reported);
        set_ginja_model_texture_slot(&tree.models[0], 5);
        CHECK((host.parameter.value & 0x1FFFu) == 5u);
        draw();
        const preburst_model_check_counts slotted = now();
        CHECK(slotted.reported == scrolled.reported + 1 && slotted.unreported == scrolled.unreported);
        host.uvs[1][0] = static_cast<s16>(host.uvs[1][0] + 1); // a write no seam reports
        draw();
        draw();
        const preburst_model_check_counts written = now();
        CHECK(written.unreported == slotted.unreported + 1 && written.reported == slotted.reported);
        preburst_model_check_forget(&tree.models[0], sizeof(GinjaModel));
        host.uvs[1][1] = static_cast<s16>(host.uvs[1][1] + 1);
        draw();
        const preburst_model_check_counts forgotten = now();
        CHECK(forgotten.unreported == written.unreported);
        preburst_model_check(0);
        draw();
        CHECK(now().draws == forgotten.draws);
        std::printf("preburst_model_check: %" PRIu64 " draws checked, %" PRIu64 " bytes hashed; a scroll changed "
                    "nothing, a reported slot was taken, an unreported write found once, a forgotten model new\n",
                    forgotten.draws - off.draws, forgotten.bytes - off.bytes);
    }
    return finish("model_check", {&tree});
}

// GX's swap on a model, as the Gol Dragon's flash draws it (TBoss8Dragon's render: set_tev_swap_channels(3, 3, 3, 3),
// its motion's draw, init_tev_swap): the draw reads stage 0's color and sample alpha in every channel, in a material of
// its own, and the tree drawn again after init_tev_swap reads each channel as itself.
int preburst_check_ginja_swap() {
    if (!start(true))
        return 1;
    scene();
    Tree t;
    if (build(t, {{0x17, {0, 0, 0}, {1, 1, 1}, -1, Body::plain}}, 0x17F0003)) {
        ginja_draw_flags = 0;
        preburst_chunk_counts before = counts();
        set_tev_swap_channels(3, 3, 3, 3);
        draw_ginja_object(t.root());
        init_tev_swap();
        draw_ginja_object(t.root());
        preburst_chunk_counts after = counts();
        CHECK(D(ginja_calls) == 2 && D(ginja_failures) == 0);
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
        std::printf("preburst_ginja_swap: %u draws swapped to alpha in every channel, %u after init_tev_swap as "
                    "themselves\n",
                    swapped, plain);
    }
    return finish("ginja_swap", {&t});
}
