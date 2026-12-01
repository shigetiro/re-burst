// sonar-override: psov3 .text:0x803DB390 seam
// The queue's last draw, handed to the Ginja draws' seam (seam/chunk.cpp): the nodes queued since its last draw are
// drawn in the game's draw state now, and no matrix is loaded. The game's own line, the draw of its queue, is not
// kept: queue_model_draw_matrix queues nothing there. The globals of GinjaMaterial.cpp no header declares are declared
// as queue_model_draw_matrix's are. Nothing retires it: it is the draws' seam.
#include "preburst_seam.h"
#include "pso/render/GinjaMaterialCache.h"
#include "pso/render/RenderSbssGlobals.h"
#include "pso/render/model_render_state.h"
#include "pso/render/MaterialAlphaCompare.h"

extern s32 ginja_draw_list_mask;
extern u32 ginja_blend_override;
extern s32 ginja_texcoord_gen_enabled;
extern GinjaMaterialCache ginja_material_cache;

void flush_model_draw_queue() {
    const preburst_ginja_state state = {
        model_render_flags, ginja_draw_flags, ginja_draw_list_mask,
        {model_material_color.r, model_material_color.g, model_material_color.b, model_material_color.a},
        material_alpha_compare_reference, ginja_blend_override,
        current_render_context != NULL ? current_render_context->textures : NULL, ginja_texcoord_gen_enabled,
        ginja_material_cache.post_tev_stage_count, ginja_material_cache.post_texgen_count};
    preburst_ginja_flush(&state);
}
