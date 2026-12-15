// The draw distance's seam on the game's tests of the screen's left and right edges (seam/distance.cpp,
// preburst_distance_on_screen), through the game's own tests as the port overrides them: TObjBase's
// update_object_view_visibility and classify_actor_view_detail, and is_point_on_screen for a point outside the object
// drawn, as a mag asks at its owner's centre. An object of a pool block (preburst_distance_block, as THeap's alloc
// tells it) beside the game's 4:3 screen, inside the side a 16:9 display adds, is drawn while the display is wider and
// hidden at the game's 4:3, and the game keeps its own result in both: its block's bytes, rand's state and the game's
// draw state (the material colour its draw sets for the next) are the game's after the draw, and only the drawing's
// bytes, which the frame's later passes read (preburst_distance_drawn), hold the widened answer. Beyond the added side
// the object is hidden at either width, and drawn once. The game's projection is 60 degrees high at 4:3 on a 640 x 480
// viewport, the camera at the origin looking down -z, so a point x across and 100 deep lies at screen x 320 + 4.157x;
// the widening is set as the display would give it (preburst_distance_set_widening), the null sink widening nothing
// (preburst_distance_edges).
//
// What the game hides beside or behind the view that may light it or cast a shadow into it (preburst_distance_near):
// with a reach outside the view (preburst_distance_set_reach, as sonarlib's shadows and added lights give it), a probe
// of radius 1 beside the game's 4:3 side or behind the eye within the lights' reach, or within its shadow's throw, the
// key light's way's length, whichever way the light falls, as its test's sphere need not bound its drawing, or
// straddling the eye's plane at 4:3, is drawn once with the game's result kept, its draws unseen, or for their light
// alone where only the lights reach the view, in the frame's later pass too, and one farther, or farther above or below
// the view, is hidden; with no reach, at the game's 4:3, every one is hidden, and at 16:9 one straddling the eye's
// plane is drawn, seen. A sphere that bounds a drawing (preburst_distance_nearness, as the map's cull asks for its
// objects) shades the view only where its shadow, thrown along the way, falls into it, and lights it only within the
// lights' reach. One kept for its light alone that gave none is hidden from the next frame on, but in one frame of 64,
// its try (preburst_distance_near_view).
//
// The values a drawing run writes to the models (seam/models.cpp, preburst_models_keep): three probes write a model
// they share as the game's renders do, through the seam calls the port's overrides of scroll_ginja_mesh_uvs and
// set_ginja_model_texture_slot make, each drawn tick after tick. A scroll by the step an update sums in the block,
// beside the 4:3 edge at 16:9, is drawn at the step's time and left out of the game's values, which catch up as the
// game draws it on its screen (preburst_distance_model_writes). A scroll gated by a global for every probe that draws
// the model, drawn first by the drawing alone, stays the game's once a tick, for the probe the game draws after it as
// well; and a texture index set by the drawing alone is drawn and not kept. A probe kept for the reach alone, whose
// writes are tried again, leaves its draws' unseen mark to none drawn after it.
#include "types.h"
#include "pso/camera/TCameraCtrl.h"
#include "pso/item/TItem.h"
#include "pso/object/base/TObjBase.h"
#include "ginja/RenderSbssGlobals.h"
#include "pso/render/model_render_state.h"
#include "pso/system/task/TMainTask.h"
#include <dolphin/gx.h>

#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/kit/ninja/ninja.h>
#include <sonar/render.h>
#include <sonar/settings.h>
#include <sonar/sonar.h>

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <new>
#include <utility>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_distance.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

// Which of the game's tests a probe's render asks.
enum class Test { visibility, detail, point, sphere };

int drawn;    // the draws the drawing made: the tests' answers of a render whose draws are not muted
int unseen;   // those of them recorded unseen (preburst_distance_marked)
int renders;  // the game's renders of the probes, muted or not
int nearness; // what preburst_distance_nearness answered a sphere probe's render, of radius 1 at its place
Vec point;    // the point is_point_on_screen is asked for, outside every block

