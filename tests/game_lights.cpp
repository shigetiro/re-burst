// The lights and the fog the draws on the kits take (seam/lights.c, step 17f) on the null sink, through the game's own
// light and fog functions: TSceneDirectionalLight::render, the scene's light, with its own spot and distance
// attenuation, load_gx_light_slot, apply_scene_fog with the scene's fog setters, and TFogCtrl::apply_fog_entry. The
// lights a draw takes are read back from the present's resolved frame. The lights' seam keeps the values the SDK
// computes, worked by hand, with its changes counted, and the channels' colors, and the fog's seam the fog's registers;
// and against the SDK's own GXLight.c and GXPixel.c, compiled as the oracles (tests/game_light_sdk.c,
// tests/game_fog_sdk.c), the light objects it writes are the SDK's bytes, the slots it loads hold what the hardware's
// light registers would, the channels' registers are the SDK's, and the fog's registers and range table are the SDK's.
// Each check runs in a process of its own, as the seams' state lives for the program: light_world_space,
// light_object_owners, light_spot_attn_kept, light_kept, light_counted, channel_colors, light_sdk, fog_from_scene,
// fog_kept and fog_sdk (preburst_*).
#include "types.h"
#include "pso/object/TSceneDirectionalLight.h"
#include "pso/object/ambient/TObjLight_SceneLights.h"
#include "pso/render/TFogCtrl.h"
#include "pso/system/scene/OfflineGameScene.h"
#include "ginja/GinjaView.h"
#include "ginja/RenderSbssGlobals.h"
#include "ginja/SceneFog.h"
#include "ginja/TextureLoad.h"
#include "ginja/gjLight.h"
#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/dev/render.h>
#include <sonar/fmt/gx/fog.h>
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
        // The stored direction, the light's negated as GXInitLightDir stores it, along the z axis.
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
// game places in eye space (the position of a world point through the view) comes back at its world point. A light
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
    preburst_light_position(&gx_light_objects[1], in_eye.x, in_eye.y, in_eye.z);
    preburst_light_color(&gx_light_objects[1], 10, 20, 30, 40);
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
    preburst_lights_counts before;
    preburst_lights_get_counts(&before);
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
    preburst_lights_counts after;
    preburst_lights_get_counts(&after);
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
        preburst_light_position(&gx_light_objects[1], in_eye.x, in_eye.y, in_eye.z);
        preburst_light_color(&gx_light_objects[1], 255, 255, 255, 255);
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

