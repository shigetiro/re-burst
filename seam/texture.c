// SPDX-License-Identifier: GPL-3.0-or-later
// The textures the game's draws read, on sonarlib's GX formats (formats/gx): the texels each texture map was bound to
// (preburst_draw_texture), the palette each name was loaded with (preburst_draw_tlut), and core's textures made from
// them through formats/gx's texture cache.
//
// A level's texels are hashed when first drawn, and the hash is kept, by their address, until the game writes or frees
// them (preburst_draw_texels_changed): a draw of texels the game holds unchanged hashes nothing. Each function that
// writes or frees texels after they are drawn has an override that says so; preburst_texture_check proves it, by
// hashing every drawn texture again. A mipmapped texture is hashed whole each time it is made, through
// sl_gx_texture_cache_get.
//
// The chunk draws' textures (seam/chunk.cpp) are their lists' as the game loaded them, made through the same cache by
// preburst_texture_of, which keeps each texture by its texels for the frame.
//
// A texture the game loads into a slot is made then, under the load, by preburst_texture_loaded, and the cache holds
// it until its texels change: its first draw, and a draw after any number of frames without one, decodes nothing.
//
// Texels the game copies the frame into (GXCopyTex) are core's copy target instead (preburst_texture_copy_target): a
// draw that binds them samples what core's copy wrote, as the console samples what its copy wrote, and they are never
// decoded or hashed. The scene's capture, which the view records only once a draw reads it (preburst_view_capture), is
// watched: each read of its texels, by a map's bind or a list's texture, tells the view, which records it at the
// first; a map's draw asks whether the copy target holds the game's last copy (preburst_texture_held).
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/fmt/gx/texture.h>
#include <sonar/fmt/gx/texture_cache.h>
#include <sonar/hash.h>
#include <sonar/log.h>

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// A map's bind, as GXInitTexObj, GXInitTexObjLOD and GXLoadTexObj made it.
typedef struct bind {
    const void* texels;
    size_t size; // the levels' bytes, from texels
    uint32_t width, height;
    int32_t tlut; // the palette's name, or -1
    float min_lod, max_lod, lod_bias;
    uint8_t format, wrap_s, wrap_t, levels, min_filter, mag_filter;
} bind;

// A map's texture as core's, made from its bind, and whether it must be made again.
typedef struct map {
    bind bind;
    sl_texture texture;
    sl_sampler_desc sampler;
    uint8_t stale;
} map;

// A name's palette, as TMEM holds it.
typedef struct palette {
    uint16_t* entries;
    uint32_t count, capacity;
    uint8_t format;
} palette;

// A level's kept hash. valid is 0 once its texels changed; the address keeps its slot.
typedef struct kept {
    uintptr_t texels;
    size_t size;
    uint64_t hash;
    uint8_t valid;
} kept;

// A texture preburst_texture_of made, kept by its texels for the frame it was made in.
typedef struct made_texture {
    const void* texels;
    size_t size;
    uint32_t width, height, frame, generation;
    int32_t tlut;
    uint8_t format, mipmap;
    sl_texture texture;
} made_texture;

// A copy target: the texels the game copies the frame into, and core's texture the copy writes in their place.
typedef struct copy_target {
    const void* texels;
    size_t size; // the bytes the game's texels take, which a write to them overlaps
    uint32_t width, height;
    sl_texture texture;
} copy_target;

// A CPU-updated dynamic texture (menu font pages, indirect distortion buffers): kept in one SL_TEXTURE_DYNAMIC handle
// and decoded/uploaded at most once per frame before submit.
typedef struct dynamic_target {
    const void* texels;
    size_t size;
    uint32_t width, height, generation;
    int32_t tlut;
    uint8_t format, target, dirty, drawn;
    sl_texture texture;
} dynamic_target;

#if defined(__DREAMCAST__)
enum { made_slots = 256, copy_slots = 8, dynamic_slots = 8, resident_slots = 1024 };
typedef struct resident_target {
    const void* token;
    sl_texture texture;
    uint8_t state; // 0: empty, 1: live, 2: tombstone
} resident_target;
static resident_target residents[resident_slots];
static int32_t direct_upload_depth;
#else
enum { made_slots = 1024, copy_slots = 8, dynamic_slots = 8 };
#endif

static map maps[PREBURST_TEXTURE_MAPS];
static made_texture made[made_slots];
static uint32_t frame_stamp = 1, palette_generation;
static palette palettes[PREBURST_TLUT_NAMES];
static kept* kept_table; // open addressing on the address, linear probing, a power of two of slots
static uint32_t kept_slots, kept_used;
static sl_gx_texture_cache* cache;
static int checking;
static uint64_t stale_binds;
static copy_target targets[copy_slots];
static dynamic_target dynamics[dynamic_slots];
static uint8_t* dynamic_decoded;
static size_t dynamic_decoded_cap;

static int is_ci(uint32_t format) {
    return format == SL_GX_TF_CI4 || format == SL_GX_TF_CI8 || format == SL_GX_TF_CI14X2;
}

// --- The kept hashes ----------------------------------------------------------------------------------------------

static uint32_t slot_of(uintptr_t texels, uint32_t slots) {
    return (uint32_t)(((uint64_t)texels * 0x9E3779B97F4A7C15ull) >> 32) & (slots - 1);
}

// The slot of texels, filled or the empty one it would take; NULL with no table.
static kept* find_slot(uintptr_t texels) {
    if (kept_slots == 0)
        return NULL;
    for (uint32_t i = slot_of(texels, kept_slots);; i = (i + 1) & (kept_slots - 1))
        if (kept_table[i].texels == texels || kept_table[i].texels == 0)
            return &kept_table[i];
}

// Doubles the table, or makes its first; 0 when memory runs out.
static int grow(void) {
    const uint32_t slots = kept_slots ? kept_slots * 2 : 256;
    kept* table = calloc(slots, sizeof *table);
    if (table == NULL)
        return 0;
    for (uint32_t i = 0; i < kept_slots; i++) {
        if (kept_table[i].texels == 0)
            continue;
        uint32_t j = slot_of(kept_table[i].texels, slots);
        while (table[j].texels != 0)
            j = (j + 1) & (slots - 1);
        table[j] = kept_table[i];
    }
    free(kept_table);
    kept_table = table;
    kept_slots = slots;
    return 1;
}