// One of the game's objects whose render asks one of the game's tests whether it is in view, and draws when it is.
// What it counts lies outside its block, which the seam puts back. A render that draws advances rand and sets the
// material colour for the next draw, as the game's draws do, which the seam puts back as well.
struct Probe : TObjBase {
    Test test;
    Probe(Test t, float x, float z, float y) : TObjBase(nullptr), test(t) {
        position.x = x;
        position.y = y;
        position.z = z;
        point = position;
    }
    void render() override {
        ++renders;
        s32 shown = 0;
        switch (test) {
        case Test::visibility: shown = update_object_view_visibility(400.0f, 1.0f); break;
        case Test::detail: shown = classify_actor_view_detail(50.0f, 400.0f, 1.0f); break;
        case Test::point: shown = is_point_on_screen(&point, 400.0f, 1.0f); break;
        case Test::sphere: nearness = preburst_distance_nearness(this, &position.x, 1.0f); break;
        }
        if (shown != 0)
            model_material_color.a += 1.0f;
        if (shown != 0 && !preburst_distance_muted()) {
            ++drawn;
            unseen += preburst_distance_marked();
            ++*preburst_rand_state();
        }
    }
};

void render_probe(void* object) { static_cast<Probe*>(object)->render(); }

bool start() {
    sl_init_desc init{};
    init.struct_size = sizeof init;
    init.app_name = "preburst_distance";
    init.log_level = SL_LOG_ERROR;
    init.flags = SL_INIT_NO_LOG_FILE;
    if (sl_init(&init) != SL_OK)
        return false;
    sl_render_desc desc{};
    desc.struct_size = sizeof desc;
    desc.sink = SL_RENDER_SINK_NULL;
    desc.width = 640;
    desc.height = 480;
    if (sl_render_init(&desc) != SL_OK)
        return false;
    // The game's projection and viewport, as set_perspective_projection_from_fov and the camera's viewport record them
    // for the draws, by which project_world_to_screen projects (preburst_draw_project).
    const float n = 1.0f, f = 21000.0f, y = 1.7320508f, x = y / (4.0f / 3.0f);
    float m[4][4] = {{x, 0, 0, 0}, {0, y, 0, 0}, {0, 0, -n / (f - n), -(f * n) / (f - n)}, {0, 0, -1, 0}};
    preburst_draw_projection(m, 0);
    preburst_draw_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
    static GC_Mtx camera = {{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}};
    current_matrix = &camera;
    camera_right.x = 1.0f;
    camera_right.y = 0.0f;
    camera_right.z = 0.0f;
    // The scene's pass that makes the tests (render_geometry's); the objects' pass (1) reads what it kept.
    render_pass = 0;
    return true;
}

// The probe's block, as a pool gives it, aligned as the game's are.
alignas(32) unsigned char block[sizeof(Probe)];

struct Result {
    int drawn;  // the drawing's draws
    int unseen; // those recorded unseen
    int again;  // the drawing's draws of the frame's later pass (render pass 1), and those unseen
    int again_unseen;
    int renders; // the game's renders, muted or not
    s16 kept;    // the visibility the game keeps
    s16 later;   // the visibility the frame's later passes read
    bool same;   // the block's bytes, rand's state and the draw state as the game's own render leaves them
};

// A frame of the probe drawn at x, z by `test` with the display's widening, as the game's walk draws it.
Result frame(Test test, float x, float widening, float z = -100.0f, float y = 0.0f) {
    Probe* probe = ::new (static_cast<void*>(block)) Probe(test, x, z, y);
    preburst_distance_block(block, sizeof block);

    // The game's own render, at its 4:3, outside the seam: the bytes and rand's state the game keeps.
    preburst_distance_frame();
    preburst_distance_set_widening(1.0f);
    const unsigned long rand_before = *preburst_rand_state();
    const NJS_ARGB color_before = model_material_color;
    probe->render();
    unsigned char game[sizeof block];
    std::memcpy(game, block, sizeof block);
    const unsigned long rand_game = *preburst_rand_state();
    const NJS_ARGB color_game = model_material_color;
    *preburst_rand_state() = rand_before;
    model_material_color = color_before;

    // The walk's render through the seam, at the widening asked.
    probe = ::new (static_cast<void*>(block)) Probe(test, x, z, y);
    drawn = 0;
    unseen = 0;
    renders = 0;
    preburst_distance_frame();
    preburst_distance_set_widening(widening);
    preburst_distance_render(probe, 1, 1, render_probe);
    Result r{};
    r.drawn = drawn;
    r.unseen = unseen;
    r.renders = renders;
    r.kept = probe->visibility;
    preburst_distance_drawn(probe, &probe->visibility, &r.later, sizeof r.later);
    r.same = std::memcmp(game, block, sizeof block) == 0 && *preburst_rand_state() == rand_game &&
             std::memcmp(&model_material_color, &color_game, sizeof color_game) == 0;
    *preburst_rand_state() = rand_before;
    model_material_color = color_before;

    // The frame's later pass, which reads the visibility kept.
    drawn = 0;
    unseen = 0;
    render_pass = 1;
    preburst_distance_render(probe, 1, 1, render_probe);
    render_pass = 0;
    r.again = drawn;
    r.again_unseen = unseen;
    CHECK(preburst_distance_marked() == 0);
    *preburst_rand_state() = rand_before;
    model_material_color = color_before;

    preburst_distance_block(block, 0);
    probe->~Probe();
    return r;
}

