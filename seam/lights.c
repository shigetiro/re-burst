// SPDX-License-Identifier: GPL-3.0-or-later
// The lights and the fog the game's draws on the kits take (step 17f). The game's light functions hand their lights
// here with no GX (preburst_seam.h, The lights): each init computes into the game's light object what the SDK's
// GXInitLight* computes, the attenuation by sonarlib's formats/gx (sonar/fmt/gx/light.h) with the console's cosine,
// and a load leaves the object's values in its slot as GXLoadLightObjImm leaves them in the hardware's light
// registers: the game's, in the eye space of the view it computed them in, in which GX lights a draw. A draw on the
// kits takes its lights here: each light of its mask becomes a light of the frame (sl_frame_light), at the place the
// inverse of the draw's view takes the light's position to, its stored direction along its transform's z axis, so
// core, which takes both through the draw's view again, lights the draw as GX does. The frame's lights are kept for
// the draws after them: a light that holds through the frame is one light of the frame, and a light changed between
// draws is one for each of its values, each in the draws that took it. A light's id is the game's object's that takes
// it first (seam/objects.cpp), so it pairs with the light the same object took in the last frame, whatever the frame
// drew before it. The channels' colors are the registers GXSetChanAmbColor and GXSetChanMatColor write, kept here the
// same way. The game's fog functions hand their fog here too: its registers are the SDK's, by formats/gx
// (sonar/fmt/gx/fog.h), and a draw takes what the hardware reads of them, as core's.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/math.h>
#include <sonar/render.h>

#include <sonar/fmt/gx/fog.h>
#include <sonar/fmt/gx/light.h>

#include <string.h>

// The console's cosf (MSL's, which the port compiles), last: it renames the C library's math functions after it.
#include <sonar/legacy/libm.h>

// The lights' transforms' key, an integer, so that their ids, and so the frames' hashes, are the same from run to run:
// with the slot in its low 3 bits, the key of a light's id in the game's object that takes it first
// (preburst_object_draw_id).
#define LIGHTS_OWNER 0x6C69676874ull // "light"

// The frame's lights so far, by their values and views, which the draws after them take again (preburst_lights_record).
enum { kept_max = 64 };
typedef struct {
    preburst_light value; // changes zeroed
    sl_mat34 view;
    sl_light light;
} kept_light;
static struct {
    sl_frame* frame; // the frame they are lights of, and its number (preburst_frame_count)
    uint64_t number;
    uint32_t kept;
    kept_light lights[kept_max];
    uint32_t slot_changes[8]; // each slot's changes and view when a draw last took it, and the light it was
    sl_mat34 slot_view[8];
    sl_light slot_light[8];
} frame_lights;
static preburst_lights_counts counts;

// The SDK's light object (GXLight.c's), the 64 bytes of the game's GXLightObj, which the inits write and a load reads.
typedef struct {
    uint32_t reserved[3];
    uint32_t color; // red in the top byte
    float a[3];     // the angle attenuation
    float k[3];     // the distance attenuation
    float lpos[3];
    float ldir[3];
} light_object;
_Static_assert(sizeof(light_object) == 64, "the SDK's light object is GXLightObj's 64 bytes");

// The values the loads left in the hardware's 8 light slots, and the channels' colors (preburst_light_slot and
// preburst_channel_colors), from GXInit's: no light loaded, black ambient and white material colors.
static struct {
    preburst_light slots[8];
    uint64_t changed_at[8]; // drawn() when the slot last changed, or at the frame's end after it
    uint32_t values[8];     // the slot's values drawn with in this frame, but for its current one
    uint32_t ambient[2];    // the channels' ambient and material registers: red in the top byte
    uint32_t material[2];
    uint64_t drawn; // preburst_lights_record's calls
} store = {.material = {0xFFFFFFFFu, 0xFFFFFFFFu}};

// The draws that took the lights so far, for held and between: those left undrawn and the kits'.
static uint64_t drawn(void) { return preburst_draws_left() + store.drawn; }

static light_object light_read(const void* object) {
    light_object obj;
    memcpy(&obj, object, sizeof obj);
    return obj;
}

static void light_write(void* object, const light_object* obj) {
    memcpy(object, obj, sizeof *obj);
    counts.inits++;
}

