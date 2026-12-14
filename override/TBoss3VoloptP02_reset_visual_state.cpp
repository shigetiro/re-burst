// sonar-override: psov3 .text:0x80045928 seam
// The game stores bytes of a material's colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store8, seam/models.cpp): the console's byte at the console's offset,
// kept as a value that the model's draws take (sl_ninja_list_write); no model byte is written. Everything else is the
// game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TBoss3VoloptP02::reset_visual_state() {
    pulse_speed = pulse_speeds[0];
    pulse_color[0] = pulse_color_start[0];
    pulse_color[1] = pulse_color_start[1];
    pulse_color[2] = pulse_color_start[2];
    model_node_3f->evalflags &= ~NJD_EVAL_HIDE;
    model_node_44->evalflags &= ~NJD_EVAL_HIDE;
    preburst_models_store8(&node_44_color[7], 0xff);
    preburst_models_store8(&node_3f_color[7], 0xff);
}
