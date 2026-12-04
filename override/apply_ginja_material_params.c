// sonar-override: psov3 .text:0x803DBE1C seam
// A Ginja record's material: the game's lines, with GXSetBlendMode's, GXSetZCompLoc's, GXSetZMode's and
// GXSetAlphaCompare's values handed to the draws' seam (preburst_draw_blend, preburst_draw_early_depth,
// preburst_draw_depth, preburst_draw_alpha_compare). Only the records' walk calls it, which the draws' seam replaced
// (draw_ginja_model_lists): the Ginja draws compile each record's material into the kit's model at import (step 17b)
// and no run reaches these lines.
#include "preburst_seam.h"

void apply_ginja_material_params(const GinjaDrawRecord *record) {
    GinjaSurfaceState *surface;
    const GinjaParameter *parameter = record->parameters;
    s32 count = record->parameter_count;
    for (; count > 0; --count, ++parameter) {
        u32 changed = update_ginja_cached_parameter(parameter->kind, parameter->value);
        if (changed != 0) {
            ginja_parameter_handlers[parameter->kind](parameter->value, changed);
        }
    }
    if ((u32)(ginja_draw_flags & 2) != 0) {
        preburst_draw_blend(GX_BM_NONE, GX_BL_ZERO, GX_BL_ZERO, GX_LO_CLEAR);
    } else if ((u32)(model_render_flags & 0x800000) != 0) {
        preburst_draw_early_depth(GX_FALSE);
        preburst_draw_depth(GX_TRUE, GX_ALWAYS, GX_FALSE);
    } else if (ginja_material_cache.textured == 0) {
        u32 blend = ginja_material_cache.blend;
        GXBlendMode mode;
        if ((u32)(model_render_flags & 0x8000) != 0) {
            blend = ginja_blend_override;
        }
        mode = (GXBlendMode)((blend & 0xC000) >> 14);
        preburst_draw_blend(mode, (GXBlendFactor)((blend & 0x3800) >> 11), (GXBlendFactor)((blend & 0x700) >> 8),
                       (GXLogicOp)(blend & 0xFF));
        preburst_draw_early_depth(GX_FALSE);
        if (mode != GX_BM_NONE) {
            preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_FALSE);
        } else {
            preburst_draw_depth(GX_TRUE, GX_LESS, GX_TRUE);
        }
    } else if (ginja_material_cache.blend_valid != 0) {
        u32 blend = ginja_material_cache.blend;
        GXBlendMode mode = (GXBlendMode)((blend & 0xC000) >> 14);
        GXBlendFactor source = (GXBlendFactor)((blend & 0x3800) >> 11);
        GXBlendFactor destination = (GXBlendFactor)((blend & 0x700) >> 8);
        GXLogicOp operation = (GXLogicOp)(blend & 0xFF);
        if ((u32)(model_render_flags & 0x400) != 0) {
            preburst_draw_blend(mode, source, destination, operation);
            preburst_draw_early_depth(GX_FALSE);
            preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_FALSE);
        } else if ((u32)(model_render_flags & 1) != 0) {
            if ((u32)(model_render_flags & 0x8000) != 0) {
                u16 texture = ginja_material_cache.texture & 0x1FFF;
                u8 opaque = 1;
                const u32 *format;
                if ((u32)(ginja_draw_list_state & 8) == 0 &&
                    (u32)(ginja_draw_list_state & 2) != 0 &&
                    (ginja_draw_list_mask & 1)) {
                    ginja_draw_list_state |= 4;
                    return;
                }
                if ((u32)(model_render_flags & 0x10) != 0 &&
                    1.0f != model_material_color.a) {
                    opaque = 0;
                }
                if ((u32)(model_render_flags & 0x20) != 0 &&
                    0.0f != model_material_color.a) {
                    opaque = 0;
                }
                format = &current_render_context->textures->textures[texture].texture->surface->header.format;
                preburst_draw_early_depth(GX_FALSE);
                if (opaque) {
                    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_FALSE);
                    ginja_set_alpha_compare(0);
                } else if (*format == GX_TF_CMPR) {
                    preburst_draw_early_depth(GX_FALSE);
                    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
                    ginja_set_alpha_compare(0);
                } else {
                    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
                }
                preburst_draw_blend(mode, source, destination, operation);
            } else {
                if ((u32)(ginja_draw_list_state & 2) != 0 && (ginja_draw_list_mask & 1)) {
                    ginja_draw_list_state |= 4;
                    return;
                }
                preburst_draw_blend(mode, source, destination, operation);
            }
        } else if (mode != GX_BM_NONE) {
            surface = current_render_context->textures->textures[
                ginja_material_cache.texture & 0x1FFF].texture->surface;
            if (ginja_material_cache.textured != 0 && surface->header.format == GX_TF_CMPR &&
                source == GX_BL_SRCALPHA && destination == GX_BL_INVSRCALPHA && (surface->header.flags & 0x40000000) != 0) {
                if ((u32)(ginja_draw_list_state & 8) == 0 &&
                    (u32)(ginja_draw_list_state & 2) != 0 && (ginja_draw_list_mask & 2)) {
                    ginja_draw_list_state |= 4;
                    return;
                }
                preburst_draw_blend(GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_SET);
                preburst_draw_early_depth(GX_FALSE);
                preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
                ginja_set_alpha_compare(material_alpha_compare_reference);
            } else {
                if ((u32)(ginja_draw_list_state & 8) == 0 &&
                    (u32)(ginja_draw_list_state & 2) != 0 && (ginja_draw_list_mask & 1)) {
                    ginja_draw_list_state |= 4;
                    return;
                }
                if ((u32)(model_render_flags & 0x1000000) != 0 &&
                    (u32)(ginja_draw_flags & 2) == 0) {
                    preburst_draw_blend(mode, source, destination, operation);
                    preburst_draw_early_depth(GX_FALSE);
                    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
                    ginja_set_alpha_compare(material_alpha_compare_reference);
                } else {
                    preburst_draw_blend(mode, source, destination, operation);
                    preburst_draw_early_depth(GX_FALSE);
                    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_FALSE);
                    ginja_set_alpha_compare(0);
                }
            }
        } else {
            surface = current_render_context->textures->textures[
                ginja_material_cache.texture & 0x1FFF].texture->surface;
            if (surface->header.format == GX_TF_CMPR && (surface->header.flags & 0x40000000) == 0) {
                preburst_draw_blend(GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_SET);
                preburst_draw_early_depth(GX_TRUE);
                preburst_draw_depth(GX_TRUE, GX_LESS, GX_TRUE);
            } else {
                preburst_draw_alpha_compare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
                preburst_draw_blend(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
                preburst_draw_early_depth(GX_FALSE);
                preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
            }
        }
    }
}
