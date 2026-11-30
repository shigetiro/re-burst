// sonar-override: psov3 .text:0x803DC460 seam
// A Ginja model's lists, the leaf of draw_ginja_model's walk and of the game's own queue draw: the node is handed to
// the Ginja draws' seam (seam/chunk.cpp) with the current matrix and the game's draw state, and the seam draws it with
// its tree, reading no byte of the model. A model of a tree nothing bound, or one drawn outside a Ginja entry point's
// walk, is counted there as unbound and drawn by nothing. A tree with a model the game writes takes the game's lines
// below (step 17g). With bit 2 of ginja_draw_flags set, the original falls off its end and returns what its last call
// left in r3, which a host compiler rejects in a function that returns a value. It returns 0 there, as on the other
// path.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

s32 draw_ginja_model_lists(void *model_data) {
  const GinjaModel *model = static_cast<const GinjaModel *>(model_data);
  {
    const preburst_ginja_state state = {
        model_render_flags, ginja_draw_flags, ginja_draw_list_mask,
        {model_material_color.r, model_material_color.g, model_material_color.b, model_material_color.a},
        material_alpha_compare_reference, ginja_blend_override,
        current_render_context != NULL ? current_render_context->textures : NULL, ginja_texcoord_gen_enabled};
    if (preburst_ginja_leaf(model_data, *current_matrix, &state, 0))
      return 0;
  }
  s32 secondaryCount;
  const GinjaDrawRecord *secondary;
  const GinjaDrawRecord *primary;
  s32 primaryCount;
  invalidate_ginja_inherited_state();
  if (model->vertices) {
    set_ginja_vertex_arrays(model->vertices);
  }
  ginja_draw_list_state = 0;
  if ((ginja_draw_list_mask & 1) && (ginja_draw_list_mask & 2)) {
    ginja_draw_list_state |= 8;
  }
  if (ginja_draw_list_mask & 1) {
    ginja_draw_list_state |= 1;
    primaryCount = model->primary_count;
    primary = model->primary;
    for (; primaryCount > 0; primaryCount--, primary++) {
      ginja_draw_list_state &= ~4;
      apply_ginja_material_params(primary);
      if ((ginja_draw_list_state & 8) || !(ginja_draw_list_state & 4)) {
        GXCallDisplayList(primary->display_list, primary->display_list_size);
      }
    }
  }
  if (!(ginja_draw_flags & 2)) {
    ginja_draw_list_state = 0;
    if ((ginja_draw_list_mask & 1) && (ginja_draw_list_mask & 2)) {
      ginja_draw_list_state |= 8;
    }
    if ((ginja_draw_list_mask & 2) || (ginja_draw_list_mask & 1)) {
      ginja_draw_list_state |= 2;
      secondaryCount = model->secondary_count;
      secondary = model->secondary;
      for (; secondaryCount > 0; secondaryCount--, secondary++) {
        ginja_draw_list_state &= ~4;
        apply_ginja_material_params(secondary);
        if ((ginja_draw_list_state & 8) || !(ginja_draw_list_state & 4)) {
          GXCallDisplayList(secondary->display_list, secondary->display_list_size);
        }
      }
    }
  }
  return 0;
}