// The scene's light keeps the spot and distance attenuation of TSceneDirectionalLight::render's own, a cutoff of 180
// degrees and no attenuation, over the values slot 0 was loaded with before; and a light set up as the SDK's functions
// set one up reaches the frame with the SDK's coefficients.
int preburst_check_light_spot_attn_kept() {
    if (!start())
        return 1;
    light_position_distance = 100000000.0f;
    look(0.0f, 10.0f, 50.0f);
    scene_light({0.0f, -1.0f, 0.0f}, 1.0f, 1.0f, 1.0f);
    TSceneDirectionalLight light(nullptr);

    // Slot 0 first with a spot and a distance attenuation of its own.
    preburst_light_spot(&gx_light_objects[0], 30.0f, GX_SP_COS);
    preburst_light_distance(&gx_light_objects[0], 100.0f, 0.5f, GX_DA_MEDIUM);
    load_gx_light_slot(0);
    sl_light before[8];
    CHECK(draw(1, before) == 1);

    // Then the scene's light, and slot 1 with the SDK's squared cosine and steep attenuation.
    light.render();
    preburst_light_position(&gx_light_objects[1], 0.0f, 0.0f, -10.0f);
    preburst_light_direction(&gx_light_objects[1], 0.0f, 0.0f, -1.0f);
    preburst_light_spot(&gx_light_objects[1], 45.0f, GX_SP_COS2);
    preburst_light_distance(&gx_light_objects[1], 200.0f, 0.25f, GX_DA_STEEP);
    preburst_light_color(&gx_light_objects[1], 255, 255, 255, 255);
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

// The SDK's own GXLight.c, compiled as the oracle (tests/game_light_sdk.c).
extern "C" {
void preburst_sdk_light_attn_k(void* object, float k0, float k1, float k2);
void preburst_sdk_light_spot(void* object, float cutoff, uint32_t function);
void preburst_sdk_light_distance(void* object, float ref_distance, float ref_brightness, uint32_t function);
void preburst_sdk_light_position(void* object, float x, float y, float z);
void preburst_sdk_light_direction(void* object, float x, float y, float z);
void preburst_sdk_light_color(void* object, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
uint32_t preburst_sdk_light_load(void* object, uint32_t light, uint8_t* command, uint32_t words[17]);
uint32_t preburst_sdk_channel_color(int material, uint32_t channel, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                                    uint8_t* command, uint32_t words[2]);
uint32_t preburst_sdk_channel_register(int material, uint32_t index);
int preburst_sdk_fog_set(uint32_t type, float startz, float endz, float nearz, float farz, uint8_t r, uint8_t g,
                         uint8_t b, uint32_t registers[5]);
void preburst_sdk_fog_table(uint16_t width, const float projection[4][4], uint16_t out[10]);
int preburst_sdk_fog_range(uint8_t enable, uint16_t center, const uint16_t table[10], uint32_t registers[6]);
}

namespace {

bool same_bits(const float* got, const float* want, int n) { return std::memcmp(got, want, n * sizeof(float)) == 0; }

uint32_t bits(float x) {
    uint32_t b;
    std::memcpy(&b, &x, sizeof b);
    return b;
}

// A slot's values against those worked by hand.
void check_slot(const preburst_light* slot, const uint8_t color[4], const float a[3], const float k[3],
                const float pos[3], const float dir[3], int line) {
    check(std::memcmp(slot->color, color, 4) == 0, "the color", line);
    check(same_bits(slot->angle_attenuation, a, 3), "the angle attenuation", line);
    check(same_bits(slot->distance_attenuation, k, 3), "the distance attenuation", line);
    check(same_bits(slot->position, pos, 3), "the position", line);
    check(same_bits(slot->direction, dir, 3), "the direction", line);
}

// A channel's register, red in the top byte, from preburst_channel_colors' bytes.
uint32_t channel_register(const uint8_t color[4]) {
    return (uint32_t)color[0] << 24 | (uint32_t)color[1] << 16 | (uint32_t)color[2] << 8 | color[3];
}

} // namespace

// The lights' seam keeps what the SDK computes into a light object, worked by hand: the spot's and the distance's
// functions, a cutoff out of (0, 90], a brightness out of (0, 1) and a negative distance each turning theirs off, and
// the direction kept negated. A load leaves the object in its bit's slot, GX_LIGHT_NULL's in slot 0, and a load of the
// same values changes nothing.
int preburst_check_light_kept() {
    if (!start())
        return 1;
    preburst_lights_counts before;
    preburst_lights_get_counts(&before);
    GXLightObj light;
    std::memset(&light, 0, sizeof light);
    preburst_light_spot(&light, 180.0f, GX_SP_COS);
    preburst_light_distance(&light, 100.0f, 0.5f, GX_DA_GENTLE);
    preburst_light_position(&light, 1.0f, 2.0f, 3.0f);
    preburst_light_direction(&light, 0.0f, 0.5f, 1.0f);
    preburst_light_color(&light, 10, 20, 30, 40);
    preburst_light_load(&light, GX_LIGHT3);
    const uint8_t color[4] = {10, 20, 30, 40};
    const float off[3] = {1.0f, 0.0f, 0.0f};
    const float gentle[3] = {1.0f, 0.01f, 0.0f}; // (1 - 0.5) / (0.5 * 100)
    const float pos[3] = {1.0f, 2.0f, 3.0f};
    const float dir[3] = {-0.0f, -0.5f, -1.0f};
    const preburst_light* slot3 = preburst_light_slot(3);
    check_slot(slot3, color, off, gentle, pos, dir, __LINE__);
    CHECK(slot3->changes == 1);
    CHECK(preburst_light_slot(0)->changes == 0);
    CHECK(preburst_light_slot(8) == nullptr);
    preburst_light_load(&light, GX_LIGHT3);
    CHECK(slot3->changes == 1);

    preburst_light_distance(&light, 100.0f, 0.5f, GX_DA_MEDIUM);
    preburst_light_load(&light, GX_LIGHT3);
    const float medium[3] = {1.0f, 0.005f, 0.00005f};
    check_slot(slot3, color, off, medium, pos, dir, __LINE__);
    CHECK(slot3->changes == 2);
    preburst_light_distance(&light, 100.0f, 0.5f, GX_DA_STEEP);
    preburst_light_load(&light, GX_LIGHT3);
    const float steep[3] = {1.0f, 0.0f, 0.0001f};
    check_slot(slot3, color, off, steep, pos, dir, __LINE__);
    preburst_light_distance(&light, 100.0f, 1.0f, GX_DA_STEEP);
    preburst_light_load(&light, GX_LIGHT3);
    check_slot(slot3, color, off, off, pos, dir, __LINE__);
    preburst_light_distance(&light, -1.0f, 0.5f, GX_DA_GENTLE);
    preburst_light_load(&light, GX_LIGHT3);
    check_slot(slot3, color, off, off, pos, dir, __LINE__);
    preburst_light_attenuation(&light, 0.25f, 0.5f, 0.75f);
    preburst_light_load(&light, GX_LIGHT3);
    const float k[3] = {0.25f, 0.5f, 0.75f};
    check_slot(slot3, color, off, k, pos, dir, __LINE__);

    // The spot's functions, from the console's cosine of 60 degrees.
    const float c = 0.5f;
    const float d = (1.0f - c) * (1.0f - c);
    const struct {
        uint32_t function;
        float a[3];
    } spots[] = {{GX_SP_FLAT, {-1000.0f * c, 1000.0f, 0.0f}},
                 {GX_SP_COS, {-c / (1.0f - c), 1.0f / (1.0f - c), 0.0f}},
                 {GX_SP_COS2, {0.0f, -c / (1.0f - c), 1.0f / (1.0f - c)}},
                 {GX_SP_SHARP, {c * (c - 2.0f) / d, 2.0f / d, -1.0f / d}},
                 {GX_SP_RING1, {-4.0f * c / d, 4.0f * (1.0f + c) / d, -4.0f / d}},
                 {GX_SP_RING2, {1.0f - 2.0f * c * c / d, 4.0f * c / d, -2.0f / d}}};
    for (const auto& spot : spots) {
        preburst_light_spot(&light, 60.0f, spot.function);
        preburst_light_load(&light, GX_LIGHT3);
        for (int i = 0; i < 3; i++)
            CHECK(near(slot3->angle_attenuation[i], spot.a[i], 1e-5f));
    }
    preburst_light_spot(&light, 0.0f, GX_SP_SHARP);
    preburst_light_load(&light, GX_LIGHT3);
    check_slot(slot3, color, off, k, pos, dir, __LINE__);
    // A light other than GX_LIGHT0 to 7 loads into slot 0, as the SDK's does.
    preburst_light_load(&light, GX_LIGHT_NULL);
    CHECK(preburst_light_slot(0)->changes == 1);

    preburst_lights_counts after;
    preburst_lights_get_counts(&after);
    CHECK(after.inits - before.inits == 17);
    CHECK(after.loads - before.loads == 15);
    CHECK(after.changed - before.changed == 13); // the negative distance repeats the bright one
    return finish("light_kept");
}

// A slot's values drawn with in a frame: one is held, two or more change between draws; one loaded after the frame's
// last draw is neither, and held in the next frame a draw takes it in.
int preburst_check_light_counted() {
    if (!start())
        return 1;
    look(0.0f, 10.0f, 50.0f);
    sl_light lights[8];
    sl_resolved_frame r;
    preburst_lights_counts before;
    preburst_lights_get_counts(&before);
    GXLightObj light;
    std::memset(&light, 0, sizeof light);
    preburst_light_color(&light, 1, 1, 1, 1);
    // Slot 1: a value drawn with, then another drawn with: between, with 2 values.
    preburst_light_load(&light, GX_LIGHT1);
    draw(0, lights);
    preburst_light_color(&light, 2, 2, 2, 2);
    preburst_light_load(&light, GX_LIGHT1);
    // Slot 2: two values with no draw between them, the second drawn with: held.
    preburst_light_load(&light, GX_LIGHT2);
    preburst_light_color(&light, 3, 3, 3, 3);
    preburst_light_load(&light, GX_LIGHT2);
    draw(0, lights);
    // Slot 4: loaded after the frame's last draw.
    preburst_light_load(&light, GX_LIGHT4);
    if (!end_frame(r))
        return finish("light_counted");
    preburst_lights_counts after;
    preburst_lights_get_counts(&after);
    CHECK(after.held - before.held == 1);
    CHECK(after.between - before.between == 1);
    CHECK(after.values - before.values == 2);
    draw(0, lights);
    if (!end_frame(r))
        return finish("light_counted");
    preburst_lights_get_counts(&before);
    CHECK(before.held - after.held == 3);
    CHECK(before.between - after.between == 0);
    return finish("light_counted");
}

// The channels' colors start as GXInit leaves them, a black ambient and a white material, and each write sets its
// channel's register as GXSetChanAmbColor and GXSetChanMatColor do: a color channel keeps the alpha, an alpha channel
// sets the alpha alone, a channel with its alpha sets all four, and any other channel nothing.
int preburst_check_channel_colors() {
    if (!start())
        return 1;
    uint8_t ambient[2][4], material[2][4];
    preburst_channel_colors(ambient, material);
    for (int c = 0; c < 2; c++) {
        CHECK(channel_register(ambient[c]) == 0u);
        CHECK(channel_register(material[c]) == 0xFFFFFFFFu);
    }
    preburst_channel_ambient(GX_COLOR0, 1, 2, 3, 4);
    preburst_channel_ambient(GX_ALPHA0, 9, 9, 9, 5);
    preburst_channel_material(GX_COLOR1A1, 6, 7, 8, 9);
    preburst_channel_material(GX_ALPHA1, 0, 0, 0, 1);
    preburst_channel_ambient(GX_COLOR_NULL, 7, 7, 7, 7);
    preburst_channel_colors(ambient, material);
    CHECK(channel_register(ambient[0]) == 0x01020305u);
    CHECK(channel_register(ambient[1]) == 0u);
    CHECK(channel_register(material[0]) == 0xFFFFFFFFu);
    CHECK(channel_register(material[1]) == 0x06070801u);
    return finish("channel_colors");
}

// The lights' seam against the SDK's own GXLight.c: each init writes the light object's 64 bytes as the SDK's does,
// bit for bit, over every function and the values at and past each edge (cutoffs of 0 or less, 90 and over 90,
// distances below 0 and 0, brightnesses of 0 and 1, infinities and NaN), over an object's other bytes kept; a load of
// each light id leaves in the slot the SDK addresses the values it writes the hardware's light registers, and no other
// slot changes; and the channels' registers are the SDK's after GXInit's writes and after each write to every channel.
int preburst_check_light_sdk() {
    if (!start())
        return 1;
    GXLightObj seam, sdk;
    std::memset(&seam, 0xA5, sizeof seam);
    std::memcpy(&sdk, &seam, sizeof sdk);
    uint32_t inits = 0, differ = 0;
    const auto same = [&](const char* what, double x, double y, double z) {
        inits++;
        if (std::memcmp(&seam, &sdk, sizeof seam) != 0) {
            if (differ++ < 10)
                std::printf("game_lights.cpp: %s at %g %g %g: the object's bytes differ from the SDK's\n", what, x, y,
                            z);
            std::memcpy(&seam, &sdk, sizeof seam);
        }
    };
    const float inf = __builtin_inff(), nan = __builtin_nanf("");
    const float cutoffs[] = {-90.0f, -1.0f,   -0.0f, 0.0f,      1e-30f, 0.001f, 1.0f,   15.0f, 30.0f, 45.0f,
                             60.0f,  89.999f, 90.0f, 90.00001f, 91.0f,  180.0f, 360.0f, inf,   -inf,  nan};
    for (const float cutoff : cutoffs)
        for (uint32_t function = 0; function <= 8; function++) {
            preburst_light_spot(&seam, cutoff, function);
            preburst_sdk_light_spot(&sdk, cutoff, function);
            same("spot", cutoff, function, 0);
        }
    const float distances[] = {-1e6f, -1.0f, -0.0f, 0.0f, 1e-30f, 0.5f, 1.0f, 100.0f, 1e8f, inf, nan};
    const float brightnesses[] = {-1.0f, 0.0f, 1e-30f, 0.1f, 0.5f, 0.9f, 0.99999994f, 1.0f, 2.0f, nan};
    for (const float distance : distances)
        for (const float brightness : brightnesses)
            for (uint32_t function = 0; function <= 5; function++) {
                preburst_light_distance(&seam, distance, brightness, function);
                preburst_sdk_light_distance(&sdk, distance, brightness, function);
                same("distance", distance, brightness, function);
            }
    const float values[][3] = {{0.0f, 0.0f, 0.0f}, {-0.0f, 1.0f, -1.0f}, {1e8f, -1e-8f, 3.5f},
                               {inf, -inf, nan},   {0.6f, -0.8f, 0.0f},  {100000000.0f, 10000.0f, -2.0f}};
    for (const auto& v : values) {
        preburst_light_position(&seam, v[0], v[1], v[2]);
        preburst_sdk_light_position(&sdk, v[0], v[1], v[2]);
        same("position", v[0], v[1], v[2]);
        preburst_light_direction(&seam, v[0], v[1], v[2]);
        preburst_sdk_light_direction(&sdk, v[0], v[1], v[2]);
        same("direction", v[0], v[1], v[2]);
        preburst_light_attenuation(&seam, v[0], v[1], v[2]);
        preburst_sdk_light_attn_k(&sdk, v[0], v[1], v[2]);
        same("attenuation", v[0], v[1], v[2]);
    }
    const uint8_t colors[][4] = {{0, 0, 0, 0}, {255, 255, 255, 255}, {1, 2, 3, 4}, {0x80, 0x7F, 0xFE, 0x01}};
    for (const auto& c : colors) {
        preburst_light_color(&seam, c[0], c[1], c[2], c[3]);
        preburst_sdk_light_color(&sdk, c[0], c[1], c[2], c[3]);
        same("color", c[0], c[1], c[2]);
    }
    CHECK(differ == 0);
    CHECK(inits == 20 * 9 + 11 * 10 * 6 + 6 * 3 + 4);

    // Each light id's load, the object a new value each time so that each load changes its slot.
    const uint32_t ids[] = {GX_LIGHT0, GX_LIGHT1, GX_LIGHT2,     GX_LIGHT3, GX_LIGHT4, GX_LIGHT5,
                            GX_LIGHT6, GX_LIGHT7, GX_LIGHT_NULL, 3u,        0x100u,    0xFFFFFFFFu};
    uint32_t n = 0;
    for (const uint32_t id : ids) {
        n++;
        GXLightObj object;
        std::memset(&object, 0, sizeof object);
        preburst_light_color(&object, (uint8_t)(n * 17), (uint8_t)(n * 29), (uint8_t)(n * 43), (uint8_t)(n * 61));
        preburst_light_spot(&object, 10.0f * n, n % 7);
        preburst_light_distance(&object, 50.0f * n, 0.5f, n % 4);
        preburst_light_position(&object, 1.0f * n, -2.0f * n, 3.0f * n);
        preburst_light_direction(&object, 0.25f * n, 0.5f, -1.0f);
        uint32_t changes[8];
        for (uint32_t i = 0; i < 8; i++)
            changes[i] = preburst_light_slot(i)->changes;
        preburst_light_load(&object, id);
        uint8_t command = 0;
        uint32_t words[17] = {};
        CHECK(preburst_sdk_light_load(&object, id, &command, words) == 18);
        CHECK(command == 0x10);
        const uint32_t address = words[0] & 0xFFFFu;
        CHECK((words[0] & ~0xFFFFu) == 0xF0000u && address >= 0x600u && address < 0x680u && (address & 0xFu) == 0);
        const uint32_t slot = (address - 0x600u) >> 4;
        // GX_LIGHT0 to 7 are the bits 0 to 7; the SDK takes any other id as slot 0.
        uint32_t want = 0;
        for (uint32_t i = 0; i < 8; i++)
            if (id == 1u << i)
                want = i;
        CHECK(slot == want);
        for (uint32_t i = 0; i < 8; i++)
            CHECK(preburst_light_slot(i)->changes == changes[i] + (i == slot ? 1u : 0u));
        const preburst_light* loaded = preburst_light_slot(slot & 7u);
        CHECK(words[1] == 0 && words[2] == 0 && words[3] == 0);
        CHECK(channel_register(loaded->color) == words[4]);
        for (int i = 0; i < 3; i++) {
            CHECK(bits(loaded->angle_attenuation[i]) == words[5 + i]);
            CHECK(bits(loaded->distance_attenuation[i]) == words[8 + i]);
            CHECK(bits(loaded->position[i]) == words[11 + i]);
            CHECK(bits(loaded->direction[i]) == words[14 + i]);
        }
    }

    // The channels: GXInit's writes (GXInit.c, __GXInitGX) on the SDK's, the seam's own start.
    uint8_t command = 0;
    uint32_t words[2] = {};
    preburst_sdk_channel_color(0, GX_COLOR0A0, 0, 0, 0, 0, &command, words);
    preburst_sdk_channel_color(1, GX_COLOR0A0, 255, 255, 255, 255, &command, words);
    preburst_sdk_channel_color(0, GX_COLOR1A1, 0, 0, 0, 0, &command, words);
    preburst_sdk_channel_color(1, GX_COLOR1A1, 255, 255, 255, 255, &command, words);
    const auto registers_same = [&](int line) {
        uint8_t ambient[2][4], material[2][4];
        preburst_channel_colors(ambient, material);
        for (uint32_t c = 0; c < 2; c++) {
            check(channel_register(ambient[c]) == preburst_sdk_channel_register(0, c), "the ambient register", line);
            check(channel_register(material[c]) == preburst_sdk_channel_register(1, c), "the material register", line);
        }
    };
    registers_same(__LINE__);
    const uint32_t channels[] = {GX_COLOR0,   GX_COLOR1,   GX_ALPHA0, GX_ALPHA1,
                                 GX_COLOR0A0, GX_COLOR1A1, 6u,        GX_COLOR_NULL};
    uint32_t refused = 0;
    for (uint32_t i = 0; i < 64; i++) {
        const int is_material = (i / 8) & 1;
        const uint32_t channel = channels[(i + i / 8) % 8];
        const uint8_t r = (uint8_t)(i * 37 + 1), g = (uint8_t)(i * 53 + 2), b = (uint8_t)(i * 71 + 3),
                      a = (uint8_t)(i * 97 + 4);
        if (is_material)
            preburst_channel_material(channel, r, g, b, a);
        else
            preburst_channel_ambient(channel, r, g, b, a);
        const uint32_t writes = preburst_sdk_channel_color(is_material, channel, r, g, b, a, &command, words);
        registers_same(__LINE__);
        if (writes == 0) {
            refused++;
            continue;
        }
        CHECK(writes == 3 && command == 0x10);
        // The XF register the hardware reads, and the value: the seam's.
        const uint32_t index = (channel == GX_COLOR0 || channel == GX_ALPHA0 || channel == GX_COLOR0A0) ? 0u : 1u;
        CHECK(words[0] == 0x1000u + index + (is_material ? 12u : 10u));
        CHECK(words[1] == preburst_sdk_channel_register(is_material, index));
    }
    CHECK(refused == 16);
    return finish("light_sdk");
}

// The scene's fog, as apply_scene_fog hands the fog's seam the scene's type, distances, color and projection planes,
// reaches a draw as core's: GX's linear function, and values by which core's fog, at the depth GX's perspective gives
// a point at the fog's start and end distances, starts and ends there. The exponential functions keep their numbers;
// disabled, the fog is none. TFogCtrl::apply_fog_entry's fog reaches the draw linear in the entry's color, and its
// range adjustment, its width clamped to the frame's 640 about the center 320, or in a split screen to 320 about 160,
// with the SDK's table of the scene's projection in the order core reads it.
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

    // TFogCtrl::apply_fog_entry's fog and range adjustment, of the scene's projection, a full screen's then a split
    // one's.
    const float projection[4][4] = {{1.299f, 0, 0, 0}, {0, 1.732f, 0, 0}, {0, 0, -0.001f, -10.01f}, {0, 0, -1, 0}};
    std::memcpy(scene_projection_state.matrix, projection, sizeof projection);
    {
        TFogCtrl ctrl(nullptr, -1);
        for (int split = 0; split < 2; split++) {
            if (split != 0)
                set_view_count(2);
            ctrl.color = 0x11223344u; // ARGB
            ctrl.start = start_z;
            ctrl.end = end_z;
            ctrl.width = 700.0f;
            ctrl.apply_fog_entry();
            const float width = split != 0 ? 320.0f : 640.0f;
            CHECK(ctrl.width == width);
            preburst_fog_for_draw(&fog, &range, &params);
            CHECK(fog == SL_FOG_LINEAR);
            CHECK(params.fog_color[0] == 0x22 && params.fog_color[1] == 0x33 && params.fog_color[2] == 0x44);
            CHECK(range == 1);
            CHECK(params.fog_range_center == (split != 0 ? 160 : 320));
            uint16_t table[10];
            preburst_sdk_fog_table((uint16_t)width, projection, table);
            for (int i = 0; i < 10; i++)
                CHECK(params.fog_range_k[i] == table[i ^ 1]);
            CHECK(table[0] >= 256 && table[9] > table[0]);
        }
        reset_view_count();
    }
    return finish("fog_from_scene");
}

// The fog's seam keeps the registers the SDK computes, worked by hand from its arithmetic: A, B's mantissa and shift,
// C and the function from the scene's fog, the projection's bit cleared, so an orthographic type is its perspective
// one; equal distances' A 0, B 0.5 and C 0; a projection's range table, the range adjustment's center as its register
// holds it, center + 342 in 10 bits, and the table's registers kept while the adjustment is off. The same fog again is
// no change; the fogs, the ranges and the changes are counted.
int preburst_check_fog_kept() {
    if (!start())
        return 1;
    preburst_fog_init();
    const preburst_fog* fog = preburst_fog_state();
    CHECK(fog->function == 0);
    CHECK(fog->range == 0);
    preburst_fog_counts before;
    preburst_fog_get_counts(&before);
    const uint32_t changes = fog->changes;

    // A = 1001 / (1000 * 100), B = 1.001 = 0.5005 * 2^1, C = 0.1: A is scaled by 2^-(1 + 1), and A and C keep their top
    // 11 mantissa bits.
    preburst_fog_set(GX_FOG_PERSP_LIN, 10.0f, 110.0f, 1.0f, 1001.0f, 10, 20, 30);
    CHECK(fog->function == 2);
    CHECK(bits(fog->a) == 0x3B240000u); // 0x1.48p-9
    CHECK(bits(fog->c) == 0x3DCCC000u); // 0x1.998p-4
    CHECK(fog->b_magnitude == 4198513u);
    CHECK(fog->b_shift == 2u);
    CHECK(fog->color[0] == 10 && fog->color[1] == 20 && fog->color[2] == 30);
    CHECK(fog->changes - changes == 1u);
    preburst_fog_set(GX_FOG_PERSP_LIN, 10.0f, 110.0f, 1.0f, 1001.0f, 10, 20, 30);
    CHECK(fog->changes - changes == 1u);
    preburst_fog_set(GX_FOG_ORTHO_EXP2, 10.0f, 110.0f, 1.0f, 1001.0f, 10, 20, 30);
    CHECK(fog->function == 5u);
    preburst_fog_set(GX_FOG_PERSP_EXP, 5.0f, 5.0f, 1.0f, 1001.0f, 0, 0, 0);
    CHECK(bits(fog->a) == 0u && bits(fog->c) == 0u);
    CHECK(fog->b_magnitude == 4194319u);
    CHECK(fog->b_shift == 1u);

    // A projection with a near plane of 1 and x scaled by 1: at 640 wide, the table's i-th entry is 256 times
    // sqrt(1 + (0.1 (i + 1))^2), truncated.
    const float projection[4][4] = {{1.0f, 0.0f, 0.0f, 0.0f},
                                    {0.0f, 1.0f, 0.0f, 0.0f},
                                    {0.0f, 0.0f, -1.0f / 999.0f, -1000.0f / 999.0f},
                                    {0.0f, 0.0f, -1.0f, 0.0f}};
    const uint16_t want[10] = {257, 261, 267, 275, 286, 298, 312, 327, 344, 362};
    uint16_t table[10];
    preburst_fog_range_table(table, 640, projection);
    CHECK(std::memcmp(table, want, sizeof table) == 0);
    preburst_fog_range(1, 320, table);
    CHECK(fog->range == 1);
    CHECK(fog->range_center == 320);
    CHECK(std::memcmp(fog->range_k, want, sizeof want) == 0);
    preburst_fog_range(1, 700, table);
    CHECK(fog->range_center == -324);
    preburst_fog_range(0, 160, nullptr);
    CHECK(fog->range == 0);
    CHECK(fog->range_center == 160);
    CHECK(fog->range_k[9] == 362);

    preburst_fog_counts after;
    preburst_fog_get_counts(&after);
    CHECK(after.fogs - before.fogs == 4u);
    CHECK(after.fog_set - before.fog_set == 6u);
    CHECK(after.ranges - before.ranges == 3u);
    return finish("fog_kept");
}

namespace {

// A register's float, A's or C's, as the hardware reads it: sign, exponent and the mantissa's top 11 bits.
uint32_t register_float(uint32_t value) { return (value & 0xFFFFFu) << 12; }

bool register_nan(uint32_t value) { return (value >> 11 & 0xFFu) == 0xFFu && (value & 0x7FFu) != 0; }

// Whether GXSetFog compiled for this host is defined for the depths: B neither NaN nor below 0, so that the conversion
// of B's magnitude to unsigned is in range, and its shift from 0 to 30, so that 1 << shift is an int. (The console's
// slw and __cvt_fp2unsigned define the rest; sonarlib's fmt_gx_fog checks those from its instructions.)
bool sdk_fog_defined(float startz, float endz, float nearz, float farz) {
    float b = 0.5f;
    if (!(farz == nearz || endz == startz))
        b = farz / (farz - nearz);
    if (!(b >= 0.0f) || b > 3.0e38f)
        return false;
    int exponent = 0;
    while (b > 1.0) {
        b *= 0.5f;
        exponent++;
    }
    while (b > 0.0f && b < 0.5) {
        b *= 2.0f;
        exponent--;
    }
    return exponent + 1 >= 0 && exponent + 1 <= 30;
}

// Whether GXInitFogAdjTable compiled for this host is defined for entry i: 256 times the root of the entry's ratio
// below 2^32, so the conversion to unsigned is in range (a ratio of 2^40 at most leaves room to spare).
bool sdk_table_defined(uint16_t width, const float m[4][4], uint32_t i) {
    float near_z, side_x;
    if (0.0 == m[3][3]) {
        near_z = m[2][3] / (m[2][2] - 1.0f);
        side_x = (near_z * (1.0f + m[0][2])) / m[0][0];
    } else {
        near_z = (1.0f + m[2][3]) / m[2][2];
        side_x = -(m[0][3] - 1.0f) / m[0][0];
    }
    float x = (float)((i + 1) << 5);
    x *= 2.0f / width;
    x *= side_x;
    const float ratio = 1.0f + (x * x) / (near_z * near_z);
    return ratio >= 1.0f && ratio <= 0x1p40f;
}

} // namespace

// The fog's seam against the SDK's own GXPixel.c, the decomp's, compiled as the oracle (tests/game_fog_sdk.c): over
// every fog type, the fog's start, end, near and far each from negative through 0 to the largest, infinite and NaN,
// and colors, the four registers formats/gx computes are the first four GXSetFog writes, and the seam's fog is what the
// hardware reads of those and the color's; over widths from 0 to 65535 and perspective, off-center, degenerate and
// orthographic projections, the range table is GXInitFogAdjTable's; over enables, centers and tables, the registers
// are GXSetFogRangeAdj's, its table's left as they were for an enable of 0, and the seam's range what the hardware
// reads of them. Where the SDK compiled for this host is undefined and the console is not (a conversion to unsigned of
// a negative, NaN or too large value, an int shifted by 31 or more) the case is counted and left out, and a NaN's sign,
// negative from this host's arithmetic, positive from the console's, is not compared.
int preburst_check_fog_sdk() {
    if (!start())
        return 1;
    preburst_fog_init();
    const preburst_fog* fog = preburst_fog_state();
    uint32_t differ = 0;
    const auto differs = [&](const char* what, uint32_t index) {
        if (differ++ < 10)
            std::printf("game_lights.cpp: %s, case %u: not the SDK's\n", what, index);
    };

    // GXSetFog.
    const float inf = __builtin_inff(), nan = __builtin_nanf("");
    const float depths[] = {-1000.0f, -1.0f, -0.0f, 0.0f,   1e-30f, 0.1f, 1.0f, 10.0f,
                            100.0f,   1000.0f, 1e5f, 1e30f, 3e38f,  inf,  -inf, nan};
    const uint32_t types[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0xFF, 0xFFFFFFFFu};
    const uint32_t n_depths = sizeof depths / sizeof depths[0], n_types = sizeof types / sizeof types[0];
    uint32_t fogs = 0, fogs_undefined = 0, nans = 0;
    // Every four depths, the type stepping through its values as they do.
    for (uint32_t index = 0; index < n_depths * n_depths * n_depths * n_depths; index++) {
        const float startz = depths[index % n_depths], endz = depths[index / n_depths % n_depths];
        const float nearz = depths[index / (n_depths * n_depths) % n_depths];
        const float farz = depths[index / (n_depths * n_depths * n_depths)];
        const uint32_t type = types[index % n_types];
        const uint8_t r = (uint8_t)(index * 7u), g = (uint8_t)(index * 13u), b = (uint8_t)(index * 29u);
        uint32_t sdk[5] = {};
        const int writes = preburst_sdk_fog_set(type, startz, endz, nearz, farz, r, g, b, sdk);
        sl_gx_fog lib;
        sl_gx_fog_compute(type, startz, endz, nearz, farz, &lib);
        preburst_fog_set(type, startz, endz, nearz, farz, r, g, b);
        if (writes != 5) {
            differs("GXSetFog's writes", index);
            continue;
        }
        if (!sdk_fog_defined(startz, endz, nearz, farz)) {
            fogs_undefined++;
            continue;
        }
        fogs++;
        const uint32_t sign = 1u << 19;
        const uint32_t a_mask = register_nan(sdk[0]) ? ~sign : ~0u, c_mask = register_nan(sdk[3]) ? ~sign : ~0u;
        nans += (a_mask != ~0u) + (c_mask != ~0u);
        if ((lib.registers[0] & a_mask) != (sdk[0] & a_mask) || lib.registers[1] != sdk[1] ||
            lib.registers[2] != sdk[2] || (lib.registers[3] & c_mask) != (sdk[3] & c_mask))
            differs("the fog's registers", index);
        if (fog->function != (sdk[3] >> 21 & 7u) ||
            (bits(fog->a) & (a_mask << 12)) != (register_float(sdk[0]) & (a_mask << 12)) ||
            fog->b_magnitude != (sdk[1] & 0xFFFFFFu) || fog->b_shift != (sdk[2] & 31u) ||
            (bits(fog->c) & (c_mask << 12)) != (register_float(sdk[3]) & (c_mask << 12)))
            differs("the seam's fog", index);
        if (sdk[4] >> 24 != 0xF2u || fog->color[0] != (uint8_t)(sdk[4] >> 16) ||
            fog->color[1] != (uint8_t)(sdk[4] >> 8) || fog->color[2] != (uint8_t)sdk[4])
            differs("the fog's color", index);
    }

    // GXInitFogAdjTable.
    const uint16_t widths[] = {0, 1, 2, 100, 319, 320, 639, 640, 641, 1000, 0xFFFF};
    const float projections[][4][4] = {
        {{1.299f, 0, 0, 0}, {0, 1.732f, 0, 0}, {0, 0, -0.001f, -10.01f}, {0, 0, -1, 0}},
        {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, -1.0f / 999.0f, -1000.0f / 999.0f}, {0, 0, -1, 0}},
        {{0.8f, 0, 0.25f, 0}, {0, 1.2f, -0.1f, 0}, {0, 0, -1.0001f, -2.0001f}, {0, 0, -1, 0}},
        {{0.5625f, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, -1.00002f, -0.0200002f}, {0, 0, -1, -0.0f}},
        {{1, 0, -1.0f, 0}, {0, 1, 0, 0}, {0, 0, -1, -1}, {0, 0, -1, 0}},  // a side of 0
        {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, -1}, {0, 0, -1, 0}},        // a near plane at infinity
        {{0, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, -1, -1}, {0, 0, -1, 0}},       // an infinite side
        {{2.0f / 640, 0, 0, -1}, {0, 2.0f / 480, 0, 1}, {0, 0, -1.0f / 1000, -1}, {0, 0, 0, 1}}, // a near plane at 0
        {{2.0f / 640, 0, 0, -1}, {0, 2.0f / 480, 0, 1}, {0, 0, -1.0f / 1000, -0.5f}, {0, 0, 0, 1}},
        {{0.01f, 0, 0, 0.5f}, {0, 0.01f, 0, 0}, {0, 0, -0.002f, 0.25f}, {0, 0, 0, nan}},
        {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, nan, -1}, {0, 0, -1, 0}},
    };
    uint32_t entries = 0, entries_undefined = 0;
    for (const uint16_t width : widths)
        for (const auto& m : projections) {
            uint16_t seam[10], sdk[10];
            preburst_fog_range_table(seam, width, m);
            preburst_sdk_fog_table(width, m, sdk);
            for (uint32_t i = 0; i < 10; i++) {
                if (!sdk_table_defined(width, m, i)) {
                    entries_undefined++;
                    continue;
                }
                entries++;
                if (seam[i] != sdk[i])
                    differs("the range table", width * 100u + (uint32_t)(&m - projections) * 10u + i);
            }
        }

    // GXSetFogRangeAdj: the table's registers are kept from the last enable that wrote them.
    const uint8_t enables[] = {0, 1, 2, 3, 0x80, 0xFF};
    const uint16_t centers[] = {0, 1, 0xA0, 0x140, 341, 342, 681, 682, 700, 1023, 1024, 0x7FFF, 0xFFFF};
    uint16_t tables[5][10] = {{0}, {0}, {257, 261, 267, 275, 286, 298, 312, 327, 344, 362}, {0}, {0}};
    preburst_sdk_fog_table(640, projections[0], tables[0]);
    for (uint32_t i = 0; i < 10; i++) {
        tables[3][i] = 0xFFFF;
        tables[4][i] = (uint16_t)(0x1234u * (i + 1));
    }
    uint32_t kept[5] = {}, ranges = 0;
    sl_gx_fog_range lib;
    std::memset(&lib, 0, sizeof lib);
    for (const auto& table : tables)
        for (const uint8_t enable : enables)
            for (const uint16_t center : centers) {
                const uint32_t index = ranges++;
                uint32_t sdk[6] = {};
                const int writes = preburst_sdk_fog_range(enable, center, table, sdk);
                sl_gx_fog_range_adjust(enable, center, table, &lib);
                preburst_fog_range(enable, center, table);
                if (writes != (enable != 0 ? 6 : 1)) {
                    differs("GXSetFogRangeAdj's writes", index);
                    continue;
                }
                if (enable != 0)
                    std::memcpy(kept, sdk, sizeof kept);
                const uint32_t center_register = sdk[writes - 1];
                if (std::memcmp(lib.registers, kept, sizeof kept) != 0 || lib.registers[5] != center_register)
                    differs("the range's registers", index);
                bool same = fog->range == (center_register >> 10 & 1u) &&
                            fog->range_center == (int32_t)(center_register & 0x3FFu) - 342;
                for (uint32_t i = 0; i < 5; i++)
                    same = same && fog->range_k[2 * i] == (kept[i] & 0xFFFu) &&
                           fog->range_k[2 * i + 1] == (kept[i] >> 12 & 0xFFFu);
                if (!same)
                    differs("the seam's range", index);
            }
    std::printf("fog sdk: %u fogs (%u left out where the host's SDK is undefined, %u NaN signs not compared), %u "
                "table entries (%u left out), %u range adjustments\n",
                fogs, fogs_undefined, nans, entries, entries_undefined, ranges);
    CHECK(differ == 0);
    CHECK(fogs > 30000 && fogs + fogs_undefined == n_depths * n_depths * n_depths * n_depths);
    CHECK(entries >= 700 && entries + entries_undefined == 11u * 11u * 10u && ranges == 5u * 6u * 13u);
    return finish("fog_sdk");
}
