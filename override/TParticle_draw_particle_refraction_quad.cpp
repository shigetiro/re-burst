// sonar-override: psov3 .text:0x80086248 seam
// A refracting particle: a quad facing the camera, drawn through two TEV stages, the particle's texture and then the
// scene's capture blended in through a projected matrix (setup_capture_blend_tev), its coordinates offset by the
// indirect lookup the recipe sets (play_indirect_effect_recipe). GXSetNumTevStages' and GXSetNumTexGens' counts go to
// the TEV seams (preburst_draw_tev_counts), which the strip's draw reads (seam/screen.c). GXSetTevOp(GX_TEVSTAGE0,
// GX_MODULATE) is left out: setup_particle_draw(1) set stage 0 so already (set_tev_stage_mode, preburst_draw_textured).
// Nothing retires it: it is the refraction's seam.
#include "preburst_seam.h"

void TParticleBehaiv::draw_particle_refraction_quad() {
    Vec p;
    ParticleStripVertex v[4];
    s32 cell = sprite.uv_index;
    const f32 *uv;
    if (is_split_screen()) {
        return;
    }
    begin_effect_render();
    uv = particle_definitions[sprite_index].uvs[cell];
    p.x = sprite.pos.x + sprite.offset.x;
    p.y = sprite.pos.y + sprite.offset.y;
    p.z = sprite.pos.z + sprite.offset.z;
    v[0].x = 10.0f * sprite.scale_x;
    v[0].y = 10.0f * sprite.scale_y;
    v[0].z = 0.0f;
    v[0].u = uv[0];
    v[0].v = uv[1];
    v[0].color = sprite.color;
    v[1].x = 10.0f * sprite.scale_x;
    v[1].y = -10.0f * sprite.scale_y;
    v[1].z = 0.0f;
    v[1].u = uv[2];
    v[1].v = uv[1];
    v[1].color = sprite.color;
    v[2].x = -10.0f * sprite.scale_x;
    v[2].y = 10.0f * sprite.scale_y;
    v[2].z = 0.0f;
    v[2].u = uv[0];
    v[2].v = uv[3];
    v[2].color = sprite.color;
    v[3].x = -10.0f * sprite.scale_x;
    v[3].y = -10.0f * sprite.scale_y;
    v[3].z = 0.0f;
    v[3].u = uv[2];
    v[3].v = uv[3];
    v[3].color = sprite.color;
    push_matrix();
    post_translate_matrix(&p.x);
    rotate_matrix_y(0, camera_ctrl_instance->yaw);
    rotate_matrix_x(0, camera_ctrl_instance->pitch);
    load_projected_texture_matrix(1.1333334f);
    set_texture_list(reinterpret_cast<NJS_TEXLIST *>(particle_definitions[9].texlist));
    set_texture_num(sprite_index);
    setup_particle_draw(1);
    preburst_draw_tev_counts(2, 2);
    play_indirect_effect_recipe(0x1F, 0, 1);
    setup_capture_blend_tev();
    emit_particle_strip_vertices(v, 4);
    end_particle_draw();
    reset_particle_tev();
    reset_indirect_tev(1);
    pop_matrix();
    end_effect_render();
}