// The hash of a level's size bytes at texels, kept from when they were last hashed unless they changed since. Checked
// against the texels while checking. Hashed and not kept when memory runs out.
static uint64_t kept_hash(const void* texels, size_t size) {
    const uintptr_t key = (uintptr_t)texels;
    kept* slot = find_slot(key);
    if (slot == NULL || (slot->texels == 0 && (kept_used + 1) * 2 > kept_slots)) {
        if (!grow())
            return sl_hash_xxh3(texels, size, 0);
        slot = find_slot(key);
    }
    if (slot->texels == key && slot->valid && slot->size == size) {
        if (checking) {
            const uint64_t hash = sl_hash_xxh3(texels, size, 0);
            if (hash != slot->hash) {
                stale_binds++;
                SL_WARN("preburst.texture", "the texels at %p changed with their hash kept: a write the seams miss",
                        texels);
                slot->hash = hash;
            }
        }
        return slot->hash;
    }
    if (slot->texels == 0)
        kept_used++;
    slot->texels = key;
    slot->size = size;
    slot->hash = sl_hash_xxh3(texels, size, 0);
    slot->valid = 1;
    return slot->hash;
}

// --- The copy targets ---------------------------------------------------------------------------------------------

// The texels of the scene's capture (preburst_texture_watch), or NULL.
static const void* watched;

// The copy target the copies write at texels, or NULL.
static const copy_target* target_at(const void* texels) {
    if (texels == NULL)
        return NULL;
    for (uint32_t i = 0; i < copy_slots; i++)
        if (targets[i].texels == texels)
            return &targets[i];
    return NULL;
}

static dynamic_target* dynamic_at(const void* texels) {
    if (texels == NULL)
        return NULL;
    for (uint32_t i = 0; i < dynamic_slots; i++)
        if (dynamics[i].texels == texels)
            return &dynamics[i];
    return NULL;
}

#if defined(__DREAMCAST__)
static resident_target* resident_find(const void* token) {
    if (token == NULL)
        return NULL;
    const uint32_t start = slot_of((uintptr_t)token, resident_slots);
    for (uint32_t step = 0; step < resident_slots; step++) {
        resident_target* r = &residents[(start + step) & (resident_slots - 1)];
        if (r->state == 0)
            return NULL;
        if (r->state == 1 && r->token == token)
            return r;
    }
    return NULL;
}

static void resident_release(const void* token) {
    resident_target* r = resident_find(token);
    if (r == NULL)
        return;
    if (r->texture.id != 0)
        sl_texture_release(r->texture);
    r->token = NULL;
    r->texture = (sl_texture){0};
    r->state = 2;
}

static void resident_store(const void* token, sl_texture texture) {
    if (token == NULL)
        return;
    const uint32_t start = slot_of((uintptr_t)token, resident_slots);
    resident_target* first_free = NULL;
    for (uint32_t step = 0; step < resident_slots; step++) {
        resident_target* r = &residents[(start + step) & (resident_slots - 1)];
        if (r->state == 1 && r->token == token) {
            if (r->texture.id != 0)
                sl_texture_release(r->texture);
            r->texture = texture;
            return;
        }
        if (r->state != 1 && first_free == NULL)
            first_free = r;
        if (r->state == 0)
            break;
    }
    if (first_free != NULL) {
        first_free->token = token;
        first_free->texture = texture;
        first_free->state = 1;
    } else if (texture.id != 0) {
        sl_texture_release(texture);
    }
}
#endif

void preburst_texture_direct_upload(int32_t enable) {
#if defined(__DREAMCAST__)
    if (enable)
        direct_upload_depth++;
    else if (direct_upload_depth > 0)
        direct_upload_depth--;
#else
    (void)enable;
#endif
}

int32_t preburst_texture_is_direct_upload(void) {
#if defined(__DREAMCAST__)
    return direct_upload_depth > 0 ? 1 : 0;
#else
    return 0;
#endif
}

