// sonar-override: psov3 .text:0x803DC460 seam
// A Ginja model's lists, the leaf of draw_ginja_model's walk and of the game's own queue draw: the node is handed to
// the Ginja draws' seam (seam/chunk.cpp) with the current matrix and the game's draw state, and the seam draws it with
// its tree, reading no byte of the model. A model of a tree nothing bound, or one drawn outside a Ginja entry point's
// walk, is counted there as unbound and drawn by nothing. A model the game writes is drawn with the values written
// (preburst_models_ginja_scrolled and preburst_models_ginja_slot), so the game's own lines, which called the records'
// display lists, are not kept. With bit 2 of ginja_draw_flags set, the original falls off its end and returns what
// its last call left in r3; it returns 0 here, as on the other path. Nothing retires it: it is the draws' seam.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

s32 draw_ginja_model_lists(void *model_data) {
  const preburst_ginja_state state = {
      model_render_flags, ginja_draw_flags, ginja_draw_list_mask,
      {model_material_color.r, model_material_color.g, model_material_color.b, model_material_color.a},
      material_alpha_compare_reference, ginja_blend_override,
      current_render_context != NULL ? current_render_context->textures : NULL, ginja_texcoord_gen_enabled,
      ginja_material_cache.post_tev_stage_count, ginja_material_cache.post_texgen_count};
  preburst_ginja_leaf(model_data, *current_matrix, &state, 0);
  return 0;
}
