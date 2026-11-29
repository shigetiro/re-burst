// sonar-override: psov3 .text:0x803DC460 portability
// With bit 2 of ginja_draw_flags set, the original falls off its end and returns what its last call left in r3, which
// a host compiler rejects in a function that returns a value. It returns 0 there, as on the other path. Each model it
// draws is counted for the models' seam, which counts those nothing bound at their load (seam/models.cpp).
#include "preburst_seam.h"

s32 draw_ginja_model_lists(void *model_data) {
  const GinjaModel *model = static_cast<const GinjaModel *>(model_data);
  preburst_models_drawn(model_data, 1);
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
