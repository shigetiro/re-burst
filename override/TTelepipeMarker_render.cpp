// sonar-override: psov3 .text:0x80327D30 seam
// The telepipe's marker: a quad facing the camera, drawn through two TEV stages, the particle's texture and then the
// scene's capture through a projected matrix (setup_particle_tev), its coordinates offset by the sampler's indirect
// lookup (TEffIndirectSampler::enable_indirect_tev). GXSetNumTevStages' and GXSetNumTexGens' counts go to the TEV
// seams (preburst_draw_tev_counts), which the strip's draw reads (seam/screen.c); the game's other lines are kept.
// Nothing retires it: it is the telepipe's seam.
#include "preburst_seam.h"

void TEffIndFramePoly::render() {
    ParticleStripVertex v[4];
    if (indirect != NULL && visible != 0) {
        v[0].x = 10.0f * width;
        v[0].y = 10.0f * height;
        v[0].z = 0.0f;
        v[0].u = 0.0f;
        v[0].v = 0.0f;
        v[0].color = 0xFFFF0000;
        v[1].x = 10.0f * width;
        v[1].y = -10.0f * height;
        v[1].z = 0.0f;
        v[1].u = 0.0f;
        v[1].v = 1.0f;
        v[1].color = 0xFFFF0000;
        v[2].x = -10.0f * width;
        v[2].y = 10.0f * height;
        v[2].z = 0.0f;
        v[2].u = 1.0f;
        v[2].v = 0.0f;
        v[2].color = 0xFFFF0000;
        v[3].x = -10.0f * width;
        v[3].y = -10.0f * height;
        v[3].z = 0.0f;
        v[3].u = 1.0f;
        v[3].v = 1.0f;
        v[3].color = 0xFFFF0000;
        begin_effect_render();
        push_matrix();
        post_translate_matrix(&position.x);
        rotate_matrix_y(0, camera_ctrl_instance->yaw);
        rotate_matrix_x(0, camera_ctrl_instance->pitch);
        load_projected_texture_matrix(1.1333334f);
        set_texture_list(reinterpret_cast<NJS_TEXLIST *>(particle_definitions[9].texlist));
        set_texture_num(texture);
        setup_particle_draw(1);
        preburst_draw_tev_counts(2, 2);
        indirect->enable_indirect_tev(0, -1);
        setup_particle_tev(0);
        if (depth_override != 0) {
            set_depth_buffer_settings_2();
        }
        emit_particle_strip_vertices(v, 4);
        if (depth_override != 0) {
            restore_saved_depth_alpha_state();
        }
        end_particle_draw();
        reset_particle_tev();
        indirect->disable_indirect_tev();
        pop_matrix();
        end_effect_render();
    }
}
