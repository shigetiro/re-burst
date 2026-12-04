// sonar-override: psov3 .text:0x80362638 seam
// The game stores bytes of a material's colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store8, seam/models.cpp): the console's byte at the console's offset,
// kept as a value that the model's draws take (sl_ninja_list_write); no model byte is written. Everything else is the
// game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TObjEneEpsilonBody::set_guard_part_colors(NJS_ARGB *color) {
    s32 i;
    for (i = 0; i < ARRAY_COUNT(epsilon_guard_part_color_table); i++) {
        preburst_models_store8(&epsilon_guard_part_color_table[i][7], color->r);
        preburst_models_store8(&epsilon_guard_part_color_table[i][4], color->g);
        preburst_models_store8(&epsilon_guard_part_color_table[i][5], color->b);
    }
}
