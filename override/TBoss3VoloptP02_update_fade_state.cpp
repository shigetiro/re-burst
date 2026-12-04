// sonar-override: psov3 .text:0x80045DC4 seam
// The game stores bytes of a material's colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store8, seam/models.cpp): the console's byte at the console's offset,
// kept as a value that the model's draws take (sl_ninja_list_write); no model byte is written. Everything else is the
// game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TBoss3VoloptP02::update_fade_state() {
    f32 frame;
    s8 alpha;
    switch (state) {
    case 0:
        actorFlags |= 0x40000;
        this->requested_action = 8;
        state = 2;
    case 2:
        advance_animation();
        frame = this->frame;
        alpha = 0;
        if (frame >= 20.0f) {
            alpha = (s8)(13.421053f * (frame - 20.0f));
        }
        preburst_models_store8(&node_44_color[7], alpha);
        preburst_models_store8(&node_3f_color[7], alpha);
        pulse_angle = ANGLE_DEGREES(90);
        position.y = 25.0f * __fnmsubs(0.025641026f, this->frame, 1.0f);
        if (this->frame >= 38.0f) {
            position.y = 0.0f;
            behavior_flags &= ~1;
            run_idle_action();
            break;
        }
    case 1:
        break;
    case -1:
        actorFlags &= ~0x40000;
        break;
    }
}