void preburst_texture_loaded_direct(const void* token, const void* src_texels, uint32_t width, uint32_t height,
                                    int32_t format, int32_t mipmap) {
#if defined(__DREAMCAST__)
    if (token == NULL || src_texels == NULL || width == 0 || height == 0 || format < 0 || format > 0xFF ||
        is_ci((uint32_t)format))
        return;
    // On Dreamcast, PowerVR2 textures are capped at <= 8,192 texels (16 KiB at 16-bit); if a mipmapped texture is
    // larger, step directly to its pre-filtered mip level instead of decoding a 256 KiB-1 MiB RGBA8 scratch buffer.
    const uint8_t* ptr = (const uint8_t*)src_texels;
    while (mipmap && width > 8 && height > 8 && (uint64_t)width * height > 8192u) {
        const size_t skip = sl_gx_texture_size((sl_gx_texture_format)format, width, height);
        if (skip == 0)
            break;
        ptr += skip;
        width >>= 1;
        height >>= 1;
    }
    const size_t src_size = sl_gx_texture_size((sl_gx_texture_format)format, width, height);
    if (src_size == 0)
        return;
    sl_gx_target target = sl_gx_native_target((sl_gx_texture_format)format);
    if (target > SL_GX_TARGET_RGB565)
        target = SL_GX_TARGET_RGBA8;
    const sl_gx_texture level = {
        .format = (sl_gx_texture_format)format, .width = width, .height = height, .data = ptr, .size = src_size};
    const size_t bytes = sl_gx_texture_decoded_size(&level, target);
    if (bytes == 0)
        return;
    // Large RGBA8 textures (256x256 = 256 KiB, 512x512 = 1 MiB) would spike C-heap and are downscaled to <= 128x128
    // 16-bit by Gl1Driver anyway. Decode in 16-row GX tile bands (<= 32 KiB scratch) and box-filter directly into
    // 16-bit RGBA4444 (<= 32 KiB) so neither dynamic_decoded nor sl_texture_create ever spikes C-heap.
    if (target == SL_GX_TARGET_RGBA8 && (uint64_t)width * height > 8192u && width >= 16u && height >= 16u &&
        (width & 15u) == 0 && (height & 15u) == 0) {
        uint32_t out_w = width;
        uint32_t out_h = height;
        while ((uint64_t)out_w * out_h > 8192u && (out_w > 16u || out_h > 16u)) {
            if (out_w >= out_h && out_w > 16u)
                out_w >>= 1;
            else if (out_h > 16u)
                out_h >>= 1;
            else
                break;
        }
        const uint32_t sx = width / out_w;
        const uint32_t sy = height / out_h;
        const uint32_t samples = sx * sy;
        const uint32_t band_h = 16u;
        const size_t band_src_bytes = sl_gx_texture_size((sl_gx_texture_format)format, width, band_h);
        const size_t band_rgba_bytes = (size_t)width * band_h * 4u;
        const size_t out_bytes = (size_t)out_w * out_h * 2u;
        uint16_t* out16 = (uint16_t*)malloc(out_bytes);
        if (out16 != NULL && band_src_bytes > 0) {
            if (band_rgba_bytes > dynamic_decoded_cap) {
                uint8_t* grown = realloc(dynamic_decoded, band_rgba_bytes);
                if (grown != NULL) {
                    dynamic_decoded = grown;
                    dynamic_decoded_cap = band_rgba_bytes;
                }
            }
            if (dynamic_decoded != NULL && dynamic_decoded_cap >= band_rgba_bytes) {
                int ok = 1;
                for (uint32_t y = 0; y < height; y += band_h) {
                    const uint32_t rows = (y + band_h <= height) ? band_h : (height - y);
                    const size_t cur_src = sl_gx_texture_size((sl_gx_texture_format)format, width, rows);
                    const size_t cur_dst = (size_t)width * rows * 4u;
                    const sl_gx_texture band = {.format = (sl_gx_texture_format)format,
                                                .width = width,
                                                .height = rows,
                                                .data = ptr + (size_t)(y / band_h) * band_src_bytes,
                                                .size = cur_src};
                    if (sl_gx_texture_decode(&band, SL_GX_TARGET_RGBA8, dynamic_decoded, cur_dst) != cur_dst) {
                        ok = 0;
                        break;
                    }
                    for (uint32_t by = 0; by < rows; by += sy) {
                        uint16_t* dst_row = out16 + (size_t)((y + by) / sy) * out_w;
                        for (uint32_t ox = 0; ox < out_w; ++ox) {
                            uint32_t r = 0, g = 0, b = 0, a = 0;
                            for (uint32_t dy = 0; dy < sy; ++dy) {
                                const uint8_t* rowp =
                                    dynamic_decoded + (size_t)(by + dy) * width * 4u + (size_t)ox * sx * 4u;
                                for (uint32_t dx = 0; dx < sx; ++dx) {
                                    r += rowp[dx * 4u];
                                    g += rowp[dx * 4u + 1u];
                                    b += rowp[dx * 4u + 2u];
                                    a += rowp[dx * 4u + 3u];
                                }
                            }
                            r = (r / samples) >> 4;
                            g = (g / samples) >> 4;
                            b = (b / samples) >> 4;
                            a = (a / samples) >> 4;
                            dst_row[ox] = (uint16_t)((r << 12) | (g << 8) | (b << 4) | a);
                        }
                    }
                }
                if (ok) {
                    sl_texture_desc desc = {SL_SIZE(sl_texture_desc)};
                    desc.width = out_w;
                    desc.height = out_h;
                    desc.format = SL_TEXTURE_RGBA4444;
                    desc.mip_count = 1;
                    desc.data = out16;
                    desc.debug_name = "preburst gvm";
                    const sl_texture tex = sl_texture_create(&desc);
                    if (tex.id != 0)
                        resident_store(token, tex);
                }
            }
            free(out16);
            if (dynamic_decoded_cap > 16384u) {
                free(dynamic_decoded);
                dynamic_decoded = NULL;
                dynamic_decoded_cap = 0;
            }
            return;
        }
        free(out16);
        return;
    }
    if (bytes > dynamic_decoded_cap) {
        uint8_t* grown = realloc(dynamic_decoded, bytes);
        if (grown == NULL)
            return;
        dynamic_decoded = grown;
        dynamic_decoded_cap = bytes;
    }
    if (sl_gx_texture_decode(&level, target, dynamic_decoded, bytes) != bytes)
        return;
    sl_texture_desc desc = {SL_SIZE(sl_texture_desc)};
    desc.width = width;
    desc.height = height;
    desc.mip_count = 1;
    desc.debug_name = "preburst gvm";
    if (target == SL_GX_TARGET_RGBA8) {
        // Pack RGBA8 -> 16-bit RGBA4444 in-place so sl_texture_create transfers half the bytes.
        uint16_t* dst16 = (uint16_t*)dynamic_decoded;
        const size_t count = (size_t)width * height;
        for (size_t i = 0; i < count; ++i) {
            const uint8_t* p = dynamic_decoded + i * 4u;
            dst16[i] = (uint16_t)(((p[0] & 0xF0u) << 8) | ((p[1] & 0xF0u) << 4) | (p[2] & 0xF0u) | (p[3] >> 4));
        }
        desc.format = SL_TEXTURE_RGBA4444;
        desc.data = dst16;
    } else {
        desc.format = (sl_texture_format)target;
        desc.data = dynamic_decoded;
    }
    const sl_texture tex = sl_texture_create(&desc);
    if (tex.id != 0)
        resident_store(token, tex);
    if (dynamic_decoded_cap > 16384u) {
        free(dynamic_decoded);
        dynamic_decoded = NULL;
        dynamic_decoded_cap = 0;
    }
#else
    (void)token;
    (void)src_texels;
    (void)width;
    (void)height;
    (void)format;
    (void)mipmap;
#endif
}