void preburst_light_color(void* object, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    light_object obj = light_read(object);
    obj.color = (uint32_t)r << 24 | (uint32_t)g << 16 | (uint32_t)b << 8 | a;
    light_write(object, &obj);
}

void preburst_light_position(void* object, float x, float y, float z) {
    light_object obj = light_read(object);
    obj.lpos[0] = x;
    obj.lpos[1] = y;
    obj.lpos[2] = z;
    light_write(object, &obj);
}

void preburst_light_direction(void* object, float x, float y, float z) {
    light_object obj = light_read(object);
    obj.ldir[0] = -x;
    obj.ldir[1] = -y;
    obj.ldir[2] = -z;
    light_write(object, &obj);
}

void preburst_light_spot(void* object, float cutoff, uint32_t function) {
    light_object obj = light_read(object);
    sl_gx_light_spot(cutoff, function, sl_legacy_cosf, obj.a);
    light_write(object, &obj);
}

void preburst_light_distance(void* object, float ref_distance, float ref_brightness, uint32_t function) {
    light_object obj = light_read(object);
    sl_gx_light_distance(ref_distance, ref_brightness, function, obj.k);
    light_write(object, &obj);
}

void preburst_light_attenuation(void* object, float k0, float k1, float k2) {
    light_object obj = light_read(object);
    obj.k[0] = k0;
    obj.k[1] = k1;
    obj.k[2] = k2;
    light_write(object, &obj);
}

void preburst_light_load(const void* object, uint32_t light) {
    counts.loads++;
    // The SDK's slot for each of GX_LIGHT0 to 7's bit, and slot 0 for any other value.
    uint32_t slot = 0;
    for (uint32_t i = 0; i < 8; i++) {
        if (light == 1u << i)
            slot = i;
    }
    const light_object obj = light_read(object);
    preburst_light value;
    memset(&value, 0, sizeof value);
    value.color[0] = (uint8_t)(obj.color >> 24);
    value.color[1] = (uint8_t)(obj.color >> 16);
    value.color[2] = (uint8_t)(obj.color >> 8);
    value.color[3] = (uint8_t)obj.color;
    memcpy(value.angle_attenuation, obj.a, sizeof obj.a);
    memcpy(value.distance_attenuation, obj.k, sizeof obj.k);
    memcpy(value.position, obj.lpos, sizeof obj.lpos);
    memcpy(value.direction, obj.ldir, sizeof obj.ldir);
    preburst_light* current = &store.slots[slot];
    value.changes = current->changes;
    if (current->changes != 0 && memcmp(&value, current, sizeof value) == 0)
        return;
    // The value before it counts toward the frame when a draw took it.
    const uint64_t now = drawn();
    if (current->changes != 0 && now > store.changed_at[slot])
        store.values[slot]++;
    store.changed_at[slot] = now;
    value.changes = current->changes + 1;
    *current = value;
    counts.changed++;
}

const preburst_light* preburst_light_slot(uint32_t slot) { return slot < 8 ? &store.slots[slot] : NULL; }

void preburst_lights_frame_end(void) {
    const uint64_t now = drawn();
    for (uint32_t i = 0; i < 8; i++) {
        uint32_t values = store.values[i];
        if (store.slots[i].changes != 0 && now > store.changed_at[i])
            values++;
        if (values == 1)
            counts.held++;
        else if (values > 1) {
            counts.between++;
            counts.values += values;
        }
        store.values[i] = 0;
        store.changed_at[i] = now;
    }
}

// A channel's color register after the write of r, g, b and a to `channel`, a GXChannelID: COLOR0 and COLOR1 (0 and
// 1) set red, green and blue and keep the alpha, ALPHA0 and ALPHA1 (2 and 3) set the alpha alone, and COLOR0A0 and
// COLOR1A1 (4 and 5) set all four. Any other channel changes nothing.
static void channel_color(uint32_t registers[2], uint32_t channel, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const uint32_t rgb = (uint32_t)r << 24 | (uint32_t)g << 16 | (uint32_t)b << 8;
    switch (channel) {
    case 0:
    case 1: registers[channel] = rgb | (registers[channel] & 0xFFu); break;
    case 2:
    case 3: registers[channel - 2] = (registers[channel - 2] & ~0xFFu) | a; break;
    case 4:
    case 5: registers[channel - 4] = rgb | a; break;
    default: break;
    }
}

