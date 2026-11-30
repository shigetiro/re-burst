// SPDX-License-Identifier: GPL-3.0-or-later
// The textures of the game's lists, for the chunk draws' seam (seam/chunk.cpp): an NJS_TEXLIST's entries as
// load_list_texture reads them, each texture's surface and its header as the game loaded them, without binding
// anything; and a chunk model's polygon list, for the models' seam (seam/models.cpp). It reads the game's types, so it
// links only with the game, as seam/player.cpp does.
#include "preburst_seam.h"

#include "pso/render/GinjaMaterialState.h"
#include "pso/system/NinjaTypes.h"

extern "C" uint32_t preburst_chunk_list_count(const void* list) {
    const NJS_TEXLIST* textures = static_cast<const NJS_TEXLIST*>(list);
    return textures != nullptr && textures->textures != nullptr ? textures->nbTexture : 0u;
}

extern "C" int preburst_chunk_list_texture(const void* list, uint32_t i, preburst_chunk_texture* out) {
    const NJS_TEXLIST* textures = static_cast<const NJS_TEXLIST*>(list);
    if (textures == nullptr || textures->textures == nullptr || i >= textures->nbTexture || out == nullptr)
        return 0;
    const GinjaTextureState* texture = textures->textures[i].texture;
    if (texture == nullptr || texture->surface == nullptr || texture->surface->header.pixels == nullptr)
        return 0;
    const GinjaTextureHeader& header = texture->surface->header;
    out->texels = header.pixels;
    out->width = header.width;
    out->height = header.height;
    out->format = header.format;
    out->flags = header.flags;
    out->tlut = (header.flags & 0x8000u) != 0 ? static_cast<int32_t>(texture->tlut_name) : -1;
    return 1;
}

extern "C" const void* preburst_chunk_model_polygon_list(const void* model, uint64_t room) {
    return model != nullptr && room >= sizeof(NJS_CNK_MODEL) ? static_cast<const NJS_CNK_MODEL*>(model)->polygon_list
                                                             : nullptr;
}
