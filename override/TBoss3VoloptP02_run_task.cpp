// sonar-override: psov3 .text:0x800477A0 seam
// The game stores bytes of a material's colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store8, seam/models.cpp): the console's byte at the console's offset,
// kept as a value that the model's draws take (sl_ninja_list_write); no model byte is written. Everything else is the
// game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TBoss3VoloptP02::run_task() {
    f32 wave;
    s32 previous;
    wave = sin_table_lookup(pulse_angle);
    preburst_models_store8(&node_44_color[6], (s8)fabs_float(wave * pulse_color[0]));
    preburst_models_store8(&node_44_color[5], (s8)fabs_float(wave * pulse_color[1]));
    preburst_models_store8(&node_44_color[4], (s8)fabs_float(wave * pulse_color[2]));
    pulse_angle += pulse_speed;
    if (check_demo_mode() != 1) {
        if (is_actor_dead()) {
            run_death_reaction();
        } else if (was_hit()) {
            if (TBoss3Volopt::is_v2_mode()) {
                distribute_part_damage();
                actorFlags &= ~0x200;
                position.y = 0.0f;
            } else {
                run_hit_reaction();
            }
        }
        if (test_actor_flags(0x4000)) {
            if (this->add_status_effect_timer(4, -1) <= 0) {
                status_effects[4].clear();
                clear_actor_flags(0x4000);
            }
        } else {
            if (mode != next_action) {
                previous = state;
                if (previous != -1) {
                    saved_state = previous;
                    state = -1;
                    run_state();
                }
                previous_action = mode;
                mode = next_action;
                state = 0;
            }
            run_state();
            update_prev_position();
            copy_position();
            submit_cursor_candidate(this, -1);
            minimap_render_dot(&position, RADAR_ENEMY_COLOR, 1, 0);
            fade.update();
            clear_all_status_effects();
        }
    }
}
