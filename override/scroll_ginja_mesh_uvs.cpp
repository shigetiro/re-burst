// sonar-override: psov3 .text:0x8023DDC8 seam
// A scroll of a Ginja model's UVs, which writes the model's bytes (its texture coordinates, and its records' wrap with
// rewrite): when the model has the scroll's texture, it is marked written for the models' seam
// (preburst_models_written) before the first write, and its tree's draws take the game's own path until step 17g draws
// them. Everything else is the game's.
#include "preburst_seam.h"

void scroll_ginja_mesh_uvs(GinjaModel *model, s32 du, s32 dv, u16 cmd, s32 rewrite) {
    s32 found = 0;
    GinjaVertexArray *a;
    if (model->primary != 0 && has_texture_scroll_entry(model->primary, cmd) == 1) {
        found = 1;
        preburst_models_written(model);
        if (rewrite != 0) {
            set_ginja_texture_wrap_repeat(model->primary);
        }
    }
    if (model->secondary != 0 && has_texture_scroll_entry(model->secondary, cmd) == 1) {
        if (found == 0) {
            preburst_models_written(model);
        }
        found = 1;
        if (rewrite != 0) {
            set_ginja_texture_wrap_repeat(model->secondary);
        }
    }
    if (found != 0) {
        for (a = model->vertices; a != 0 && a->attribute != 0xFF; a++) {
            if (a->attribute == 5 || a->attribute == 6) {
                u16 n = a->count;
                NJS_TEX *uv = static_cast<NJS_TEX *>(a->data);
                s32 i;
                for (i = 0; i < n; i++) {
                    uv->u = static_cast<s16>(static_cast<u32>(uv->u) + static_cast<u32>(du));
                    uv->v = static_cast<s16>(static_cast<u32>(uv->v) + static_cast<u32>(dv));
                    uv++;
                }
                DCFlushRangeNoSync(a->data, a->count * 4);
            }
        }
    }
}
