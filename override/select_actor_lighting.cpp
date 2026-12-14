// sonar-override: psov3 .text:0x80134194 seam
// An actor's lighting: the game's lines, the direction written into light 0's object by the lights' seam
// (seam/lights.c), as GXInitLightDir writes it.
#include "preburst_seam.h"

void select_actor_lighting(TObjBase *obj) {
    s32 i;

    for (i = 0; i < light_count; i++) {
        if (light_table[i].id == obj->get_entity_id()) {
            if ((light_table[i].flags & 1) && (light_table[i].flags & 2)) {
                set_light_ambient_color(light_table[i].ambient, light_table[i].ambient, light_table[i].ambient);
                init_distant_light(0, light_table[i].direction.x, light_table[i].direction.y,
                                   light_table[i].direction.z);
                preburst_light_direction(gx_light_objects, light_table[i].direction.x, light_table[i].direction.y,
                                         light_table[i].direction.z);
                set_gx_light_color(0, light_table[i].color.r, light_table[i].color.g, light_table[i].color.b);
                load_gx_light_slot(0);
                return;
            }
            if (light_table[i].flags & 1) {
                set_light_ambient_color(scene_light_state.ambient, scene_light_state.ambient,
                                        scene_light_state.ambient);
                load_gx_light_slot(0);
                return;
            }
            if (get_current_floor_area() == AREA_LOBBY) {
                init_distant_light(0, light_table[i].direction.x, light_table[i].direction.y,
                                   light_table[i].direction.z);
                preburst_light_direction(gx_light_objects, light_table[i].direction.x, light_table[i].direction.y,
                                         light_table[i].direction.z);
                set_gx_light_color(0, light_table[i].color.r, light_table[i].color.g, light_table[i].color.b);
                load_gx_light_slot(0);
                return;
            }
            init_distant_light(0, light_table[i].direction.x, light_table[i].direction.y, light_table[i].direction.z);
            preburst_light_direction(gx_light_objects, light_table[i].direction.x, light_table[i].direction.y,
                                     light_table[i].direction.z);
            set_gx_light_color(0, light_table[i].color.r, light_table[i].color.g, light_table[i].color.b);
            return;
        }
    }
    for (i = 0; i < actor_light_count; i++) {
        if (actor_light_table[i].id == obj->get_entity_id()) {
            init_distant_light(0, actor_light_table[i].direction.x, actor_light_table[i].direction.y,
                               actor_light_table[i].direction.z);
            preburst_light_direction(gx_light_objects, actor_light_table[i].direction.x,
                                     actor_light_table[i].direction.y, actor_light_table[i].direction.z);
            set_light_ambient_color(scene_light_state.ambient, scene_light_state.ambient, scene_light_state.ambient);
            set_gx_light_color(0, actor_light_table[i].color.r, actor_light_table[i].color.g,
                               actor_light_table[i].color.b);
            load_gx_light_slot(0);
            return;
        }
    }
    set_light_ambient_color(scene_light_state.ambient, scene_light_state.ambient, scene_light_state.ambient);
    init_distant_light(0, scene_light_state.view_direction.x, scene_light_state.view_direction.y,
                       scene_light_state.view_direction.z);
    preburst_light_direction(gx_light_objects, scene_light_state.view_direction.x, scene_light_state.view_direction.y,
                             scene_light_state.view_direction.z);
    set_gx_light_color(0, scene_light_state.color.r, scene_light_state.color.g, scene_light_state.color.b);
    load_gx_light_slot(0);
}