#if defined(__DREAMCAST__)
int32_t preburst_texture_loaded_ci_direct(const void* token, const void* src_texels, uint32_t width, uint32_t height,
                                          int32_t format, int32_t mipmap, int32_t tlut_name) {
    if (token == NULL || src_texels == NULL || width == 0 || height == 0 || format < 0 || format > 0xFF ||
        !is_ci((uint32_t)format) || tlut_name < 0 || tlut_name >= PREBURST_TLUT_NAMES)
        return 0;
    const palette* pal = &palettes[tlut_name];
    if (pal->entries == NULL || pal->count == 0)
        return 0;
    const uint8_t* ptr = (const uint8_t*)src_texels;
    while (mipmap && width > 8 && height > 8 && (uint64_t)width * height > 16384u) {
        const size_t skip = sl_gx_texture_size((sl_gx_texture_format)format, width, height);
        if (skip == 0)
            break;
        ptr += skip;
        width >>= 1;
        height >>= 1;
    }
    const size_t src_size = sl_gx_texture_size((sl_gx_texture_format)format, width, height);
    if (src_size == 0)
        return 0;
    // Decode in 16-row GX tile bands (<= 16 KiB RGBA8 scratch) and pack directly to 16-bit RGBA4444 (<= 32 KiB for
    // 128x128 HUD sheets so HUD icons/text remain crisp while reclaiming 640-840 KiB of permanent Main-RAM CI buffers).
    uint32_t out_w = width;
    uint32_t out_h = height;
    while ((uint64_t)out_w * out_h > 16384u && (out_w > 16u || out_h > 16u)) {
        if (out_w >= out_h && out_w > 16u)
            out_w >>= 1;
        else if (out_h > 16u)
            out_h >>= 1;
        else
            break;
    }
    if ((width % out_w) != 0 || (height % out_h) != 0 || (width & 7u) != 0 || (height & 7u) != 0)
        return 0;
    const uint32_t sx = width / out_w;
    const uint32_t sy = height / out_h;
    const uint32_t samples = sx * sy;
    const uint32_t band_h = height >= 16u ? 16u : height;
    const size_t band_src_bytes = sl_gx_texture_size((sl_gx_texture_format)format, width, band_h);
    const size_t band_rgba_bytes = (size_t)width * band_h * 4u;
    const size_t out_bytes = (size_t)out_w * out_h * 2u;
    if (band_src_bytes == 0 || out_bytes == 0)
        return 0;
    uint16_t* out16 = (uint16_t*)malloc(out_bytes);
    if (out16 == NULL)
        return 0;
    uint8_t* band_rgba = (uint8_t*)malloc(band_rgba_bytes);
    if (band_rgba == NULL) {
        free(out16);
        return 0;
    }
    int ok = 1;
    for (uint32_t y = 0; y < height; y += band_h) {
        const uint32_t rows = (y + band_h <= height) ? band_h : (height - y);
        const size_t cur_src = sl_gx_texture_size((sl_gx_texture_format)format, width, rows);
        const size_t cur_dst = (size_t)width * rows * 4u;
        const sl_gx_texture band = {.format = (sl_gx_texture_format)format,
                                    .width = width,
                                    .height = rows,
                                    .data = ptr + (size_t)(y / band_h) * band_src_bytes,
                                    .size = cur_src,
                                    .tlut = pal->entries,
                                    .tlut_format = (sl_gx_tlut_format)pal->format,
                                    .tlut_count = pal->count};
        if (sl_gx_texture_decode(&band, SL_GX_TARGET_RGBA8, band_rgba, cur_dst) != cur_dst) {
            ok = 0;
            break;
        }
        for (uint32_t by = 0; by < rows; by += sy) {
            uint16_t* dst_row = out16 + (size_t)((y + by) / sy) * out_w;
            for (uint32_t ox = 0; ox < out_w; ++ox) {
                uint32_t r = 0, g = 0, b = 0, a = 0;
                for (uint32_t dy = 0; dy < sy; ++dy) {
                    const uint8_t* rowp = band_rgba + (size_t)(by + dy) * width * 4u + (size_t)ox * sx * 4u;
                    for (uint32_t dx = 0; dx < sx; ++dx) {
                        r += rowp[dx * 4u];
                        g += rowp[dx * 4u + 1u];
                        b += rowp[dx * 4u + 2u];
                        a += rowp[dx * 4u + 3u];
                    }
                }
                r = (r / samples) >> 4;
                g = (g / samples) >> 4;
                b = (b / samples) >> 4;
                a = (a / samples) >> 4;
                dst_row[ox] = (uint16_t)((r << 12) | (g << 8) | (b << 4) | a);
            }
        }
    }
    free(band_rgba);
    int32_t stored = 0;
    if (ok) {
        sl_texture_desc desc = {SL_SIZE(sl_texture_desc)};
        desc.width = out_w;
        desc.height = out_h;
        desc.format = SL_TEXTURE_RGBA4444;
        desc.mip_count = 1;
        desc.data = out16;
        desc.debug_name = "preburst ci";
        const sl_texture tex = sl_texture_create(&desc);
        if (tex.id != 0) {
            resident_store(token, tex);
            stored = 1;
        }
    }
    free(out16);
    return stored;
}
#endif

static sl_texture dynamic_bind(dynamic_target* d, uint32_t width, uint32_t height, uint32_t format, int32_t tlut) {
    const int ci = is_ci(format);
    if (ci) {
        if (tlut < 0 || tlut >= PREBURST_TLUT_NAMES || palettes[tlut].count == 0)
            return (sl_texture){0};
    } else {
        tlut = -1;
    }
    sl_gx_target target = sl_gx_native_target((sl_gx_texture_format)format);
    if (target > SL_GX_TARGET_RGB565)
        target = SL_GX_TARGET_RGBA8;
    if (d->texture.id != 0 && ci && d->tlut != tlut && d->drawn)
        return (sl_texture){0}; // distinct palettes in one frame fall back to the static cache
    if (d->texture.id == 0 || d->width != width || d->height != height || d->format != (uint8_t)format ||
        d->target != (uint8_t)target) {
        if (d->texture.id != 0)
            sl_texture_release(d->texture);
        sl_texture_desc desc = {SL_SIZE(sl_texture_desc)};
#if defined(__DREAMCAST__)
        uint32_t out_w = width;
        uint32_t out_h = height;
        if (target == SL_GX_TARGET_RGBA8 && (uint64_t)out_w * out_h > 16384u && out_w >= 16u && out_h >= 16u &&
            (out_w & 15u) == 0 && (out_h & 15u) == 0) {
            while ((uint64_t)out_w * out_h > 16384u && (out_w > 16u || out_h > 16u)) {
                if (out_w >= out_h && out_w > 16u)
                    out_w >>= 1;
                else if (out_h > 16u)
                    out_h >>= 1;
                else
                    break;
            }
        }
        desc.width = out_w;
        desc.height = out_h;
        desc.format = (target == SL_GX_TARGET_RGBA8) ? SL_TEXTURE_RGBA4444 : (sl_texture_format)target;
#else
        desc.width = width;
        desc.height = height;
        desc.format = (sl_texture_format)target;
#endif
        desc.mip_count = 1;
        desc.flags = SL_TEXTURE_DYNAMIC;
        desc.debug_name = "preburst dynamic";
        d->texture = sl_texture_create(&desc);
        if (d->texture.id == 0)
            return (sl_texture){0};
        d->width = width;
        d->height = height;
        d->format = (uint8_t)format;
        d->target = (uint8_t)target;
        d->tlut = tlut;
        d->dirty = 1;
    } else if (ci && (d->tlut != tlut || d->generation != palette_generation)) {
        d->tlut = tlut;
        d->dirty = 1;
    }
    d->drawn = 1;
    return d->texture;
}

