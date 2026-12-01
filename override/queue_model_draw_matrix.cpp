// sonar-override: psov3 .text:0x803DB270 seam
// A node of a Ginja tree through Ginja's model queue, handed to the Ginja draws' seam (seam/chunk.cpp) with its matrix
// and the game's draw state: the seam draws it with the queue's next draw, and no matrix is loaded, no environment
// matrix computed and no queue kept: the game's own lines, which loaded GX's matrices and queued the model, are not
// kept. Nothing retires it: it is the draws' seam.
// ginja_draw_list_mask, ginja_blend_override, ginja_texcoord_gen_enabled and ginja_material_cache, whose post counts
// the state carries, are GinjaMaterial.cpp's, which no header declares.
#include "preburst_seam.h"
#include "pso/render/GinjaMaterialCache.h"
#include "pso/render/RenderSbssGlobals.h"
#include "pso/render/model_render_state.h"
#include "pso/render/MaterialAlphaCompare.h"

extern s32 ginja_draw_list_mask;
extern u32 ginja_blend_override;
extern s32 ginja_texcoord_gen_enabled;
extern GinjaMaterialCache ginja_material_cache;

void queue_model_draw_matrix(void* model, GinjaMatrix matrix) {
    const preburst_ginja_state state = {
        model_render_flags, ginja_draw_flags, ginja_draw_list_mask,
        {model_material_color.r, model_material_color.g, model_material_color.b, model_material_color.a},
        material_alpha_compare_reference, ginja_blend_override,
        current_render_context != NULL ? current_render_context->textures : NULL, ginja_texcoord_gen_enabled,
        ginja_material_cache.post_tev_stage_count, ginja_material_cache.post_texgen_count};
    preburst_ginja_leaf(model, matrix, &state, 1);
}
