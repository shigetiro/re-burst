// sonar-override: psov3 .text:0x803DB270 seam
// A node of a Ginja tree through Ginja's model queue, handed to the Ginja draws' seam (seam/chunk.cpp) with its matrix
// and the game's draw state: the seam draws it with the queue's next draw, and no matrix is loaded, no environment
// matrix computed and no queue kept. A tree with a model the game writes takes the game's lines (step 17g).
// ginja_draw_list_mask, ginja_blend_override and ginja_texcoord_gen_enabled are GinjaMaterial.cpp's, which no header
// declares.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"
#include "pso/render/model_render_state.h"
#include "pso/render/MaterialAlphaCompare.h"

extern s32 ginja_draw_list_mask;
extern u32 ginja_blend_override;
extern s32 ginja_texcoord_gen_enabled;

void queue_model_draw_matrix(void* model, GinjaMatrix matrix) {
    GinjaMatrix inv;
    GinjaMatrix trans;
    GinjaMatrix scale;
    {
        const preburst_ginja_state state = {
            model_render_flags, ginja_draw_flags, ginja_draw_list_mask,
            {model_material_color.r, model_material_color.g, model_material_color.b, model_material_color.a},
            material_alpha_compare_reference, ginja_blend_override,
            current_render_context != NULL ? current_render_context->textures : NULL, ginja_texcoord_gen_enabled};
        if (preburst_ginja_leaf(model, matrix, &state, 1))
            return;
    }
    GXLoadPosMtxImm(matrix, model_draw_queue_state.count * 3);
    GXLoadNrmMtxImm(matrix, model_draw_queue_state.count * 3);
    if (model_render_flags & 0x100000) {
        PSMTXScale(scale, -0.5f, -0.5f, 0.0f);
        PSMTXTrans(trans, 0.5f, 0.5f, 1.0f);
        PSMTXInverse(*current_matrix, inv);
        PSMTXTranspose(inv, inv);
        PSMTXConcat(scale, inv, inv);
        PSMTXConcat(trans, inv, model_draw_queue_texture_matrices[model_draw_queue_state.count]);
    }
    model_draw_queue_state.models[model_draw_queue_state.count] = model;
    if (++model_draw_queue_state.count == 10) {
        draw_queued_models(10);
        model_draw_queue_state.count = 0;
    }
}
