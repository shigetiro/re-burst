// sonar-override: psov3 .text:0x8004E068 seam
// The game stores the alpha of materials' colours in the after-images' chunk polygon lists as it fades them
// in, in lists no draw on the kit reads. Each store and each read of those bytes is
// the models' seam's (preburst_models_store16 and preburst_models_load16, seam/models.cpp): the console's bytes at the
// console's offsets, kept as values that the models' draws take (sl_ninja_list_write), and read back as the console
// reads them; no model byte is written. Everything else is the game's. Nothing retires it: it is the seam of a write
// into a model.
#include "preburst_seam.h"
void TObjDFDemo1::draw_zanzo_parts() {
    f32 alpha = 1.0f;
    s32 i;
    s16 *col;
    f32 f;
    DFDemo1NodeColor *e;
    s32 j;
    if (timer <= 124) {
        return;
    }
    if (timer < 136) {
        alpha = (timer - 124) / 12.0f;
    }
    col = find_model_node(zanzo_parts[1].model, 106)->chunk_model->polygon_list;
    f = 0.0f;
    if (timer >= 240) {
        f = 1.0f;
    } else if (timer > 230) {
        f = (timer - 230) / 10.0f;
    }
    preburst_models_store16(&col[3], ((s16)preburst_models_load16(&col[3]) & 0xFF) | ((s32)(255.0f * f) << 8));
    f = 0.0f;
    if (timer >= 260) {
        f = 1.0f;
    } else if (timer > 240) {
        f = (timer - 240) / 20.0f;
    }
    for (i = 0; i < ARRAY_COUNT(df_demo1_node_colors); i++) {
        e = &df_demo1_node_colors[i];
        col = find_model_node(zanzo_parts[e->part].model, e->node)->chunk_model->polygon_list;
        s32 old = (s16)preburst_models_load16(&col[e->slot]);
        preburst_models_store16(&col[e->slot], (old & 0xFF) | ((s32)(255.0f * f) << 8));
    }
    if (alpha < 1.0f) {
        begin_alpha_blend(alpha);
    }
    model_render_flags |= 0x20000;
    set_texture_scroll(0.0f, scroll);
    push_matrix();
    set_motion_packed_rotation();
    post_translate_matrix(&pos.x);
    rotate_matrix_y(NULL, angle);
    for (j = 0; j < ARRAY_COUNT(zanzo_parts); j++) {
        set_texture_list(zanzo_parts[j].texlist);
        draw_model_motion(zanzo_parts[j].model, zanzo_parts[j].motion, frame);
    }
    clear_motion_packed_rotation();
    pop_matrix();
    model_render_flags &= ~0x20000;
    if (alpha < 1.0f) {
        end_alpha_blend();
    }
}
