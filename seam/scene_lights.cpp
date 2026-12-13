// SPDX-License-Identifier: GPL-3.0-or-later
// The lights of the scene the game keeps as data and draws no glow for (preburst_seam_internal.h), for core's improved
// effects lighting (sonar.video.improved_effects; sonarlib's sonar/render/frame.h, sl_frame_scene_light). The glows the
// game draws, a Foie's fire, a shot's, an aura's or a blast's sprites and strips, light the scene from their draws in
// core. An actor's light object (TActorLight) draws nothing: for its span it turns its actor's light to its color,
// which the game makes for a technique's charge in the element's color (create_technique_charge_light, the one light a
// technique's record gives), a status's, an armor's and a weapon's glow, and a hit's flash. Each live one, a child of
// the techniques' and effects' layer tl_07 where the game makes them all, becomes a light of the scene that moves, at
// its actor's center (get_center), in its color, with the reach sonarlib gives a light of its kind (a radius of 0, by
// the world_meter adapter/preburst_port.c gives): at full strength through the first half of its span, while the game
// holds the actor's light at that color, then fading to none over the second, as the game turns the actor's scalars
// back to the scene's. As the game's turns only its actor's light, it lights its actor alone, the draws the game's
// walks mark as that object's (seam/objects.cpp): it is given in that object's owner, a light of the owner alone
// (SL_SCENE_LIGHT_OWNER_ONLY), and not the floor or the others around. Its place is a transform of its own in that
// owner, which pairs with the one of the last tick, so that core moves it between the ticks with its actor at any frame
// rate. With improved effects off nothing of the game's is read. The game's thread.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/render.h>
#include <sonar/settings.h>

#include "pso/object/TActorLight.h"
#include "pso/object/base/TObjBase.h"
#include "pso/player/PlayerSlots.h"
#include "pso/system/task/TMainTask.h"

namespace {

// The key of an actor's light's transform in its actor's owner (preburst_object_draw_id), apart from its draws'.
constexpr uint64_t actor_light_key = 0x616374726C74ull; // "actrlt"

// sonar.video.improved_effects, found at the first frame.
sl_setting improved_effects;

// How strong an actor's light is after the run_task that made its age `age`: 1 through the first half of its
// duration, as run_task's first half holds the color, then falling to 0 at its end, as its second half's scalars go.
float strength(const TActorLight& light) {
    const float half = 0.5f * static_cast<float>(light.duration);
    const s32 last = light.age > 0 ? light.age - 1 : 0;
    if (last < static_cast<s32>(half) || half <= 0.0f)
        return 1.0f;
    const float left = 1.0f - (static_cast<float>(last) - half) / half;
    return left < 0.0f ? 0.0f : left > 1.0f ? 1.0f : left;
}

} // namespace

extern "C" void preburst_scene_lights_give(sl_frame* frame, sl_view view) {
    if (improved_effects.id == 0)
        improved_effects = sl_settings_find("sonar.video.improved_effects");
    if (frame == NULL || tl_07 == NULL || !sl_settings_get_bool(improved_effects))
        return;
    for (TObject* object = tl_07->m_down; object != NULL; object = object->m_next) {
        const TActorLight* light = dynamic_cast<const TActorLight*>(object);
        // run_task's own test: a light whose player left ends at its next run.
        if (light == NULL || (light->m_flags & QUEUE_DESTRUCTION) != 0 || light->source == NULL ||
            get_player_by_client_id(light->actor) == NULL)
            continue;
        const float w = strength(*light);
        sl_scene_light_desc desc{};
        desc.radius = 0.0f; // sonarlib's reach for a light that moves
        desc.color = sl_vec3{light->color.r > 0.0f ? light->color.r * w : 0.0f,
                             light->color.g > 0.0f ? light->color.g * w : 0.0f,
                             light->color.b > 0.0f ? light->color.b * w : 0.0f};
        if (desc.color.x + desc.color.y + desc.color.z <= 0.0f)
            continue;
        // In the actor's owner, as its walk marks it (override/TObject_render_nodes.cpp), at its center.
        const TObject* actor = light->source;
        const Vec* at = light->source->get_center();
        preburst_object_begin(actor);
        const sl_mat34 world = {{{1.0f, 0.0f, 0.0f, at->x}, {0.0f, 1.0f, 0.0f, at->y}, {0.0f, 0.0f, 1.0f, at->z}}};
        desc.xform = sl_xform_set(frame, preburst_object_draw_id(actor_light_key), &world, SL_XFORM_LERP);
        desc.flags = SL_SCENE_LIGHT_OWNER_ONLY;
        if (desc.xform.id != 0)
            (void)sl_frame_scene_light(frame, view, &desc);
        preburst_object_end();
    }
}
