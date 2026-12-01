// SPDX-License-Identifier: GPL-3.0-or-later
// The lights and the fog the game's draws on the kits take (step 17f). GX's light objects are the lights' seam
// (seam/gx_stubs.c): GXLoadLightObjImm leaves each slot's light as the game computed it, in the eye space of the view
// it computed it in, in which GX lights a draw. A draw on the kits takes its lights here: each light of its mask
// becomes a light of the frame (sl_frame_light), at the place the inverse of the draw's view takes the light's
// position to, its stored direction along its transform's z axis, so core, which takes both through the draw's view
// again, lights the draw as GX does. The frame's lights are kept for the draws after them: a light that holds through
// the frame is one light of the frame, and a light changed between draws is one for each of its values, each in the
// draws that took it. A light's id is the game's object's that takes it first (seam/objects.cpp), so it pairs with
// the light the same object took in the last frame, whatever the frame drew before it. The fog is GX's registers' as
// GXSetFog and GXSetFogRangeAdj last set them, as core's.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/math.h>
#include <sonar/render.h>

#include <string.h>

// The lights' transforms' key, an integer, so that their ids, and so the frames' hashes, are the same from run to run:
// with the slot in its low 3 bits, the key of a light's id in the game's object that takes it first
// (preburst_object_draw_id).
#define LIGHTS_OWNER 0x6C69676874ull // "light"

// The frame's lights so far, by their values and views, which the draws after them take again (preburst_lights_record).
enum { kept_max = 64 };
typedef struct {
    preburst_gx_light value; // changes zeroed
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
static sl_light make_light(sl_frame* frame, uint32_t slot, const preburst_gx_light* value, const sl_mat34* view) {
    preburst_gx_light key = *value;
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
    preburst_gx_lights_drawn();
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
        const preburst_gx_light* value = preburst_gx_light_slot(slot);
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

void preburst_lighting_for_draw(const sl_mat34* view, preburst_draw_lighting* out) {
    out->light_mask = gx_chan_ctrl_light_mask & 0xFFu;
    out->light_count = preburst_lights_record(out->light_mask, view, out->lights);
    preburst_gx_channel_colors(out->ambient, out->material);
    memset(&out->params, 0, sizeof out->params);
    preburst_fog_for_draw(&out->fog, &out->fog_range, &out->params);
}

void preburst_fog_for_draw(uint8_t* fog, uint8_t* fog_range, sl_combiner_params* params) {
    const preburst_gx_fog* f = preburst_gx_fog_state();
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
