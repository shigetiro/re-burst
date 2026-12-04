// sonar-override: psov3 .text:0x803DB734 seam
// A Ginja record's channel, texture coordinate and stage counts: the game's lines, the material cache's counts, totals,
// dirty bits and texture flag kept and the game's pre and post callbacks called, without GXSetNumChans, GXSetNumTexGens
// and GXSetNumTevStages, which no seam reads: the Ginja draws compile each record's counts into the kit's model at
// import (step 17b). Only the records' walk reaches it (apply_ginja_material_params, from draw_ginja_model_lists),
// which the draws' seam replaced, so no run reaches these lines.
#include "preburst_seam.h"

void set_ginja_channel_counts(u32 flags, u32 mask) {
    s32 sum;
    s32 sum2;
    s32 i;
    if ((u32)(mask & 0x1903) != 0) {
        s32 n = flags & 3;
        if ((u32)(model_render_flags & 0x80000) != 0) {
            s32 pre = ginja_material_cache.channel_offset;
            s32 post = ginja_material_cache.post_channel_count;
            ginja_material_cache.material_channel_count = n;
            sum = pre + n;
            ginja_material_cache.channel_total = post + sum;
            if (pre != 0 && ginja_pre_channel_callback != NULL) {
                ginja_pre_channel_callback(0);
            }
            for (i = 0; i < n; i++) {
                set_ginja_channel_ctrl(pre + i, flags);
            }
            if (post != 0 && ginja_post_channel_callback != NULL) {
                ginja_post_channel_callback(sum);
            }
        } else {
            for (i = 0; i < n; i++) {
                set_ginja_channel_ctrl(i, flags);
            }
        }
    }
    if ((u32)(mask & 0xF0) != 0) {
        u8 n = (u32)(flags & 0xF0) >> 4;
        if ((u32)(model_render_flags & 0x80000) != 0) {
            s32 pre = ginja_material_cache.texgen_offset;
            s32 post = ginja_material_cache.post_texgen_count;
            ginja_material_cache.material_texgen_count = n;
            sum = pre + n;
            ginja_material_cache.texgen_total = post + sum;
            if (pre != 0 && ginja_pre_texgen_callback != NULL) {
                ginja_pre_texgen_callback(0);
            }
            if (post != 0 && ginja_post_texgen_callback != NULL) {
                ginja_post_texgen_callback(sum);
            }
        }
        ginja_material_cache.dirty[10] = -1;
        ginja_material_cache.blend_valid |= 4;
        ginja_material_cache.textured = n;
    }
    if ((u32)(mask & 0xF0000) != 0) {
        u8 n = (u32)(flags & 0xF0000) >> 16;
        if ((u32)(model_render_flags & 0x80000) != 0) {
            s32 pre = ginja_material_cache.tev_stage_offset;
            s32 post = ginja_material_cache.post_tev_stage_count;
            ginja_material_cache.material_tev_stage_count = n;
            sum2 = pre + n;
            ginja_material_cache.tev_stage_total = post + sum2;
            if (pre != 0 && ginja_pre_tev_callback != NULL) {
                ginja_pre_tev_callback(0);
            }
            if (post != 0 && ginja_post_tev_callback != NULL) {
                ginja_post_tev_callback(sum2);
            }
        }
        ginja_material_cache.dirty[9] = -1;
    }
}
