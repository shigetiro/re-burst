// sonar-override: psov3 .text:0x803E1D90 seam
// A texture of the draw context's list, bound to a map for the draws (seam/texture.c): the game's lines, its texels,
// format, wraps and palette name handed over as GXInitTexObj or GXInitTexObjCI and GXLoadTexObj took them.
#include "preburst_seam.h"

void load_list_texture(s32 index, s32 wrap_s, s32 wrap_t, s32 map) {
    GinjaTextureState *texture = current_render_context->textures->textures[index].texture;
    GinjaSurfaceState *surface = texture->surface;
    u32 flags = surface->header.flags;
    GXBool mipmap;
    if (flags & 0x80000000) {
        mipmap = GX_TRUE;
    } else {
        mipmap = GX_FALSE;
    }
    preburst_draw_texture((s32)list_texture_map_table[map] - GX_TEXMAP0, surface->header.pixels, surface->header.width,
                          surface->header.height, surface->header.format, wrap_s, wrap_t, mipmap,
                          (flags & 0x8000) ? (s32)texture->tlut_name : -1);
}