void preburst_channel_ambient(uint32_t channel, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    counts.colors++;
    channel_color(store.ambient, channel, r, g, b, a);
}

void preburst_channel_material(uint32_t channel, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    counts.colors++;
    channel_color(store.material, channel, r, g, b, a);
}

void preburst_channels_init(void) {
    for (uint32_t c = 0; c < 2; c++) {
        store.ambient[c] = 0;
        store.material[c] = 0xFFFFFFFFu;
    }
}

void preburst_channel_colors(uint8_t ambient[2][4], uint8_t material[2][4]) {
    for (uint32_t c = 0; c < 2; c++) {
        for (uint32_t i = 0; i < 4; i++) {
            if (ambient != NULL)
                ambient[c][i] = (uint8_t)(store.ambient[c] >> (24 - 8 * i));
            if (material != NULL)
                material[c][i] = (uint8_t)(store.material[c] >> (24 - 8 * i));
        }
    }
}

// The inverse of an affine view, world to eye; 0 when its 3x3 cannot be inverted.
static int invert(const sl_mat34* view, sl_mat34* out) {
    const float (*a)[4] = view->m;
    float r[3][3];
    r[0][0] = a[1][1] * a[2][2] - a[1][2] * a[2][1];
    r[0][1] = a[0][2] * a[2][1] - a[0][1] * a[2][2];
    r[0][2] = a[0][1] * a[1][2] - a[0][2] * a[1][1];
    r[1][0] = a[1][2] * a[2][0] - a[1][0] * a[2][2];
    r[1][1] = a[0][0] * a[2][2] - a[0][2] * a[2][0];
    r[1][2] = a[0][2] * a[1][0] - a[0][0] * a[1][2];
    r[2][0] = a[1][0] * a[2][1] - a[1][1] * a[2][0];
    r[2][1] = a[0][1] * a[2][0] - a[0][0] * a[2][1];
    r[2][2] = a[0][0] * a[1][1] - a[0][1] * a[1][0];
    const float det = a[0][0] * r[0][0] + a[0][1] * r[1][0] + a[0][2] * r[2][0];
    // Zero, or not a number.
    if (!(det > 0.0f || det < 0.0f))
        return 0;
    const float inv = 1.0f / det;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            out->m[i][j] = r[i][j] * inv;
        out->m[i][3] = -(out->m[i][0] * a[0][3] + out->m[i][1] * a[1][3] + out->m[i][2] * a[2][3]);
    }
    return 1;
}

// The light of the frame for `value`, which slot `slot` holds, seen from `view`: one the frame has, or a new one,
// the zero handle when the frame refused it.
static sl_light make_light(sl_frame* frame, uint32_t slot, const preburst_light* value, const sl_mat34* view) {
    preburst_light key = *value;
    key.changes = 0;
    for (uint32_t i = 0; i < frame_lights.kept; i++) {
        const kept_light* k = &frame_lights.lights[i];
        if (memcmp(&k->value, &key, sizeof key) == 0 && memcmp(&k->view, view, sizeof *view) == 0)
            return k->light;
    }
    sl_light light = {0};
    sl_mat34 eye_to_world;
    if (invert(view, &eye_to_world)) {
        // At the position in the world, along the stored direction; the x and y axes are zero, as nothing reads them.
        sl_mat34 world;
        memset(&world, 0, sizeof world);
        for (int i = 0; i < 3; i++) {
            const float* r = eye_to_world.m[i];
            world.m[i][2] = r[0] * value->direction[0] + r[1] * value->direction[1] + r[2] * value->direction[2];
            world.m[i][3] = r[0] * value->position[0] + r[1] * value->position[1] + r[2] * value->position[2] + r[3];
        }
        // Its transform blends element by element, as a direction and a place do. Its id is the game's object's that
        // takes it first, with its slot and a count of that object's lights of the slot this frame, so it pairs with
        // the light the same object took the frame before whatever the frame drew before it.
        const uint64_t id = preburst_object_draw_id(LIGHTS_OWNER << 3 | slot);
        const sl_xform xform = sl_xform_set(frame, id, &world, SL_XFORM_LERP);
        if (xform.id != 0) {
            sl_light_desc desc = {SL_SIZE(sl_light_desc)};
            desc.xform = xform;
            memcpy(desc.color, value->color, sizeof desc.color);
            memcpy(desc.angle_attenuation, value->angle_attenuation, sizeof desc.angle_attenuation);
            memcpy(desc.distance_attenuation, value->distance_attenuation, sizeof desc.distance_attenuation);
            light = sl_frame_light(frame, &desc);
        }
    }
    if (light.id == 0) {
        counts.refused++;
        return light;
    }
    counts.lights++;
    if (frame_lights.kept < kept_max) {
        kept_light* k = &frame_lights.lights[frame_lights.kept++];
        k->value = key;
        k->view = *view;
        k->light = light;
    }
    return light;
}