static void flush_dynamics(void) {
    for (uint32_t i = 0; i < dynamic_slots; i++) {
        dynamic_target* d = &dynamics[i];
        d->drawn = 0;
        if (d->texels == NULL || d->texture.id == 0 || !d->dirty)
            continue;
        const palette* p = NULL;
        if (is_ci(d->format)) {
            if (d->tlut < 0 || d->tlut >= PREBURST_TLUT_NAMES || palettes[d->tlut].count == 0)
                continue;
            p = &palettes[d->tlut];
        }
        const size_t src_size = sl_gx_texture_size((sl_gx_texture_format)d->format, d->width, d->height);
        if (src_size == 0)
            continue;
        sl_gx_texture level = {.format = (sl_gx_texture_format)d->format,
                               .width = d->width,
                               .height = d->height,
                               .data = d->texels,
                               .size = src_size};
        if (p != NULL) {
            level.tlut = p->entries;
            level.tlut_format = (sl_gx_tlut_format)p->format;
            level.tlut_count = p->count;
        }
        const size_t bytes = sl_gx_texture_decoded_size(&level, (sl_gx_target)d->target);
        if (bytes == 0)
            continue;
#if defined(__DREAMCAST__)
        // On Dreamcast, decode large RGBA8 dynamic textures (e.g. 256x256 menu fonts, 256x128 banners) in 16-row GX
        // tile bands (<= 16 KiB scratch) straight into 16-bit RGBA4444 (<= 32 KiB) so we never spike C-heap with
        // 64-262 KiB per-frame allocations.
        if (d->target == SL_GX_TARGET_RGBA8 && bytes > 32768u && d->width >= 16u && d->height >= 16u &&
            (d->width & 15u) == 0 && (d->height & 15u) == 0) {
            uint32_t out_w = d->width;
            uint32_t out_h = d->height;
            while ((uint64_t)out_w * out_h > 16384u && (out_w > 16u || out_h > 16u)) {
                if (out_w >= out_h && out_w > 16u)
                    out_w >>= 1;
                else if (out_h > 16u)
                    out_h >>= 1;
                else
                    break;
            }
            const uint32_t sx = d->width / out_w;
            const uint32_t sy = d->height / out_h;
            const uint32_t samples = sx * sy;
            const uint32_t band_h = 16u;
            const size_t band_src_bytes = sl_gx_texture_size((sl_gx_texture_format)d->format, d->width, band_h);
            const size_t band_rgba_bytes = (size_t)d->width * band_h * 4u;
            const size_t out_bytes = (size_t)out_w * out_h * 2u;
            uint16_t* out16 = (uint16_t*)malloc(out_bytes);
            if (out16 != NULL && band_src_bytes > 0) {
                if (band_rgba_bytes > dynamic_decoded_cap) {
                    uint8_t* grown = realloc(dynamic_decoded, band_rgba_bytes);
                    if (grown != NULL) {
                        dynamic_decoded = grown;
                        dynamic_decoded_cap = band_rgba_bytes;
                    }
                }
                if (dynamic_decoded != NULL && dynamic_decoded_cap >= band_rgba_bytes) {
                    int ok = 1;
                    for (uint32_t y = 0; y < d->height; y += band_h) {
                        const uint32_t rows = (y + band_h <= d->height) ? band_h : (d->height - y);
                        const size_t cur_src = sl_gx_texture_size((sl_gx_texture_format)d->format, d->width, rows);
                        const size_t cur_dst = (size_t)d->width * rows * 4u;
                        sl_gx_texture band = {.format = (sl_gx_texture_format)d->format,
                                              .width = d->width,
                                              .height = rows,
                                              .data = (const uint8_t*)d->texels + (size_t)(y / band_h) * band_src_bytes,
                                              .size = cur_src};
                        if (p != NULL) {
                            band.tlut = p->entries;
                            band.tlut_format = (sl_gx_tlut_format)p->format;
                            band.tlut_count = p->count;
                        }
                        if (sl_gx_texture_decode(&band, SL_GX_TARGET_RGBA8, dynamic_decoded, cur_dst) != cur_dst) {
                            ok = 0;
                            break;
                        }
                        for (uint32_t by = 0; by < rows; by += sy) {
                            uint16_t* dst_row = out16 + (size_t)((y + by) / sy) * out_w;
                            for (uint32_t ox = 0; ox < out_w; ++ox) {
                                uint32_t r = 0, g = 0, b = 0, a = 0;
                                for (uint32_t dy = 0; dy < sy; ++dy) {
                                    const uint8_t* rowp =
                                        dynamic_decoded + (size_t)(by + dy) * d->width * 4u + (size_t)ox * sx * 4u;
                                    for (uint32_t dx = 0; dx < sx; ++dx) {
                                        r += rowp[dx * 4u];
                                        g += rowp[dx * 4u + 1u];
                                        b += rowp[dx * 4u + 2u];
                                        a += rowp[dx * 4u + 3u];
                                    }
                                }
                                r = (r / samples) >> 4;
                                g = (g / samples) >> 4;
                                b = (b / samples) >> 4;
                                a = (a / samples) >> 4;
                                dst_row[ox] = (uint16_t)((r << 12) | (g << 8) | (b << 4) | a);
                            }
                        }
                    }
                    if (ok) {
                        (void)sl_texture_update(d->texture, out16);
                        d->generation = palette_generation;
                    }
                }
            }
            free(out16);
            d->dirty = 0;
            if (dynamic_decoded_cap > 32768u) {
                free(dynamic_decoded);
                dynamic_decoded = NULL;
                dynamic_decoded_cap = 0;
            }
            continue;
        }
#endif
        if (bytes > dynamic_decoded_cap) {
            uint8_t* grown = realloc(dynamic_decoded, bytes);
            if (grown == NULL) {
#if defined(__DREAMCAST__)
                d->dirty = 0;
#endif
                continue;
            }
            dynamic_decoded = grown;
            dynamic_decoded_cap = bytes;
        }
        if (sl_gx_texture_decode(&level, (sl_gx_target)d->target, dynamic_decoded, bytes) == bytes) {
#if defined(__DREAMCAST__)
            if (d->target == SL_GX_TARGET_RGBA8) {
                // Pack dynamic RGBA8 textures in-place to 16-bit RGBA4444 so sl_texture_update halves its C-heap copy
                // and matches PowerVR2's native 16-bit format directly.
                uint16_t* dst16 = (uint16_t*)dynamic_decoded;
                const size_t px_count = (size_t)d->width * d->height;
                for (size_t pi = 0; pi < px_count; ++pi) {
                    const uint8_t* p = dynamic_decoded + pi * 4u;
                    dst16[pi] =
                        (uint16_t)(((p[0] & 0xF0u) << 8) | ((p[1] & 0xF0u) << 4) | (p[2] & 0xF0u) | (p[3] >> 4));
                }
            }
#endif
            (void)sl_texture_update(d->texture, dynamic_decoded);
            d->dirty = 0;
            d->generation = palette_generation;
        }
#if defined(__DREAMCAST__)
        if (dynamic_decoded_cap > 32768u) {
            free(dynamic_decoded);
            dynamic_decoded = NULL;
            dynamic_decoded_cap = 0;
        }
#endif
    }
}

