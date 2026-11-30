// sonar-override: psov3 .text:0x8023DDC8 seam
// A scroll of a Ginja model's UVs. When the first record of a list has the scroll's texture, the console steps every
// 16-bit texture coordinate of the model and, with rewrite, sets that record's wraps to repeat, all in the model's
// bytes, which a draw then reads. Here the step and the lists whose wraps repeat are values for the models' seam
// (preburst_models_ginja_scrolled), which sums the steps; the model's draws hand them to the Ninja kit, and nothing of
// the model is written. The test of the records is the game's. Nothing retires it: it is the seam of a write into a
// model.
#include "preburst_seam.h"

void scroll_ginja_mesh_uvs(GinjaModel *model, s32 du, s32 dv, u16 cmd, s32 rewrite) {
    u32 lists = 0;
    if (model->primary != 0 && has_texture_scroll_entry(model->primary, cmd) == 1) {
        lists |= 1;
    }
    if (model->secondary != 0 && has_texture_scroll_entry(model->secondary, cmd) == 1) {
        lists |= 2;
    }
    if (lists != 0) {
        preburst_models_ginja_scrolled(model, du, dv, rewrite != 0 ? lists : 0);
    }
}
