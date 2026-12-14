// sonar-override: psov3 .text:0x80045EEC seam
// The game stores bytes of a material's colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store8, seam/models.cpp): the console's byte at the console's offset,
// kept as a value that the model's draws take (sl_ninja_list_write); no model byte is written. Everything else is the
// game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TBoss3VoloptP02::update_pillar_heal_state() {
    if (behavior_flags & BEHAVIOR_FLAG_PART_C_BROKEN) {
        next_action = MODE_IDLE;
    }
    switch ((s32)state) {
    case STATE_ENTER:
        this->requested_action = 5;
        state = PILLAR_HEAL_STEP_WIND_UP;
        push_players_out_of_radius();
        play_sound_effect(0x4003A817, &position, 0, 0);
        break;
    case PILLAR_HEAL_STEP_WIND_UP: {
        f32 f;
        f32 t;
        advance_animation();
        if (is_passing_frame(20.0f)) {
            play_sound_effect(0x4003A80B, &position, 0, 0);
        }
        t = 0.083333336f * (this->frame - 18.0f);
        f = min_f32(max_f32(t, 0.0f), 1.0f);
        preburst_models_store8(&node_27_color[7], (s8)(255.0f * f));
        if (this->frame >= 38.0f) {
            Vec out;
            push_matrix_from(identity_matrix);
            Vec v = { -38.0f, 31.0f, 0.0f };
            rotate_matrix_y(0, rotation.y);
            matrix_mult_vec(0, &v, &out);
            vec3_add_to(&out, &position);
            pop_matrix();
            heal_emitter = (TObject *)create_particle_emitter(&out, 417);
            timer = 30;
            state = PILLAR_HEAL_STEP_CHARGE;
        }
        break;
    }
    case PILLAR_HEAL_STEP_CHARGE: {
        play_sound_effect(0x4003A819, &position, 0, 0);
        if (--timer <= 0) {
            s32 n;
            if (heal_emitter != NULL) {
                heal_emitter->queue_destruction();
                heal_emitter = NULL;
            }
            n = get_int_param(3) / 5;
            create_boss_health_font(&body_center, (s32)0xFF00FF00, 30, "HP", n);
            hp = min_s32(hp + n, hpmax);
            for (s32 i = 0; i < ARRAY_COUNT(part_hp); i++) {
                if (part_hp[i] > 0) {
                    s32 v = part_hp[i] + n;
                    s32 lim = part_hp_max[i];
                    if (v < lim) {
                        lim = v;
                    }
                    part_hp[i] = lim;
                }
            }
            timer = 60;
            hp = min_s32(hp + 10, hpmax);
            heal_emitter = (TObject *)create_particle_emitter(&position, 418);
            state = PILLAR_HEAL_STEP_HEAL;
            play_sound_effect(0x4002AB0E, &position, 0, 0);
        }
        break;
    }
    case PILLAR_HEAL_STEP_HEAL: {
        if (--timer <= 0) {
            if (heal_emitter != NULL) {
                heal_emitter->queue_destruction();
                heal_emitter = NULL;
            }
            state = PILLAR_HEAL_STEP_RECOVER;
            play_sound_effect(0x4003A817, &position, 0, 0);
        }
        break;
    }
    case PILLAR_HEAL_STEP_RECOVER:
        advance_animation();
        if (this->action_flags != 4U) {
            run_idle_action();
        }
        break;
    case STATE_LEAVE:
        if (heal_emitter != NULL) {
            heal_emitter->queue_destruction();
            heal_emitter = NULL;
        }
        break;
    }
}