// How a probe's render writes the model the probes share: by the step its update sums in its block, gated by a tick in
// the block (TLazerFenceSw::draw_laser_beam); by a fixed step gated by a global the first render of a tick sets, for
// every object that draws the model (TKomorebi::render); or a texture index set before the draw (TObjDoor's draws).
enum class Write { summed, gated, slot };

alignas(32) unsigned char shared_model[64]; // the model the probes write, outside every block
int scroll_tick;                            // the game's tick
int scroll_gate;                            // the tick a gated write's first render set
int unmuted;                                // the renders whose draws are not muted
int seen_t[2];                              // t's sum each probe's drawn render read
int seen_slot[2];                           // and the texture index written, -1 for none
int seen_unseen[2];                         // and whether its draws were recorded unseen (preburst_distance_marked)

// The model's values as its draw takes them (preburst_models_tree_values), through a binding of one node.
void model_values(int* t, int* slot) {
    const sl_ninja_binding_node node{reinterpret_cast<uintptr_t>(shared_model), 0, 0};
    sl_ninja_binding binding{};
    binding.nodes = &node;
    binding.node_count = 1;
    preburst_models_values v{};
    *t = 0;
    *slot = -1;
    if (preburst_models_tree_values(&binding, &v) == 0)
        return;
    for (uint32_t i = 0; i < v.uv_offset_count; ++i)
        *t = v.uv_offsets[i].t;
    for (uint32_t i = 0; i < v.texture_write_count; ++i)
        if ((v.texture_writes[i].flags & SL_NINJA_TEXTURE_WRITE_INDEX) != 0)
            *slot = static_cast<int>(v.texture_writes[i].texture);
}

struct Scroller : TObjBase {
    Write write;
    int which;
    f32 summed = 0.0f;
    s32 last_tick = 0;
    Scroller(Write w, float x, int n) : TObjBase(nullptr), write(w), which(n) {
        position.x = x;
        position.y = 0.0f;
        position.z = -100.0f;
    }
    // The game's update: a quarter step a tick.
    void step() { summed += 0.25f; }
    void render() override {
        if (update_object_view_visibility(400.0f, 1.0f) == 0)
            return;
        switch (write) {
        case Write::summed:
            if (last_tick != scroll_tick && summed >= 1.0f) {
                last_tick = scroll_tick;
                preburst_models_ginja_scrolled(shared_model, 0, static_cast<s32>(summed), 1);
                summed -= static_cast<f32>(static_cast<s32>(summed));
            }
            break;
        case Write::gated:
            if (scroll_gate != scroll_tick) {
                scroll_gate = scroll_tick;
                preburst_models_ginja_scrolled(shared_model, 0, 1, 1);
            }
            break;
        case Write::slot: preburst_models_ginja_slot(shared_model, 1, 7); break;
        }
        if (!preburst_distance_muted()) {
            ++unmuted;
            model_values(&seen_t[which], &seen_slot[which]);
            seen_unseen[which] = preburst_distance_marked();
        }
    }
};

void render_scroller(void* object) { static_cast<Scroller*>(object)->render(); }

// The probes' blocks, as a pool gives them.
alignas(32) unsigned char scroller_blocks[2][sizeof(Scroller)];

Scroller* make_scroller(int n, Write w, float x) {
    auto* s = ::new (static_cast<void*>(scroller_blocks[n])) Scroller(w, x, n);
    preburst_distance_block(scroller_blocks[n], sizeof scroller_blocks[n]);
    return s;
}

