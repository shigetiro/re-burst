// The lights and the fog the draws on the kits take (seam/gx_stubs.c and seam/lights.c, step 17f) on the null sink,
// through the game's own light and fog functions: TSceneDirectionalLight::render, the scene's light, with its own
// GXInitLightSpot and GXInitLightDistAttn, load_gx_light_slot, and apply_scene_fog with the scene's fog setters. The
// lights a draw takes are read back from the present's resolved frame. Each check runs in a process of its own, as the
// seams' state lives for the program: light_world_space, light_object_owners, light_spot_attn_kept and
// fog_from_scene (preburst_*).
#include "types.h"
#include "pso/object/TSceneDirectionalLight.h"
#include "pso/object/ambient/TObjLight_SceneLights.h"
#include "pso/render/GinjaView.h"
#include "pso/render/RenderSbssGlobals.h"
#include "pso/render/SceneFog.h"
#include "pso/render/TextureLoad.h"
#include "pso/render/gjLight.h"
#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/dev/render.h>
#include <sonar/render.h>
#include <sonar/sonar.h>

#include <cstdio>
#include <cstring>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_lights.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

bool start() {
    sl_init_desc init{};
    init.struct_size = sizeof init;
    init.app_name = "preburst_lights";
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

int finish(const char* name) {
    sl_shutdown();
    if (failures == 0)
        std::printf("preburst_%s: passed\n", name);
    return failures != 0;
}

float magnitude(float x) { return x < 0.0f ? -x : x; }
// Within `tolerance` of `want`, relative to want's size from 1 up.
bool near(float got, float want, float tolerance) {
    const float scale = magnitude(want) > 1.0f ? magnitude(want) : 1.0f;
    return magnitude(got - want) <= tolerance * scale;
}

// The camera, through the game's seam, which writes the look-at into *current_matrix, as the scene's render does
// before its lights' (seam/view.c).
GC_Mtx camera_matrix;
Vec eye;
void look(float x, float y, float z) {
    current_matrix = &camera_matrix;
    eye = {x, y, z};
    const Vec target = {0.0f, 0.0f, 0.0f}, up = {0.0f, 1.0f, 0.0f};
    set_camera_look_at(&eye, &target, &up);
}

// A light the game's scene light placed: along `unit` from the eye, far out against it. The game normalizes the
// light's direction by frsqrte's estimate, about 12 bits (override/normalize_vector.cpp), so the direction GX holds
// is along the light's to 1e-5 and of a length within 2^-11 of 1; the place is the eye plus 1e8 times that.
void check_sun(const sl_mat34& world, const float unit[3], int line) {
    const float* x = &eye.x;
    float length = 0.0f;
    for (int i = 0; i < 3; i++)
        length += world.m[i][2] * world.m[i][2];
    length = sqrtf(length);
    check(magnitude(length - 1.0f) <= 1.0f / 2048.0f, "the direction's length", line);
    for (int i = 0; i < 3; i++) {
        // GXInitLightDir's stored direction, the light's negated, along the z axis.
        check(length > 0.0f && near(world.m[i][2] / length, -unit[i], 1e-5f), "the direction", line);
        // To 1e-6 of the light's distance: a float there is good to 8.
        check(magnitude(world.m[i][3] - (x[i] + 1e8f * world.m[i][2])) <= 100.0f, "the place", line);
    }
}

// The scene's light, as the map's light entry sets it up (init_map_lights): along `direction`, normalized, in `rgb`.
void scene_light(Vec direction, float r, float g, float b) {
    const float length = sqrtf(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
    scene_light_state.direction = {direction.x / length, direction.y / length, direction.z / length};
    set_scene_light_color(r, g, b);
}

// The lights of `mask` a draw takes now, in the camera's view.
uint32_t draw(uint32_t mask, sl_light lights[8]) {
    preburst_frame_begin();
    return preburst_lights_record(mask, preburst_view_current_camera(), lights);
}

// The frame ended as the game's copy ends it, resolved by the present.
bool end_frame(sl_resolved_frame& r) {
    preburst_frame_end();
    r = sl_resolved_frame{};
    if (sl_render_present_resolved(1.0f, &r) != SL_OK) {
        CHECK(!"sl_render_present_resolved");
        return false;
    }
    return true;
}

// The resolved frame's light for a handle the frame gave, and its transform's world matrix.
const sl_light_desc* light_of(const sl_resolved_frame& r, sl_light light, sl_mat34* world) {
    const uint32_t n = sl_frame_number(light.id);
    if (light.id == 0 || n == 0 || n > r.light_count)
        return nullptr;
    const sl_light_desc* desc = &r.lights[n - 1];
    const uint32_t x = sl_frame_number(desc->xform.id);
    if (x == 0 || x > r.xform_count)
        return nullptr;
    *world = r.xforms[x - 1];
    return desc;
}

} // namespace

// The scene's light, which TSceneDirectionalLight::render turns to the camera's view and loads into slot 0, sits in the
// world where the game put it, far out against the light's direction from the eye, and along the direction GX stores,
// so core, which takes both through the draw's view, lights as GX lights in the game's eye space. A point light the
// game places in eye space (GXInitLightPos of a world point through the view) comes back at its world point. A light
// that holds through the frame is one light of the frame; one changed between draws is one for each value, the first
// taken again when the game loads it again. The camera moved, the world's light is the same.
int preburst_check_light_world_space() {
    if (!start())
        return 1;
    light_position_distance = 100000000.0f; // ChunkMaterialState's
    const Vec direction = {3.0f, -4.0f, 0.0f};
    const float unit[3] = {0.6f, -0.8f, 0.0f};
    look(20.0f, 10.0f, 50.0f);
    scene_light(direction, 1.0f, 0.5f, 0.25f);
    TSceneDirectionalLight light(nullptr);
    light.render();

    // Slot 1: a point light at a world point, in eye space through the camera, as the game's point lights place theirs.
    const Vec point = {100.0f, 25.0f, -300.0f};
    Vec in_eye;
    PSMTXMultVec(camera_matrix, &point, &in_eye);
    GXInitLightPos(&gx_light_objects[1], in_eye.x, in_eye.y, in_eye.z);
    GXInitLightColor(&gx_light_objects[1], GXColor{10, 20, 30, 40});
    load_gx_light_slot(1);

    sl_light first[8], again[8];
    CHECK(draw(3, first) == 2);
    CHECK(first[0].id != 0 && first[1].id != 0 && first[0].id != first[1].id);
    CHECK(draw(1, again) == 1);
    CHECK(again[0].id == first[0].id);
    // A mask of light 1 alone fills slot 0 with no light.
    CHECK(draw(2, again) == 2);
    CHECK(again[0].id == 0 && again[1].id == first[1].id);
    sl_resolved_frame r;
    if (!end_frame(r))
        return finish("light_world_space");
    CHECK(r.light_count == 2);
    sl_mat34 world;
    const sl_light_desc* sun = light_of(r, first[0], &world);
    CHECK(sun != nullptr);
    if (sun != nullptr) {
        check_sun(world, unit, __LINE__);
        const uint8_t rgba[4] = {255, 127, 63, 255};
        CHECK(std::memcmp(sun->color, rgba, 4) == 0);
    }
    const sl_light_desc* lamp = light_of(r, first[1], &world);
    CHECK(lamp != nullptr);
    if (lamp != nullptr) {
        CHECK(near(world.m[0][3], point.x, 1e-5f) && near(world.m[1][3], point.y, 1e-5f) &&
              near(world.m[2][3], point.z, 1e-5f));
        const uint8_t rgba[4] = {10, 20, 30, 40};
        CHECK(std::memcmp(lamp->color, rgba, 4) == 0);
    }

    // Changed between draws: a light for each value, the first's taken again.
    preburst_gx_light_counts before;
    preburst_gx_light_get_counts(&before);
    sl_light a[8], b[8], c[8];
    CHECK(draw(1, a) == 1);
    set_scene_light_color(0.0f, 1.0f, 0.0f);
    light.render();
    CHECK(draw(1, b) == 1);
    set_scene_light_color(1.0f, 0.5f, 0.25f);
    light.render();
    CHECK(draw(1, c) == 1);
    CHECK(a[0].id != 0 && b[0].id != 0 && a[0].id != b[0].id && c[0].id == a[0].id);
    if (!end_frame(r))
        return finish("light_world_space");
    CHECK(r.light_count == 2);
    preburst_gx_light_counts after;
    preburst_gx_light_get_counts(&after);
    CHECK(after.between == before.between + 1);
    CHECK(after.values == before.values + 3);
    const sl_light_desc* green = light_of(r, b[0], &world);
    CHECK(green != nullptr && green->color[0] == 0 && green->color[1] == 255 && green->color[2] == 0);

    // The camera moved: the game's eye-space light is another, the world's along the same direction, far out from the
    // new eye.
    look(-200.0f, 60.0f, 10.0f);
    light.render();
    CHECK(draw(1, a) == 1);
    if (!end_frame(r))
        return finish("light_world_space");
    sun = light_of(r, a[0], &world);
    CHECK(sun != nullptr);
    if (sun != nullptr)
        check_sun(world, unit, __LINE__);
    preburst_lights_counts counts;
    preburst_lights_get_counts(&counts);
    CHECK(counts.lights == 5 && counts.refused == 0);
    return finish("light_world_space");
}

// A light is the game's object's that takes it (seam/objects.cpp): two objects each place a point light in slot 1 and
// take it; the next tick the other takes its own first, each light moved 1 along x. Halfway between the ticks each
// light lies halfway along its own way, none snapped.
int preburst_check_light_object_owners() {
    if (!start())
        return 1;
    look(0.0f, 10.0f, 50.0f);
    static char one, two;
    const auto take = [](const void* object, float x, sl_light lights[8]) {
        const Vec point = {x, 0.0f, 0.0f};
        Vec in_eye;
        PSMTXMultVec(camera_matrix, &point, &in_eye);
        GXInitLightPos(&gx_light_objects[1], in_eye.x, in_eye.y, in_eye.z);
        GXInitLightColor(&gx_light_objects[1], GXColor{255, 255, 255, 255});
        load_gx_light_slot(1);
        preburst_object_begin(object);
        const uint32_t n = draw(2, lights);
        preburst_object_end();
        return n;
    };
    sl_light a[8], b[8];
    CHECK(take(&one, 0.0f, a) == 2 && take(&two, 100.0f, b) == 2);
    CHECK(a[1].id != 0 && b[1].id != 0 && a[1].id != b[1].id);
    sl_resolved_frame r;
    if (!end_frame(r))
        return finish("light_object_owners");
    CHECK(r.light_count == 2);

    CHECK(take(&two, 101.0f, b) == 2 && take(&one, 1.0f, a) == 2);
    preburst_frame_end();
    r = sl_resolved_frame{};
    CHECK(sl_render_present_resolved(0.5f, &r) == SL_OK);
    CHECK(r.light_count == 2);
    const sl_light* taken[2] = {&a[1], &b[1]};
    const float want[2] = {0.5f, 100.5f};
    for (int i = 0; i < 2; i++) {
        const uint32_t n = sl_frame_number(taken[i]->id);
        CHECK(n != 0 && n <= r.light_count);
        if (n == 0 || n > r.light_count)
            continue;
        const uint32_t x = sl_frame_number(r.lights[n - 1].xform.id);
        CHECK(x != 0 && x <= r.xform_count);
        if (x == 0 || x > r.xform_count)
            continue;
        CHECK(r.snaps[x - 1] == SL_SNAP_NONE && r.xform_history[x - 1] == 1);
        CHECK(near(r.xforms[x - 1].m[0][3], want[i], 1e-4f));
    }
    return finish("light_object_owners");
}

// The scene's light keeps the spot and distance attenuation of TSceneDirectionalLight::render's own GXInitLightSpot
// and GXInitLightDistAttn, a cutoff of 180 degrees and no attenuation, over the values slot 0 was loaded with before;
// and a light the SDK's functions set up reaches the frame with the SDK's coefficients.
int preburst_check_light_spot_attn_kept() {
    if (!start())
        return 1;
    light_position_distance = 100000000.0f;
    look(0.0f, 10.0f, 50.0f);
    scene_light({0.0f, -1.0f, 0.0f}, 1.0f, 1.0f, 1.0f);
    TSceneDirectionalLight light(nullptr);

    // Slot 0 first with a spot and a distance attenuation of its own.
    GXInitLightSpot(&gx_light_objects[0], 30.0f, GX_SP_COS);
    GXInitLightDistAttn(&gx_light_objects[0], 100.0f, 0.5f, GX_DA_MEDIUM);
    load_gx_light_slot(0);
    sl_light before[8];
    CHECK(draw(1, before) == 1);

    // Then the scene's light, and slot 1 with the SDK's squared cosine and steep attenuation.
    light.render();
    GXInitLightPos(&gx_light_objects[1], 0.0f, 0.0f, -10.0f);
    GXInitLightDir(&gx_light_objects[1], 0.0f, 0.0f, -1.0f);
    GXInitLightSpot(&gx_light_objects[1], 45.0f, GX_SP_COS2);
    GXInitLightDistAttn(&gx_light_objects[1], 200.0f, 0.25f, GX_DA_STEEP);
    GXInitLightColor(&gx_light_objects[1], GXColor{255, 255, 255, 255});
    load_gx_light_slot(1);
    sl_light after[8];
    CHECK(draw(3, after) == 2);
    CHECK(after[0].id != before[0].id);
    sl_resolved_frame r;
    if (!end_frame(r))
        return finish("light_spot_attn_kept");
    sl_mat34 world;
    const sl_light_desc* old = light_of(r, before[0], &world);
    CHECK(old != nullptr);
    if (old != nullptr) {
        // GX_SP_COS at 30 degrees and GX_DA_MEDIUM at 100 with a brightness of 0.5.
        const float cr = 0.8660254f;
        CHECK(near(old->angle_attenuation[0], -cr / (1.0f - cr), 1e-5f));
        CHECK(near(old->angle_attenuation[1], 1.0f / (1.0f - cr), 1e-5f));
        CHECK(old->angle_attenuation[2] == 0.0f);
        CHECK(old->distance_attenuation[0] == 1.0f);
        CHECK(near(old->distance_attenuation[1], 0.25f / 50.0f, 1e-6f));
        CHECK(near(old->distance_attenuation[2], 0.25f / 5000.0f, 1e-6f));
    }
    const sl_light_desc* sun = light_of(r, after[0], &world);
    CHECK(sun != nullptr);
    if (sun != nullptr) {
        CHECK(sun->angle_attenuation[0] == 1.0f && sun->angle_attenuation[1] == 0.0f &&
              sun->angle_attenuation[2] == 0.0f);
        CHECK(sun->distance_attenuation[0] == 1.0f && sun->distance_attenuation[1] == 0.0f &&
              sun->distance_attenuation[2] == 0.0f);
    }
    const sl_light_desc* spot = light_of(r, after[1], &world);
    CHECK(spot != nullptr);
    if (spot != nullptr) {
        const float cr = 0.70710677f;
        CHECK(spot->angle_attenuation[0] == 0.0f);
        CHECK(near(spot->angle_attenuation[1], -cr / (1.0f - cr), 1e-5f));
        CHECK(near(spot->angle_attenuation[2], 1.0f / (1.0f - cr), 1e-5f));
        CHECK(spot->distance_attenuation[0] == 1.0f && spot->distance_attenuation[1] == 0.0f);
        CHECK(near(spot->distance_attenuation[2], 0.75f / (0.25f * 200.0f * 200.0f), 1e-6f));
        // The camera's eye at (0, 10, 50) looking at the origin: 10 ahead of it toward the origin, and the direction
        // GXInitLightDir stores, the light's negated, back along the view.
        const float length = sqrtf(10.0f * 10.0f + 50.0f * 50.0f);
        const float ahead[3] = {0.0f, -10.0f / length, -50.0f / length};
        for (int i = 0; i < 3; i++) {
            CHECK(near(world.m[i][3], (i == 1 ? 10.0f : i == 2 ? 50.0f : 0.0f) + 10.0f * ahead[i], 1e-5f));
            CHECK(near(world.m[i][2], -ahead[i], 1e-5f));
        }
    }
    return finish("light_spot_attn_kept");
}

// The scene's fog, as apply_scene_fog hands GX the scene's type, distances, color and projection planes, reaches a
// draw as core's: GX's linear function, and values by which core's fog, at the depth GX's perspective gives a point
// at the fog's start and end distances, starts and ends there. The exponential functions keep their numbers;
// disabled, the fog is none. The range adjustment TFogCtrl::apply_fog_entry sets reaches the draw with its center and
// its table in the order core reads it.
int preburst_check_fog_from_scene() {
    if (!start())
        return 1;
    const float near_z = 10.0f, far_z = 10000.0f, start_z = 100.0f, end_z = 1000.0f;
    scene_projection_state.near_z = near_z;
    scene_projection_state.far_z = far_z;
    set_scene_fog_color(0x80A0C0FFu);
    set_scene_fog_distances(start_z, end_z);
    set_scene_fog_type(GX_FOG_PERSP_LIN);
    enable_scene_fog();
    apply_scene_fog();
    uint8_t fog = 0xFF, range = 0xFF;
    sl_combiner_params params{};
    preburst_fog_for_draw(&fog, &range, &params);
    CHECK(fog == SL_FOG_LINEAR);
    CHECK(range == 0);
    CHECK(params.fog_color[0] == 0x80 && params.fog_color[1] == 0xA0 && params.fog_color[2] == 0xC0);
    // Core's fog distance at a point `distance` ahead (sl_combiner_desc): its depth in 24 bits is GX's perspective's,
    // far / (far - near) * (1 - near / distance), and the distance is a * 2^24 / (b_magnitude - (z >> b_shift)) - c.
    const auto fog_at = [&](float distance) {
        const double depth = far_z / (double)(far_z - near_z) * (1.0 - near_z / (double)distance);
        const uint32_t z = (uint32_t)(depth * 16777215.0 + 0.5);
        return params.fog_a * 16777216.0 / ((double)params.fog_b_magnitude - (double)(z >> params.fog_b_shift)) -
               params.fog_c;
    };
    CHECK(magnitude((float)fog_at(start_z)) < 0.01f);
    CHECK(magnitude((float)fog_at(end_z) - 1.0f) < 0.01f);
    CHECK(magnitude((float)fog_at(550.0f) - 0.5f) < 0.01f);

    set_scene_fog_type(GX_FOG_PERSP_EXP2);
    apply_scene_fog();
    preburst_fog_for_draw(&fog, &range, &params);
    CHECK(fog == SL_FOG_EXP2);
    disable_scene_fog();
    apply_scene_fog();
    preburst_fog_for_draw(&fog, &range, &params);
    CHECK(fog == SL_FOG_NONE);

    // TFogCtrl::apply_fog_entry's range adjustment, of the scene's projection.
    float projection[4][4] = {{1.299f, 0, 0, 0}, {0, 1.732f, 0, 0}, {0, 0, -0.001f, -10.01f}, {0, 0, -1, 0}};
    GXFogAdjTable table;
    GXInitFogAdjTable(&table, 640, projection);
    GXSetFogRangeAdj(1, 0x140, &table);
    preburst_fog_for_draw(&fog, &range, &params);
    CHECK(range == 1);
    CHECK(params.fog_range_center == 320);
    for (int i = 0; i < 10; i++)
        CHECK(params.fog_range_k[i] == table.r[i ^ 1]);
    CHECK(table.r[0] >= 256 && table.r[9] > table.r[0]);
    return finish("fog_from_scene");
}
