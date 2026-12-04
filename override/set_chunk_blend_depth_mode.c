// sonar-override: psov3 .text:0x803E3B6C seam
// A chunk strip's blend, depth and alpha tests: the game's lines, with GXSetBlendMode's, GXSetZCompLoc's and
// GXSetZMode's values handed to the draws' seam (preburst_draw_blend, preburst_draw_early_depth, preburst_draw_depth)
// and the alpha test by set_chunk_alpha_compare_ref's.
#include "preburst_seam.h"
void set_chunk_blend_depth_mode(s32 header, s32 textured) {
    // The two reasons the blended pass may keep depth writes.
    static const u32 texture_alpha_reason = 1;
    static const u32 model_alpha_reason = 2;
    GXBlendMode blend_mode;
    GXBlendFactor src_factor;
    GXBlendFactor dst_factor;
    u32 material_opaque;
    GinjaSurfaceState *alpha_surface;
    s32 id;
    GinjaSurfaceState *zcomp_surface;
    u32 alpha_reasons;
    if ((u32) (header & (NJD_FST_UA >> NJD_FST_SHIFT)) != 0) {
        blend_mode = GX_BM_BLEND;
    } else {
        blend_mode = GX_BM_NONE;
    }
    src_factor = (GXBlendFactor)((chunk_blend_header_bits & 0x3800) >> 11);
    dst_factor = (GXBlendFactor)((chunk_blend_header_bits & 0x700) >> 8);
    if (chunk_render_flags != 0) {
        clear_chunk_strip_blend_flags();
    }
    if (textured == 0) {
        preburst_draw_blend(blend_mode, src_factor, dst_factor, GX_LO_CLEAR);
        preburst_draw_early_depth(GX_FALSE);
        preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_FALSE);
    } else if (blend_mode != GX_BM_NONE) {
        alpha_reasons = 0;
        material_opaque = 1U;
        alpha_surface = current_render_context->textures->textures[chunk_texture_record_index].texture->surface;
        id = model_render_flags;
        if (((u32) (id & 0x10) != 0) && (1.0f != model_material_color.a)) {
            material_opaque = 0U;
        }
        if (((u32) (id & 0x20) != 0) && (0.0f != model_material_color.a)) {
            material_opaque = 0U;
        }
        if (alpha_surface->header.format == 0xEU) {
            if ((u32) (id & 0x400000) != 0) {
                if ((u32) (alpha_surface->header.flags & 0x40000000) != 0) {
                    alpha_reasons |= texture_alpha_reason;
                }
            } else {
                alpha_reasons |= texture_alpha_reason;
            }
        }
        if ((u32) (id & 1) != 0) {
            alpha_reasons |= model_alpha_reason;
        }
        if ((material_opaque != 0U) && (alpha_reasons != 0) && (src_factor == GX_BL_SRCALPHA) && (dst_factor == GX_BL_INVSRCALPHA)) {
            if (chunk_render_flags != 0) {
                chunk_render_flags |= 0x200;
            }
            preburst_draw_blend(blend_mode, src_factor, dst_factor, GX_LO_CLEAR);
            if ((u32) (model_render_flags & 0x200000) != 0) {
                preburst_draw_early_depth(GX_FALSE);
                preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
                set_chunk_alpha_compare_ref(0);
            } else {
                preburst_draw_early_depth(GX_FALSE);
                preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
                set_chunk_alpha_compare_ref(material_alpha_compare_reference);
            }
        } else {
            if (chunk_render_flags != 0) {
                chunk_render_flags |= 0x200;
            }
            if (((u32) (id & 0x01000000) != 0) && ((u32) (ginja_draw_flags & 2) == 0)) {
                preburst_draw_blend(blend_mode, src_factor, dst_factor, GX_LO_CLEAR);
                preburst_draw_early_depth(GX_FALSE);
                preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
                set_chunk_alpha_compare_ref(material_alpha_compare_reference);
            } else {
                preburst_draw_blend(blend_mode, src_factor, dst_factor, GX_LO_CLEAR);
                preburst_draw_early_depth(GX_FALSE);
                if (material_opaque != 0U) {
                    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_FALSE);
                } else {
                    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
                }
                set_chunk_alpha_compare_ref(0);
            }
        }
    } else {
        if (chunk_render_flags != 0) {
            chunk_render_flags |= 0x400;
        }
        zcomp_surface = current_render_context->textures->textures[chunk_texture_record_index].texture->surface;
        if ((zcomp_surface->header.format == 0xEU) && ((u32) (zcomp_surface->header.flags & 0x40000000) != 0)) {
            set_chunk_alpha_compare_ref(0x1F);
            preburst_draw_blend(GX_BM_NONE, src_factor, dst_factor, GX_LO_CLEAR);
            preburst_draw_early_depth(GX_FALSE);
            preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
        } else {
            preburst_draw_blend(GX_BM_NONE, src_factor, dst_factor, GX_LO_CLEAR);
            preburst_draw_early_depth(GX_TRUE);
            preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
        }
    }
    if ((u32) (model_render_flags & 0x400) != 0) {
        preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_FALSE);
    }
}