void drop_scrollers(int count) {
    for (int n = 0; n < count; ++n) {
        preburst_distance_block(scroller_blocks[n], 0);
        reinterpret_cast<Scroller*>(scroller_blocks[n])->~Scroller();
    }
    preburst_models_free(shared_model, sizeof shared_model);
}

// One tick of the probes at the widening: the game's updates, then the walk's renders through the seam, in order.
void scroller_tick(Scroller* const* probes, int count, float widening) {
    ++scroll_tick;
    for (int n = 0; n < count; ++n)
        probes[n]->step();
    preburst_distance_frame();
    preburst_distance_set_widening(widening);
    unmuted = 0;
    for (int n = 0; n < count; ++n) {
        seen_t[n] = -1;
        seen_slot[n] = -1;
        seen_unseen[n] = -1;
        preburst_distance_render(probes[n], 1, 1, render_scroller);
    }
}

} // namespace

int preburst_check_distance_model_writes() {
    if (!start())
        return 1;
    const float wide = 854.0f / 640.0f;
    int t = 0, slot = 0;
    // A scroll by the summed step, beside the edge: drawn at 16:9 at a step each 4 ticks, the game's values untouched
    // while the game hides it; then on the game's screen the game's own scroll takes the summed steps at once, where
    // the drawing already was.
    scroll_tick = 0;
    Scroller* summed = make_scroller(0, Write::summed, 90.0f);
    for (int k = 1; k <= 24; ++k) {
        scroller_tick(&summed, 1, wide);
        CHECK(unmuted == 1);
        CHECK(seen_t[0] == k / 4);
        model_values(&t, &slot);
        CHECK(t == 0);
    }
    summed->position.x = 0.0f;
    for (int k = 25; k <= 32; ++k) {
        scroller_tick(&summed, 1, wide);
        CHECK(unmuted == 1);
        CHECK(seen_t[0] == k / 4);
        model_values(&t, &slot);
        CHECK(t == k / 4);
    }
    drop_scrollers(1);
    // A scroll gated by a global, drawn first by the drawing alone and then by the game: once a tick, the game's.
    scroll_tick = 0;
    scroll_gate = 0;
    Scroller* gated[2] = {make_scroller(0, Write::gated, 90.0f), make_scroller(1, Write::gated, 0.0f)};
    for (int k = 1; k <= 8; ++k) {
        scroller_tick(gated, 2, wide);
        CHECK(unmuted == 2);
        CHECK(seen_t[0] == k);
        CHECK(seen_t[1] == k);
        model_values(&t, &slot);
        CHECK(t == k);
    }
    drop_scrollers(2);
    // A texture index set by the drawing alone: drawn, and not the game's.
    scroll_tick = 0;
    Scroller* slotted = make_scroller(0, Write::slot, 90.0f);
    scroller_tick(&slotted, 1, wide);
    CHECK(unmuted == 1);
    CHECK(seen_slot[0] == 7);
    model_values(&t, &slot);
    CHECK(slot == -1);
    drop_scrollers(1);
    // A texture index set by a probe kept for the reach alone, beside the 4:3 side, whose writes are tried again with
    // its draws muted, and asks the test again: its draws are kept for their light alone, and those of the probe on the
    // screen after it seen, as is the frame after the tick.
    scroll_tick = 0;
    preburst_distance_set_reach(50.0f, 0.0f, nullptr);
    Scroller* reached[2] = {make_scroller(0, Write::slot, 130.0f), make_scroller(1, Write::slot, 0.0f)};
    scroller_tick(reached, 2, 1.0f);
    CHECK(unmuted == 2);
    CHECK(seen_unseen[0] == 2);
    CHECK(seen_unseen[1] == 0);
    CHECK(preburst_distance_marked() == 0);
    preburst_distance_set_reach(-1.0f, 0.0f, nullptr);
    drop_scrollers(2);
    sl_shutdown();
    if (failures == 0)
        std::printf("preburst_distance_model_writes: passed\n");
    return failures != 0;
}