uint32_t preburst_lights_record(uint32_t mask, const sl_mat34* view, sl_light lights[8]) {
    store.drawn++;
    counts.draws++;
    sl_frame* frame = preburst_frame_open();
    mask &= 0xFFu;
    if (frame == NULL || mask == 0)
        return 0;
    const uint64_t number = preburst_frame_count();
    if (frame != frame_lights.frame || number != frame_lights.number) {
        memset(&frame_lights, 0, sizeof frame_lights);
        frame_lights.frame = frame;
        frame_lights.number = number;
    }
    const sl_mat34 v = view != NULL ? *view : sl_mat34_identity();
    uint32_t count = 0;
    for (uint32_t slot = 0; slot < 8; slot++) {
        if ((mask >> slot) == 0)
            break;
        count = slot + 1;
        lights[slot] = (sl_light){0};
        const preburst_light* value = &store.slots[slot];
        // A slot never loaded lights nothing, as GX's, which GXInit leaves black.
        if (!((mask >> slot) & 1u) || value->changes == 0)
            continue;
        if (frame_lights.slot_changes[slot] != value->changes ||
            memcmp(&frame_lights.slot_view[slot], &v, sizeof v) != 0) {
            frame_lights.slot_changes[slot] = value->changes;
            frame_lights.slot_view[slot] = v;
            frame_lights.slot_light[slot] = make_light(frame, slot, value, &v);
        }
        lights[slot] = frame_lights.slot_light[slot];
    }
    return count;
}

void preburst_lights_get_counts(preburst_lights_counts* out) { *out = counts; }

// The lights GXSetChanCtrl enables on the colour channels, one bit per light slot: the game's own (gjLight.c's
// submit_light0 sets it, init_light_globals clears it), which its draws pass GXSetChanCtrl
// (set_strip_lighting_chan_ctrl, GinjaMaterial.cpp's channel setup).
extern uint32_t gx_chan_ctrl_light_mask;

static struct {
    sl_frame* frame;
    uint64_t number;
    uint64_t changed;
    uint64_t colors;
    uint32_t fog_changes;
    uint32_t light_mask;
    uint8_t has_view;
    sl_mat34 view;
    preburst_draw_lighting out;
} draw_lighting_cache;

void preburst_lighting_for_draw(const sl_mat34* view, preburst_draw_lighting* out) {
    sl_frame* frame = preburst_frame_open();
    const uint64_t number = preburst_frame_count();
    const uint32_t mask = gx_chan_ctrl_light_mask & 0xFFu;
    const uint32_t fog_ch = preburst_fog_state()->changes;
    const uint8_t has_v = view != NULL ? 1u : 0u;
    if (draw_lighting_cache.frame == frame && draw_lighting_cache.number == number &&
        draw_lighting_cache.changed == counts.changed && draw_lighting_cache.colors == counts.colors &&
        draw_lighting_cache.fog_changes == fog_ch && draw_lighting_cache.light_mask == mask &&
        draw_lighting_cache.has_view == has_v &&
        (!has_v || memcmp(&draw_lighting_cache.view, view, sizeof(sl_mat34)) == 0)) {
        store.drawn++;
        counts.draws++;
        *out = draw_lighting_cache.out;
        return;
    }
    out->light_mask = mask;
    out->light_count = preburst_lights_record(out->light_mask, view, out->lights);
    preburst_channel_colors(out->ambient, out->material);
    memset(&out->params, 0, sizeof out->params);
    preburst_fog_for_draw(&out->fog, &out->fog_range, &out->params);
    draw_lighting_cache.frame = frame;
    draw_lighting_cache.number = number;
    draw_lighting_cache.changed = counts.changed;
    draw_lighting_cache.colors = counts.colors;
    draw_lighting_cache.fog_changes = fog_ch;
    draw_lighting_cache.light_mask = mask;
    draw_lighting_cache.has_view = has_v;
    if (has_v)
        draw_lighting_cache.view = *view;
    draw_lighting_cache.out = *out;
}