sl_texture preburst_texture_copy_target(const void* texels, uint32_t width, uint32_t height, uint32_t format) {
    if (texels == NULL || width == 0 || height == 0)
        return (sl_texture){0};
    const size_t size = sl_gx_texture_size((sl_gx_texture_format)format, width, height);
    copy_target* free_slot = NULL;
    for (uint32_t i = 0; i < copy_slots; i++) {
        copy_target* t = &targets[i];
        if (t->texels == texels) {
            if (t->width == width && t->height == height) {
                t->size = size;
                return t->texture;
            }
            sl_texture_release(t->texture); // copied at another size: made again
            *t = (copy_target){0};
        }
        if (t->texels == NULL && free_slot == NULL)
            free_slot = t;
    }
    if (free_slot == NULL) {
        SL_WARN("preburst.texture", "more than %d copy targets: the copy to %p is not drawn", copy_slots, texels);
        return (sl_texture){0};
    }
    sl_texture_desc d = {SL_SIZE(sl_texture_desc)};
    d.width = width;
    d.height = height;
    d.format = SL_TEXTURE_RGBA8;
    d.flags = SL_TEXTURE_COPY_TARGET;
    d.debug_name = "preburst copy target";
    const sl_texture texture = sl_texture_create(&d);
    if (texture.id == 0)
        return texture;
    *free_slot = (copy_target){.texels = texels, .size = size, .width = width, .height = height, .texture = texture};
    // A map bound to the texels samples the copy from now on.
    for (uint32_t i = 0; i < PREBURST_TEXTURE_MAPS; i++)
        if (maps[i].bind.texels == texels)
            maps[i].stale = 1;
    return texture;
}

// --- The maps -----------------------------------------------------------------------------------------------------

// The levels of a texture bound with GXInitTexObj's mipmap: every level down to 1 x 1, at most SL_GX_MAX_LEVELS;
// without it, 1.
static uint8_t levels_of(uint32_t width, uint32_t height, int mipmap) {
    uint32_t side = width > height ? width : height, levels = 1;
    while (mipmap && side > 1 && levels < SL_GX_MAX_LEVELS) {
        side /= 2;
        levels++;
    }
    return (uint8_t)levels;
}

// A level chain's levels, each half the last down to 1 x 1, as GX lays them out one after the other; how many there
// are, at most SL_GX_MAX_LEVELS, or 0 for a format or size GX has not.
static uint32_t chain(const bind* b, const palette* p, sl_gx_texture* levels, uint32_t count) {
    const uint8_t* texels = b->texels;
    uint32_t width = b->width, height = b->height, made = 0;
    for (; made < count; made++) {
        const size_t size = sl_gx_texture_size((sl_gx_texture_format)b->format, width, height);
        if (size == 0)
            return 0;
        levels[made] = (sl_gx_texture){
            .format = (sl_gx_texture_format)b->format, .width = width, .height = height, .data = texels, .size = size};
        if (p != NULL) {
            levels[made].tlut = p->entries;
            levels[made].tlut_format = (sl_gx_tlut_format)p->format;
            levels[made].tlut_count = p->count;
        }
        if (width == 1 && height == 1)
            return made + 1;
        texels += size;
        width = width > 1 ? width / 2 : 1;
        height = height > 1 ? height / 2 : 1;
    }
    return made;
}

static int same_bind(const bind* a, const bind* b) {
    return a->texels == b->texels && a->size == b->size && a->width == b->width && a->height == b->height &&
           a->tlut == b->tlut && a->min_lod == b->min_lod && a->max_lod == b->max_lod && a->lod_bias == b->lod_bias &&
           a->format == b->format && a->wrap_s == b->wrap_s && a->wrap_t == b->wrap_t && a->levels == b->levels &&
           a->min_filter == b->min_filter && a->mag_filter == b->mag_filter;
}

// Makes the map's texture from its bind.
static void make(map* m) {
    m->stale = 0;
    m->texture = (sl_texture){0};
    memset(&m->sampler, 0, sizeof m->sampler);
    const bind* b = &m->bind;
    if (b->texels == NULL)
        return;
    uint32_t count = 1;
    const copy_target* target = target_at(b->texels);
#if defined(__DREAMCAST__)
    const resident_target* res = target == NULL ? resident_find(b->texels) : NULL;
#endif
    dynamic_target* dyn = target == NULL && b->levels == 1 ? dynamic_at(b->texels) : NULL;
    if (target != NULL) { // what core's copy wrote, one level
        m->texture = target->texture;
#if defined(__DREAMCAST__)
    } else if (res != NULL) {
        m->texture = res->texture;
        count = 1;
#endif
    } else if (dyn != NULL && (m->texture = dynamic_bind(dyn, b->width, b->height, b->format, b->tlut)).id != 0) {
        count = 1;
    } else {
        if (cache == NULL && (cache = sl_gx_texture_cache_create()) == NULL)
            return;
        const palette* p = NULL;
        if (is_ci(b->format)) {
            if (b->tlut < 0 || b->tlut >= PREBURST_TLUT_NAMES || palettes[b->tlut].count == 0)
                return; // a CI texture without its palette decodes to nothing
            p = &palettes[b->tlut];
        }
        sl_gx_texture levels[SL_GX_MAX_LEVELS];
        count = chain(b, p, levels, b->levels);
        if (count == 0)
            return;
        if (count == 1)
            m->texture = sl_gx_texture_cache_get_hashed(cache, &levels[0], kept_hash(levels[0].data, levels[0].size));
        else
            m->texture = sl_gx_texture_cache_get(cache, levels, count);
    }
    if (m->texture.id == 0)
        return;
    const sl_gx_texmap texmap = {.width = b->width,
                                 .height = b->height,
                                 .lod_bias = b->lod_bias,
                                 .min_lod = b->min_lod,
                                 .max_lod = b->max_lod,
                                 .format = b->format,
                                 .levels = (uint8_t)count,
                                 .wrap_s = b->wrap_s,
                                 .wrap_t = b->wrap_t,
                                 .min_filter = b->min_filter,
                                 .mag_filter = b->mag_filter};
    sl_gx_sampler(&texmap, &m->sampler);
}

