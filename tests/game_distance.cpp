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
#include "types.h"
#include "pso/camera/TCameraCtrl.h"
#include "pso/item/TItem.h"
#include "pso/object/base/TObjBase.h"
#include "pso/render/RenderSbssGlobals.h"
#include "pso/render/model_render_state.h"
#include "pso/system/task/TMainTask.h"
#include <dolphin/gx.h>

#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/render.h>
#include <sonar/sonar.h>

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <new>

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
enum class Test { visibility, detail, point };

int drawn;   // the draws the drawing made: the tests' answers of a render whose draws are not muted
int renders; // the game's renders of the probes, muted or not
Vec point;   // the point is_point_on_screen is asked for, outside every block

// One of the game's objects whose render asks one of the game's tests whether it is in view, and draws when it is.
// What it counts lies outside its block, which the seam puts back. A render that draws advances rand and sets the
// material colour for the next draw, as the game's draws do, which the seam puts back as well.
struct Probe : TObjBase {
    Test test;
    Probe(Test t, float x) : TObjBase(nullptr), test(t) {
        position.x = x;
        position.y = 0.0f;
        position.z = -100.0f;
        point = position;
    }
    void render() override {
        ++renders;
        s32 shown = 0;
        switch (test) {
        case Test::visibility: shown = update_object_view_visibility(400.0f, 1.0f); break;
        case Test::detail: shown = classify_actor_view_detail(50.0f, 400.0f, 1.0f); break;
        case Test::point: shown = is_point_on_screen(&point, 400.0f, 1.0f); break;
        }
        if (shown != 0)
            model_material_color.a += 1.0f;
        if (shown != 0 && !preburst_distance_muted()) {
            ++drawn;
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
    // The game's projection and viewport, as set_perspective_projection_from_fov and the camera's viewport set them
    // in GX's state, which project_world_to_screen reads.
    const float n = 1.0f, f = 21000.0f, y = 1.7320508f, x = y / (4.0f / 3.0f);
    float m[4][4] = {{x, 0, 0, 0}, {0, y, 0, 0}, {0, 0, -n / (f - n), -(f * n) / (f - n)}, {0, 0, -1, 0}};
    GXSetProjection(m, GX_PERSPECTIVE);
    GXSetViewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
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
    int drawn;   // the drawing's draws
    int renders; // the game's renders, muted or not
    s16 kept;    // the visibility the game keeps
    s16 later;   // the visibility the frame's later passes read
    bool same;   // the block's bytes, rand's state and the draw state as the game's own render leaves them
};

// A frame of the probe drawn at x by `test` with the display's widening, as the game's walk draws it.
Result frame(Test test, float x, float widening) {
    Probe* probe = ::new (static_cast<void*>(block)) Probe(test, x);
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
    probe = ::new (static_cast<void*>(block)) Probe(test, x);
    drawn = 0;
    renders = 0;
    preburst_distance_frame();
    preburst_distance_set_widening(widening);
    preburst_distance_render(probe, 1, 1, render_probe);
    Result r{};
    r.drawn = drawn;
    r.renders = renders;
    r.kept = probe->visibility;
    preburst_distance_drawn(probe, &probe->visibility, &r.later, sizeof r.later);
    r.same = std::memcmp(game, block, sizeof block) == 0 && *preburst_rand_state() == rand_game &&
             std::memcmp(&model_material_color, &color_game, sizeof color_game) == 0;
    *preburst_rand_state() = rand_before;
    model_material_color = color_before;

    preburst_distance_block(block, 0);
    probe->~Probe();
    return r;
}

} // namespace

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