void preburst_fog_for_draw(uint8_t* fog, uint8_t* fog_range, sl_combiner_params* params) {
    const preburst_fog* f = preburst_fog_state();
    // GX fogs the register's functions 1 and 3 as linear, as core's front end for GX does; this SDK never sets the
    // orthographic bit.
    *fog = (uint8_t)(f->function == 1 || f->function == 3 ? SL_FOG_LINEAR : f->function);
    *fog_range = f->range;
    params->fog_a = f->a;
    params->fog_c = f->c;
    params->fog_b_magnitude = f->b_magnitude;
    params->fog_b_shift = (uint8_t)f->b_shift;
    memcpy(params->fog_color, f->color, sizeof params->fog_color);
    params->fog_range_center = f->range_center;
    // Core reads each register's two entries high first, as Dolphin does.
    for (uint32_t i = 0; i < 10; i++)
        params->fog_range_k[i] = f->range_k[i ^ 1u];
}

// --- The fog ------------------------------------------------------------------------------------------------------

// The fog's registers as the SDK last wrote them, the fog read from them, and the calls counted. The game's thread.
static struct {
    sl_gx_fog registers;   // preburst_fog_set's
    sl_gx_fog_range range; // preburst_fog_range's: the table's registers kept while the adjustment is off
    uint8_t color[3];
    preburst_fog fog;
    preburst_fog_counts counts;
} fog_state;

// The fog read from the registers: a change, when any of its values' bits differ, is counted.
static void fog_read(void) {
    preburst_fog fog = fog_state.fog;
    fog.function = fog_state.registers.type & 7u;
    fog.a = fog_state.registers.a;
    fog.c = fog_state.registers.c;
    fog.b_magnitude = fog_state.registers.b_magnitude;
    fog.b_shift = fog_state.registers.b_shift;
    memcpy(fog.color, fog_state.color, sizeof fog.color);
    fog.range = fog_state.range.enabled;
    fog.range_center = fog_state.range.center;
    memcpy(fog.range_k, fog_state.range.k, sizeof fog.range_k);
    const preburst_fog* now = &fog_state.fog;
    if (fog.function == now->function && memcmp(&fog.a, &now->a, sizeof fog.a) == 0 &&
        memcmp(&fog.c, &now->c, sizeof fog.c) == 0 && fog.b_magnitude == now->b_magnitude &&
        fog.b_shift == now->b_shift && memcmp(fog.color, now->color, sizeof fog.color) == 0 &&
        fog.range == now->range && fog.range_center == now->range_center &&
        memcmp(fog.range_k, now->range_k, sizeof fog.range_k) == 0)
        return;
    fog.changes = now->changes + 1;
    fog_state.fog = fog;
    fog_state.counts.fog_set++;
}

void preburst_fog_set(uint32_t type, float startz, float endz, float nearz, float farz, uint8_t r, uint8_t g,
                      uint8_t b) {
    fog_state.counts.fogs++;
    sl_gx_fog_compute(type, startz, endz, nearz, farz, &fog_state.registers);
    fog_state.color[0] = r;
    fog_state.color[1] = g;
    fog_state.color[2] = b;
    fog_read();
}

void preburst_fog_range_table(uint16_t table[10], uint16_t width, const float projection[4][4]) {
    sl_gx_fog_range_table(width, projection, table);
}

void preburst_fog_range(uint8_t enable, uint16_t center, const uint16_t table[10]) {
    fog_state.counts.ranges++;
    sl_gx_fog_range_adjust(enable, center, table, &fog_state.range);
    fog_read();
}

void preburst_fog_init(void) {
    const preburst_fog_counts counts = fog_state.counts;
    const uint32_t changes = fog_state.fog.changes;
    memset(&fog_state, 0, sizeof fog_state);
    preburst_fog_set(0, 0.0f, 1.0f, 0.1f, 1.0f, 0, 0, 0);
    preburst_fog_range(0, 0, NULL);
    fog_state.fog.changes = changes;
    fog_state.counts = counts;
}

const preburst_fog* preburst_fog_state(void) { return &fog_state.fog; }

void preburst_fog_get_counts(preburst_fog_counts* out) { *out = fog_state.counts; }