void preburst_draw_texture(int32_t index, const void* texels, uint32_t width, uint32_t height, int32_t format,
                           int32_t wrap_s, int32_t wrap_t, int32_t mipmap, int32_t tlut) {
    if (index < 0 || index >= PREBURST_TEXTURE_MAPS)
        return;
    bind b = {.texels = texels,
              .width = width,
              .height = height,
              .tlut = is_ci((uint32_t)format) ? tlut : -1,
              .format = (uint8_t)format,
              .wrap_s = (uint8_t)wrap_s,
              .wrap_t = (uint8_t)wrap_t,
              .levels = 1,
              .min_filter = SL_GX_LINEAR,
              .mag_filter = SL_GX_LINEAR};
    if (mipmap) { // GXInitTexObj's: every level down to 1 x 1, sampled between levels
        b.levels = levels_of(width, height, 1);
        b.max_lod = (float)(b.levels - 1);
        b.min_filter = SL_GX_LIN_MIP_LIN;
    }
    sl_gx_texture levels[SL_GX_MAX_LEVELS];
    const uint32_t count = texels != NULL ? chain(&b, NULL, levels, b.levels) : 0;
    for (uint32_t i = 0; i < count; i++)
        b.size += levels[i].size;
    map* m = &maps[index];
    if (!same_bind(&m->bind, &b)) {
        m->bind = b;
        m->stale = 1;
    }
}

void preburst_draw_texture_lod(int32_t index, int32_t min_filter, int32_t mag_filter, float min_lod, float max_lod,
                               float lod_bias) {
    if (index < 0 || index >= PREBURST_TEXTURE_MAPS)
        return;
    bind* b = &maps[index].bind;
    if (b->min_filter == (uint8_t)min_filter && b->mag_filter == (uint8_t)mag_filter && b->min_lod == min_lod &&
        b->max_lod == max_lod && b->lod_bias == lod_bias)
        return;
    b->min_filter = (uint8_t)min_filter;
    b->mag_filter = (uint8_t)mag_filter;
    b->min_lod = min_lod;
    b->max_lod = max_lod;
    b->lod_bias = lod_bias;
    maps[index].stale = 1;
}

void preburst_draw_tlut(uint32_t name, int32_t format, uint32_t count, const void* entries) {
    if (name >= PREBURST_TLUT_NAMES)
        return;
    palette* p = &palettes[name];
    if (count > SL_GX_TLUT_MAX_ENTRIES)
        count = SL_GX_TLUT_MAX_ENTRIES;
    if (count > p->capacity) {
        uint16_t* grown = realloc(p->entries, count * sizeof *grown);
        if (grown == NULL) {
            SL_ERROR("preburst.texture", "out of memory for palette %u's %u entries", name, count);
            return;
        }
        p->entries = grown;
        p->capacity = count;
    }
    if (count != 0 && entries != NULL)
        memcpy(p->entries, entries, count * sizeof *p->entries);
    p->count = entries != NULL ? count : 0;
    p->format = (uint8_t)format;
    for (uint32_t i = 0; i < PREBURST_TEXTURE_MAPS; i++)
        if (maps[i].bind.tlut == (int32_t)name)
            maps[i].stale = 1;
    palette_generation++;
}

void preburst_texture_loaded(const void* texels, uint32_t width, uint32_t height, int32_t format, int32_t mipmap) {
    if (texels == NULL || format < 0 || format > 0xFF || is_ci((uint32_t)format))
        return; // a CI texture reads the palette bound at its draw, so it is made then
    if (cache == NULL && (cache = sl_gx_texture_cache_create()) == NULL)
        return;
    const bind b = {.texels = texels,
                    .width = width,
                    .height = height,
                    .tlut = -1,
                    .format = (uint8_t)format,
                    .levels = levels_of(width, height, mipmap)};
    sl_gx_texture levels[SL_GX_MAX_LEVELS];
    const uint32_t count = chain(&b, NULL, levels, b.levels);
    if (count == 1)
        (void)sl_gx_texture_cache_prepare_hashed(cache, &levels[0], kept_hash(levels[0].data, levels[0].size));
    else if (count > 1)
        (void)sl_gx_texture_cache_prepare(cache, levels, count);
}

void preburst_draw_texels_changed(const void* texels, uint32_t size) {
    const uintptr_t begin = (uintptr_t)texels, end = begin + size;
#if defined(__DREAMCAST__)
    resident_release(texels);
#endif
    sl_gx_texture_cache_texels_changed(cache, texels, size);
    for (uint32_t i = 0; i < kept_slots; i++)
        if (kept_table[i].texels != 0 && kept_table[i].texels < end &&
            kept_table[i].texels + kept_table[i].size > begin)
            kept_table[i].valid = 0;
    for (uint32_t i = 0; i < PREBURST_TEXTURE_MAPS; i++) {
        const uintptr_t at = (uintptr_t)maps[i].bind.texels;
        if (at != 0 && at < end && at + maps[i].bind.size > begin)
            maps[i].stale = 1;
    }
    for (uint32_t i = 0; i < made_slots; i++) {
        const uintptr_t at = (uintptr_t)made[i].texels;
        if (at != 0 && at < end && at + made[i].size > begin)
            made[i].texels = NULL;
    }
    // Texels the game writes or frees are its own again, until it next copies to them.
    for (uint32_t i = 0; i < copy_slots; i++) {
        const uintptr_t at = (uintptr_t)targets[i].texels;
        if (at != 0 && at < end && at + targets[i].size > begin) {
            if (watched == targets[i].texels)
                watched = NULL; // its copy is the game's texels' no more
            sl_texture_release(targets[i].texture);
            targets[i] = (copy_target){0};
        }
    }
    for (uint32_t i = 0; i < dynamic_slots; i++) {
        const uintptr_t at = (uintptr_t)dynamics[i].texels;
        if (at != 0 && at < end && at + dynamics[i].size > begin) {
            if (dynamics[i].texture.id != 0)
                sl_texture_release(dynamics[i].texture);
            dynamics[i] = (dynamic_target){0};
        }
    }
}

