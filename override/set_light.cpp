// sonar-override: psov3 .text:0x80134000 seam
// A distant light: the game's lines, the direction written into light 0's object by the lights' seam
// (seam/lights.c), as GXInitLightDir writes it.
#include "preburst_seam.h"

void set_light(const Vec *dir, const NJS_ARGB *color, f32 ambient) {
    init_distant_light(0, dir->x, dir->y, dir->z);
    preburst_light_direction(gx_light_objects, dir->x, dir->y, dir->z);
    set_gx_light_color(0, color->r, color->g, color->b);
    set_light_ambient_color(ambient, ambient, ambient);
    load_gx_light_slot(0);
}