int preburst_check_distance_edges() {
    if (!start())
        return 1;
    const float wide = 854.0f / 640.0f; // 16:9 on the game's 640 x 480: the display adds 107 on each side
    for (Test test : {Test::visibility, Test::detail, Test::point}) {
        const s16 shown = test == Test::detail ? 2 : test == Test::visibility ? 1 : 0;
        // Beside each edge, inside the added side (the near side of the radius at screen x -50 and 690): drawn once
        // and the game's run muted at 16:9, hidden at 4:3, the game's result the same.
        for (float x : {-90.0f, 90.0f}) {
            const Result at_wide = frame(test, x, wide);
            CHECK(at_wide.drawn == 1);
            CHECK(at_wide.renders == 2);
            CHECK(at_wide.same);
            CHECK(at_wide.kept == 0);
            if (test != Test::point)
                CHECK(at_wide.later == shown);
            const Result at_4_3 = frame(test, x, 1.0f);
            CHECK(at_4_3.drawn == 0);
            CHECK(at_4_3.renders == 1);
            CHECK(at_4_3.same);
            CHECK(at_4_3.kept == 0);
            CHECK(at_4_3.later == 0);
        }
        // Beyond the added side (screen x -299 and 939): hidden at either width, rendered once.
        for (float x : {-150.0f, 150.0f}) {
            for (float widening : {wide, 1.0f}) {
                const Result r = frame(test, x, widening);
                CHECK(r.drawn == 0);
                CHECK(r.renders == 1);
                CHECK(r.same);
                CHECK(r.kept == 0);
            }
        }
        // On the game's screen: drawn once at either width, the game's own answer.
        for (float widening : {wide, 1.0f}) {
            const Result r = frame(test, 0.0f, widening);
            CHECK(r.drawn == 1);
            CHECK(r.renders == 1);
            CHECK(r.same);
            if (test != Test::point)
                CHECK(r.kept == shown);
        }
    }
    // Outside a render the seam gives the game's answer whatever the widening: as the game's updates, its AI and its
    // sounds ask the same tests.
    preburst_distance_frame();
    preburst_distance_set_widening(wide);
    point = {-90.0f, 0.0f, -100.0f};
    CHECK(is_point_on_screen(&point, 400.0f, 1.0f) == 0);
    CHECK(preburst_distance_on_screen(nullptr, -50.0f, 0.0f, 640.0f) == 0);
    sl_shutdown();
    if (failures == 0)
        std::printf("preburst_distance_edges: passed\n");
    return failures != 0;
}

