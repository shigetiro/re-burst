// sonar-override: psov3 .text:0x803E224C seam
// The draw context's texture, bound to map 0 for the draws (seam/texture.c): the game's lines, its texels, format,
// wraps and palette name handed over as GXInitTexObj or GXInitTexObjCI and GXLoadTexObj took them.
#include "preburst_seam.h"

void load_context_texture_obj(void) {
    GinjaSceneState *context = current_render_context;
    GinjaTextureHeader *header = context->texture_header;
    u32 flags = header->flags;
    GXBool mipmap;
    u32 attr;
    GXTexWrapMode wrap_t;
    GXTexWrapMode wrap_s;
    if (flags & 0x80000000) {
        mipmap = GX_TRUE;
    } else {
        mipmap = GX_FALSE;
    }
    attr = context->blend_mode;
    wrap_t = GX_REPEAT;
    wrap_s = GX_REPEAT;
    if (attr & NJD_FLAG_CLAMP_U) {
        wrap_s = GX_CLAMP;
    } else if (attr & NJD_FLAG_FLIP_U) {
        wrap_s = GX_MIRROR;
    }
    if (attr & NJD_FLAG_CLAMP_V) {
        wrap_t = GX_CLAMP;
    } else if (attr & NJD_FLAG_FLIP_V) {
        wrap_t = GX_MIRROR;
    }
    preburst_draw_texture(0, header->pixels, header->width, header->height, header->format, wrap_s, wrap_t, mipmap,
                          (flags & 0x8000) ? (s32)context->tlut_name : -1);
}
