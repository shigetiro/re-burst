// SPDX-License-Identifier: GPL-3.0-or-later
// The textures of the game's lists, for the chunk draws' seam (seam/chunk.cpp): an NJS_TEXLIST's entries as
// load_list_texture reads them, each texture's surface and its header as the game loaded them, without binding
// anything; and a chunk model's polygon list and a shape motion's rows, for the models' seam (seam/models.cpp), whose
// host structures it ties to the game's. It reads the game's types, so it links only with the game, as seam/player.cpp
// does.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include "pso/render/GinjaMaterialState.h"
#include "pso/system/NinjaTypes.h"

#include <sonar/kit/ninja/ninja.h>

#include <cstddef>
#include <cstring>

// The game's tree and chunk model as the host lays them out are the kit's host structures, which
// preburst_models_compile_host hands to sl_ninja_compile_chunk_host (seam/models.cpp), on every host.
static_assert(sizeof(NJS_OBJECT) == sizeof(sl_ninja_host_object), "NJS_OBJECT is not the kit's host object");
static_assert(offsetof(NJS_OBJECT, model) == offsetof(sl_ninja_host_object, model) &&
                  offsetof(NJS_OBJECT, pos) == offsetof(sl_ninja_host_object, position) &&
                  offsetof(NJS_OBJECT, ang) == offsetof(sl_ninja_host_object, angles) &&
                  offsetof(NJS_OBJECT, scl) == offsetof(sl_ninja_host_object, scale) &&
                  offsetof(NJS_OBJECT, child) == offsetof(sl_ninja_host_object, child) &&
                  offsetof(NJS_OBJECT, sibling) == offsetof(sl_ninja_host_object, sibling) &&
                  offsetof(NJS_OBJECT, quat_w) == offsetof(sl_ninja_host_object, quaternion_w),
              "NJS_OBJECT's fields are not the kit's host object's");
static_assert(sizeof(NJS_CNK_MODEL) == sizeof(sl_ninja_host_chunk_model) &&
                  offsetof(NJS_CNK_MODEL, vertex_list) == offsetof(sl_ninja_host_chunk_model, vertices) &&
                  offsetof(NJS_CNK_MODEL, polygon_list) == offsetof(sl_ninja_host_chunk_model, polygons) &&
                  offsetof(NJS_CNK_MODEL, center) == offsetof(sl_ninja_host_chunk_model, center) &&
                  offsetof(NJS_CNK_MODEL, r) == offsetof(sl_ninja_host_chunk_model, radius),
              "NJS_CNK_MODEL's fields are not the kit's host chunk model's");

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

extern "C" uint32_t preburst_shape_motion_rows(const void* shape, sl_ninja_shape_row* rows, uint32_t row_count,
                                               sl_ninja_shape_key* keys, uint32_t key_capacity) {
    const NJS_MOTION* motion = static_cast<const NJS_MOTION*>(shape);
    if (motion == nullptr || motion->mdata == nullptr || (motion->type & (NJD_MTYPE_VERT_4 | NJD_MTYPE_NORM_5)) == 0)
        return 0;
    // A row is its channels' key pointers and then their counts, padded to a pointer (set_shape_motion_row_stride's
    // override); sample_shape_vertices takes the vertex channel first where the type has it, then the normal one.
    const size_t channels = motion->inp_fn & ~0xC0u;
    const size_t pointers = channels * sizeof(void*);
    const size_t row_size = (pointers + channels * 4 + alignof(void*) - 1) & ~(alignof(void*) - 1);
    uint32_t total = 0;
    for (uint32_t r = 0; r < row_count; ++r) {
        const auto* row = static_cast<const unsigned char*>(motion->mdata) + r * row_size;
        sl_ninja_shape_row out{};
        size_t channel = 0;
        const uint32_t types[] = {NJD_MTYPE_VERT_4, NJD_MTYPE_NORM_5};
        for (const uint32_t type : types) {
            if ((motion->type & type) == 0 || channel >= channels)
                continue;
            const NJS_MKEY_P* given = nullptr;
            std::memcpy(&given, row + channel * sizeof(void*), sizeof given);
            uint32_t count = 0;
            if (given != nullptr)
                std::memcpy(&count, row + pointers + channel * 4, sizeof count);
            ++channel;
            if (count == 0)
                continue;
            if (total + count <= key_capacity) {
                for (uint32_t k = 0; k < count; ++k)
                    keys[total + k] = sl_ninja_shape_key{given[k].keyframe, given[k].key};
                (type == NJD_MTYPE_VERT_4 ? out.positions : out.normals) = keys + total;
                (type == NJD_MTYPE_VERT_4 ? out.position_count : out.normal_count) = count;
            }
            total += count;
        }
        if (rows != nullptr)
            rows[r] = out;
    }
    return total;
}