int preburst_check_distance_near_view() {
    if (!start())
        return 1;
    const float wide = 854.0f / 640.0f;
    struct Place {
        float x, z;     // where the probe stands: 0.79 |x| + 0.61 z outside the 4:3 side's plane, z outside the eye's
        float widening; // the display's
        float lights;   // the lights' reach, and the shadow's spread and way in radii (in the eye's space, the world's
        float share;    // here)
        float way[3];
        bool kept;      // whether the drawing keeps it
        int unseen;     // and only for the reach, its draws' mark: 1 unseen, 2 for their light alone
        float y = 0.0f; // above the view's centre: 0.87 y - 0.5 * 100 outside its top's plane
    };
    static const Place places[] = {
        {130.0f, -100.0f, 1.0f, 50.0f, 0.0f, {}, true, 2},  // 42 outside the right side: within the lights' 50 and 1
        {-130.0f, -100.0f, 1.0f, 50.0f, 0.0f, {}, true, 2}, // and the left
        {200.0f, -100.0f, 1.0f, 50.0f, 0.0f, {}, false, 0}, // 98 outside
        {0.0f, 30.0f, 1.0f, 50.0f, 0.0f, {}, true, 2},      // 30 behind the eye
        {0.0f, 80.0f, 1.0f, 50.0f, 0.0f, {}, false, 0},     // 80 behind
        // Its shadow thrown 40 radii from 30 behind the eye, into the view or away from it: within the throw either
        // way; 20, short of it but within a spread of 10 radii more, and short of it with none.
        {0.0f, 30.0f, 1.0f, 0.0f, 0.0f, {0.0f, 0.0f, -40.0f}, true, 1},
        {0.0f, 30.0f, 1.0f, 0.0f, 0.0f, {0.0f, 0.0f, 40.0f}, true, 1},
        {0.0f, 30.0f, 1.0f, 0.0f, 10.0f, {0.0f, 0.0f, -20.0f}, true, 1},
        {0.0f, 30.0f, 1.0f, 0.0f, 0.0f, {0.0f, 0.0f, -20.0f}, false, 0},
        // From 42 outside the right side, thrown 60 radii away from the view: within its throw, it may shade the view;
        // thrown 20 with the lights' 50, it may only light it.
        {130.0f, -100.0f, 1.0f, 0.0f, 0.0f, {60.0f, 0.0f, 0.0f}, true, 1},
        {130.0f, -100.0f, 1.0f, 50.0f, 0.0f, {20.0f, 0.0f, 0.0f}, true, 2},
        {130.0f, -100.0f, 1.0f, 0.0f, 0.0f, {0.0f, 20.0f, 0.0f}, false, 0},
        {0.0f, 0.5f, 1.0f, 50.0f, 0.0f, {}, true, 2}, // across the eye's plane at 4:3, the view the game's: for its
                                                      // light
        {0.0f, 0.5f, 1.0f, 0.0f, 0.0f, {0.0f, -2.0f, 0.0f}, true, 1}, // and for its shadow
        {0.0f, 0.5f, wide, 50.0f, 0.0f, {}, true, 0},                 // at 16:9 it may show
        {130.0f, -100.0f, 1.0f, 0.0f, 0.0f, {}, false, 0},            // no reach at 4:3: the game's
        {0.0f, 0.5f, 1.0f, 0.0f, 0.0f, {}, false, 0},
        {0.0f, 0.5f, wide, 0.0f, 0.0f, {}, true, 0}, // at 16:9 the sphere across the eye's plane
        {0.0f, 2.0f, wide, 0.0f, 0.0f, {}, false, 0},
        {130.0f, -100.0f, 1.0f, 50.0f, 0.0f, {}, true, 2, 100.0f},   // and 37 above the top: within the lights' 50
        {130.0f, -100.0f, 1.0f, 50.0f, 0.0f, {}, false, 0, 160.0f},  // 89 above
        {130.0f, -100.0f, 1.0f, 50.0f, 0.0f, {}, false, 0, -160.0f}, // and below
    };
    for (Test test : {Test::visibility, Test::detail, Test::point}) {
        for (const Place& at : places) {
            preburst_distance_set_reach(at.lights, at.share, at.way);
            const Result r = frame(test, at.x, at.widening, at.z, at.y);
            CHECK(r.same);
            CHECK(r.kept == 0);
            CHECK(r.drawn == (at.kept ? 1 : 0));
            CHECK(r.renders == (at.kept ? 2 : 1));
            CHECK(r.unseen == at.unseen);
            CHECK(r.again == r.drawn);
            CHECK(r.again_unseen == r.unseen);
            // Behind the eye is nearer than the near detail's depth; beside the view, 100 deep, past it.
            if (at.kept && test != Test::point)
                CHECK(r.later == (test == Test::detail && at.z < 0.0f ? 2 : 1));
        }
    }
    // A sphere that bounds a drawing, swept by its shadow's way: 2 where the shadow falls into the view, 3 where only
    // the lights reach it, 1 where it may show at 16:9, and at 4:3, the view the game's, 2.
    struct Bounded {
        float x, z, widening, lights, share, way[3];
        int nearness;
        float y = 0.0f;
    };
    static const Bounded spheres[] = {
        {0.0f, 30.0f, 1.0f, 0.0f, 0.0f, {0.0f, 0.0f, -40.0f}, 2},  // 30 behind the eye, thrown 40 radii into the view
        {0.0f, 30.0f, 1.0f, 0.0f, 0.0f, {0.0f, 0.0f, 40.0f}, 0},   // and away from it
        {0.0f, 30.0f, 1.0f, 0.0f, 10.0f, {0.0f, 0.0f, -20.0f}, 2}, // 20, short of it but within a spread of 10 radii
        {0.0f, 30.0f, 1.0f, 0.0f, 0.0f, {0.0f, 0.0f, -20.0f}, 0},  // and with none
        {0.0f, 30.0f, 1.0f, 0.0f, 0.0f, {0.0f, -40.0f, 0.0f}, 0},  // down, beside the view behind the eye
        {130.0f, -100.0f, 1.0f, 0.0f, 0.0f, {-60.0f, 0.0f, 0.0f}, 2}, // 42 outside the right side, thrown toward it
        {130.0f, -100.0f, 1.0f, 0.0f, 0.0f, {60.0f, 0.0f, 0.0f}, 0},  // away
        {130.0f, -100.0f, 1.0f, 50.0f, 0.0f, {60.0f, 0.0f, 0.0f}, 3}, // away, within the lights' 50
        {130.0f, -100.0f, 1.0f, 30.0f, 0.0f, {60.0f, 0.0f, 0.0f}, 0}, // and past their 30
        {0.0f, 0.5f, 1.0f, 0.0f, 0.0f, {0.0f, -2.0f, 0.0f}, 2},       // across the eye's plane at 4:3
        {0.0f, 0.5f, wide, 0.0f, 0.0f, {0.0f, -2.0f, 0.0f}, 1},       // and at 16:9
        // Elevated overhead caster above the frustum top whose downward light ray projects into the view: kept even
        // when one diameter-sweep is short, and culled when its downward ray misses horizontally.
        {0.0f, -100.0f, 1.0f, 0.0f, 0.0f, {0.0f, -20.0f, 0.0f}, 2, 140.0f},
        {180.0f, -100.0f, 1.0f, 0.0f, 0.0f, {0.0f, -20.0f, 0.0f}, 0, 140.0f},
    };
    for (const Bounded& at : spheres) {
        preburst_distance_set_reach(at.lights, at.share, at.way);
        Probe* probe = ::new (static_cast<void*>(block)) Probe(Test::sphere, at.x, at.z, at.y);
        preburst_distance_block(block, sizeof block);
        preburst_distance_frame();
        preburst_distance_set_widening(at.widening);
        nearness = -1;
        preburst_distance_render(probe, 1, 1, render_probe);
        CHECK(nearness == at.nearness);
        // Outside a render, the game's 0.
        probe->render();
        CHECK(nearness == 0);
        preburst_distance_block(block, 0);
        probe->~Probe();
    }
    // Overhead objects above the frustum top are kept for downward reflections even when shadows and lights are off,
    // while overhead objects horizontally outside the view remain culled.
    {
        preburst_distance_set_reach(-1.0f, 0.0f, nullptr);
        sl_setting refl_setting = sl_settings_find("sonar.video.reflections");
        if (!refl_setting.id) {
            sl_setting_desc refl{};
            refl.struct_size = sizeof refl;
            refl.key = "sonar.video.reflections";
            refl.type = SL_SETTING_STRING;
            refl.default_string = "off";
            CHECK(sl_settings_register(&refl, &refl_setting) == SL_OK);
        }
        CHECK(sl_settings_set_string(refl_setting, "rays") == SL_OK);
        // Overhead objects above the frustum top are kept for downward reflections even when shadows and lights are
        // off, objects within the proportional 360-degree reflection radius behind/beside the camera stay kept for
        // wall/floor reflections, while far-off horizontal objects remain culled.
        for (const auto& c : std::initializer_list<std::pair<float, int>>{{0.0f, 2}, {180.0f, 0}}) {
            Probe* probe = ::new (static_cast<void*>(block)) Probe(Test::sphere, c.first, -100.0f, 140.0f);
            preburst_distance_block(block, sizeof block);
            preburst_distance_frame();
            preburst_distance_set_widening(1.0f);
            nearness = -1;
            preburst_distance_render(probe, 1, 1, render_probe);
            CHECK(nearness == c.second);
            preburst_distance_block(block, 0);
            probe->~Probe();
        }
        // Nearby object behind the camera (within 9*r; Probe radius is 1) is kept for reflections on visible
        // walls/floors/probe, while a distant object behind the camera remains culled.
        for (const auto& c : std::initializer_list<std::pair<float, int>>{{5.0f, 2}, {40.0f, 0}}) {
            Probe* probe = ::new (static_cast<void*>(block)) Probe(Test::sphere, 3.0f, c.first, 4.0f);
            preburst_distance_block(block, sizeof block);
            preburst_distance_frame();
            preburst_distance_set_widening(1.0f);
            nearness = -1;
            preburst_distance_render(probe, 1, 1, render_probe);
            CHECK(nearness == c.second);
            preburst_distance_block(block, 0);
            probe->~Probe();
        }
        CHECK(sl_settings_set_string(refl_setting, "off") == SL_OK);
        // Elevated unbounded TObjBase actor high above the frustum casting a downward directional shadow stays kept
        // even when reflections are off.
        {
            const float down_way[3] = {0.0f, -20.0f, 0.0f};
            preburst_distance_set_reach(0.0f, 0.0f, down_way);
            const Result r = frame(Test::visibility, 0.0f, 1.0f, 20.0f, 140.0f);
            CHECK(r.drawn == 0); // straight down behind eye (z=+20) misses the view
            const float fwd_way[3] = {0.0f, -20.0f, -8.0f};
            preburst_distance_set_reach(0.0f, 0.0f, fwd_way);
            const Result r2 = frame(Test::visibility, 0.0f, 1.0f, 20.0f, 140.0f);
            CHECK(r2.drawn == 1);
            CHECK(r2.unseen == 1);
        }
    }
    // Outside a render the game's answer whatever the reach.
    preburst_distance_set_reach(50.0f, 0.0f, nullptr);
    preburst_distance_frame();
    point = {0.0f, 0.0f, 30.0f};
    CHECK(is_point_on_screen(&point, 400.0f, 1.0f) == 0);
    const float behind[3] = {0.0f, 0.0f, 30.0f};
    CHECK(preburst_distance_near(nullptr, behind, 1.0f) == 0);
    // What a hook drew for its light alone in a frame and gave none in any try is dark from the frame's end, but in one
    // frame of every 64, its try; what gave some is not, nor what was tried with no frame open.
    static const int keys[3] = {};
    preburst_frame_begin();
    CHECK(preburst_frame_open() != nullptr);
    preburst_distance_tried(&keys[0], 0);
    preburst_distance_tried(&keys[1], 0);
    preburst_distance_tried(&keys[1], 1);
    preburst_frame_end();
    preburst_distance_tried(&keys[2], 0);
    preburst_distance_frame();
    int dark = 0;
    for (int n = 0; n < 64; ++n) {
        dark += preburst_distance_dark(&keys[0]);
        CHECK(preburst_distance_dark(&keys[1]) == 0);
        CHECK(preburst_distance_dark(&keys[2]) == 0);
        preburst_distance_frame();
    }
    CHECK(dark == 63);
    preburst_distance_forget_dark();
    CHECK(preburst_distance_dark(&keys[0]) == 0);
    // A probe kept for its light alone whose draws gave none, this probe drawing nothing in sonarlib, is hidden from
    // the next frame on but for its try, and found again once its block is freed.
    preburst_distance_set_widening(1.0f);
    Probe* probe = ::new (static_cast<void*>(block)) Probe(Test::visibility, 130.0f, -100.0f, 0.0f);
    preburst_distance_block(block, sizeof block);
    int shown = 0;
    for (int n = 0; n < 65; ++n) {
        preburst_frame_begin();
        drawn = 0;
        preburst_distance_render(probe, 1, 1, render_probe);
        CHECK(n != 0 || drawn == 1);
        shown += drawn;
        preburst_frame_end();
    }
    CHECK(shown == 2);
    preburst_distance_block(block, 0);
    CHECK(preburst_distance_dark(block) == 0);
    probe->~Probe();

    // Split-screen tile boundary (preburst_distance_tile): an object drawn unseen for light/shadow reach in tile 0
    // clears its per-tile copy and unseen mark before tile 1 renders, so tile 1 sees it cleanly as visible.
    {
        const float way[3] = {0.0f, 0.0f, -60.0f};
        preburst_distance_set_reach(0.0f, 0.0f, way);
        preburst_distance_set_widening(1.0f);
        preburst_distance_frame();
        Probe* p = ::new (static_cast<void*>(block)) Probe(Test::visibility, 0.0f, 20.0f, 0.0f);
        preburst_distance_block(block, sizeof block);
        drawn = unseen = 0;
        preburst_distance_render(p, 1, 1, render_probe);
        CHECK(drawn == 1 && unseen == 1);
        preburst_distance_tile();
        p->position.z = -100.0f;
        drawn = unseen = 0;
        preburst_distance_render(p, 1, 1, render_probe);
        CHECK(drawn == 1 && unseen == 0);
        preburst_distance_block(block, 0);
        p->~Probe();
    }

    preburst_distance_set_reach(-1.0f, 0.0f, nullptr);
    sl_shutdown();
    if (failures == 0)
        std::printf("preburst_distance_near_view: passed\n");
    return failures != 0;
}