void preburst_draw_texels_dynamic(const void* texels, uint32_t size) {
    if (texels == NULL || size == 0)
        return;
    dynamic_target* slot = NULL;
    dynamic_target* free_slot = NULL;
    for (uint32_t i = 0; i < dynamic_slots; i++) {
        if (dynamics[i].texels == texels) {
            slot = &dynamics[i];
            break;
        }
        if (dynamics[i].texels == NULL && free_slot == NULL)
            free_slot = &dynamics[i];
    }
    if (slot == NULL) {
        if (free_slot == NULL) {
            preburst_draw_texels_changed(texels, size);
            return;
        }
        // First dynamic mark for this address: drop any older static cache bindings so the next draw takes the
        // persistent dynamic handle.
        preburst_draw_texels_changed(texels, size);
        *free_slot = (dynamic_target){.texels = texels, .size = size, .tlut = -1, .dirty = 1};
        return;
    }
    slot->size = size;
    slot->dirty = 1;
    if (slot->texture.id == 0) {
        const uintptr_t begin = (uintptr_t)texels, end = begin + size;
        for (uint32_t i = 0; i < PREBURST_TEXTURE_MAPS; i++) {
            const uintptr_t at = (uintptr_t)maps[i].bind.texels;
            if (at != 0 && at < end && at + maps[i].bind.size > begin)
                maps[i].stale = 1;
        }
        for (uint32_t i = 0; i < made_slots; i++) {
            const uintptr_t at = (uintptr_t)made[i].texels;
            if (at != 0 && at < end && at + made[i].size > begin)
                made[i].texels = NULL;
        }
    }
}

sl_texture preburst_texture_of(const void* texels, uint32_t width, uint32_t height, uint32_t format, int mipmap,
                               int32_t tlut) {
    if (texels == NULL || format > 0xFF)
        return (sl_texture){0};
    const copy_target* target = target_at(texels);
    if (target != NULL) {
        if (watched != NULL && target->texels == watched)
            (void)preburst_view_capture_read();
        return target->texture;
    }
#if defined(__DREAMCAST__)
    {
        const resident_target* res = resident_find(texels);
        if (res != NULL)
            return res->texture;
    }
#endif
    if (!mipmap) {
        dynamic_target* dyn = dynamic_at(texels);
        if (dyn != NULL) {
            const sl_texture tex = dynamic_bind(dyn, width, height, format, tlut);
            if (tex.id != 0)
                return tex;
        }
    }
    tlut = is_ci(format) ? tlut : -1;
    made_texture* slot = &made[((uint64_t)(uintptr_t)texels * 0x9E3779B97F4A7C15ull >> 40) & (made_slots - 1)];
    if (slot->texels == texels && slot->frame == frame_stamp && slot->generation == palette_generation &&
        slot->width == width && slot->height == height && slot->format == (uint8_t)format &&
        slot->mipmap == (mipmap != 0) && slot->tlut == tlut && !(checking && !mipmap))
        return slot->texture;
    if (cache == NULL && (cache = sl_gx_texture_cache_create()) == NULL)
        return (sl_texture){0};
    const palette* p = NULL;
    if (tlut >= 0) {
        if (tlut >= PREBURST_TLUT_NAMES || palettes[tlut].count == 0)
            return (sl_texture){0}; // a CI texture without its palette decodes to nothing
        p = &palettes[tlut];
    }
    bind b = {.texels = texels,
              .width = width,
              .height = height,
              .tlut = tlut,
              .format = (uint8_t)format,
              .levels = levels_of(width, height, mipmap)};
    sl_gx_texture levels[SL_GX_MAX_LEVELS];
    const uint32_t count = chain(&b, p, levels, b.levels);
    if (count == 0)
        return (sl_texture){0};
    size_t size = 0;
    for (uint32_t i = 0; i < count; i++)
        size += levels[i].size;
    const sl_texture texture =
        count == 1 ? sl_gx_texture_cache_get_hashed(cache, &levels[0], kept_hash(levels[0].data, levels[0].size))
                   : sl_gx_texture_cache_get(cache, levels, count);
    *slot = (made_texture){.texels = texture.id != 0 ? texels : NULL,
                           .size = size,
                           .width = width,
                           .height = height,
                           .frame = frame_stamp,
                           .generation = palette_generation,
                           .tlut = tlut,
                           .format = (uint8_t)format,
                           .mipmap = (uint8_t)(mipmap != 0),
                           .texture = texture};
    return texture;
}

sl_texture preburst_texture_bound(uint32_t index, sl_sampler_desc* sampler) {
    if (index >= PREBURST_TEXTURE_MAPS) {
        memset(sampler, 0, sizeof *sampler);
        return (sl_texture){0};
    }
    map* m = &maps[index];
    if (m->stale || (checking && m->bind.levels == 1))
        make(m);
    if (watched != NULL && m->bind.texels == watched)
        (void)preburst_view_capture_read();
    *sampler = m->sampler;
    return m->texture;
}

int preburst_texture_held(uint32_t index) {
    return index >= PREBURST_TEXTURE_MAPS || watched == NULL || maps[index].bind.texels != watched ||
           preburst_view_capture_read();
}

void preburst_texture_bound_size(uint32_t index, uint16_t size[2]) {
    const bind* b = index < PREBURST_TEXTURE_MAPS ? &maps[index].bind : NULL;
    const int given = b != NULL && b->texels != NULL && b->width <= 0xFFFF && b->height <= 0xFFFF;
    size[0] = given ? (uint16_t)b->width : 0;
    size[1] = given ? (uint16_t)b->height : 0;
}

void preburst_texture_watch(const void* texels) { watched = texels; }

void preburst_texture_frame_end(void) {
    flush_dynamics();
    sl_gx_texture_cache_frame(cache);
    frame_stamp++;
    for (uint32_t i = 0; i < PREBURST_TEXTURE_MAPS; i++)
        maps[i].stale = 1;
}

uint64_t preburst_texture_stale(void) { return stale_binds; }

void preburst_texture_check(int32_t on) { checking = on != 0; }
