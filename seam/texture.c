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
    uint32_t count, capacity, generation;
    uint64_t hash;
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
// and decoded/uploaded at most once per frame before submit. CI font pages snapshot their bound palette per distinct
// palette hash so mid-frame TLUT reloads (e.g. colored conversation and Rico message text on TLUT 75/76) neither
// clobber earlier colors in the same frame nor spill typewriter glyph writes into the static texture cache.
typedef struct dynamic_target {
    const void* texels;
    size_t size;
    uint16_t* tlut_entries;
    uint32_t tlut_count, tlut_capacity;
    uint64_t palette_hash;
    uint32_t width, height;
    int32_t tlut;
    uint8_t format, target, tlut_format, dirty, drawn, has_palette;
    sl_texture texture;
} dynamic_target;

#if defined(__DREAMCAST__)
enum { made_slots = 256, copy_slots = 4, dynamic_slots = 16, resident_slots = 1024 };
typedef struct resident_target {
    const void* token;
    uint32_t size;
    sl_texture texture;
    uint8_t state; // 0: empty, 1: live, 2: tombstone
} resident_target;
static resident_target residents[resident_slots];
static uint32_t resident_live;
static uint32_t resident_tombstones;
static int32_t direct_upload_depth;
#else
enum { made_slots = 1024, copy_slots = 8, dynamic_slots = 32 };
#endif

static map maps[PREBURST_TEXTURE_MAPS];
static made_texture made[made_slots];
static uint32_t frame_stamp = 1;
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

static void dynamic_reset(dynamic_target* d) {
    if (d->texture.id != 0)
        sl_texture_release(d->texture);
    free(d->tlut_entries);
    *d = (dynamic_target){0};
}

static int dynamic_snapshot_palette(dynamic_target* d, int32_t tlut, const palette* p) {
    if (p->count > d->tlut_capacity) {
        uint16_t* grown = realloc(d->tlut_entries, p->count * sizeof *grown);
        if (grown == NULL)
            return 0;
        d->tlut_entries = grown;
        d->tlut_capacity = p->count;
    }
    if (p->count != 0 && p->entries != NULL)
        memcpy(d->tlut_entries, p->entries, p->count * sizeof *d->tlut_entries);
    d->tlut = tlut;
    d->tlut_count = p->count;
    d->tlut_format = p->format;
    d->palette_hash = p->hash;
    d->has_palette = 1;
    return 1;
}

static dynamic_target* dynamic_at_for_bind(const void* texels, uint32_t format, int32_t tlut) {
    if (texels == NULL)
        return NULL;
    const int ci = is_ci(format);
    const int valid_pal = ci && tlut >= 0 && tlut < PREBURST_TLUT_NAMES && palettes[tlut].count != 0;
    const uint64_t want_hash = valid_pal ? palettes[tlut].hash : 0;
    dynamic_target* first_match = NULL;
    dynamic_target* seed_slot = NULL;
    dynamic_target* reusable = NULL;
    dynamic_target* free_slot = NULL;
    for (uint32_t i = 0; i < dynamic_slots; i++) {
        dynamic_target* d = &dynamics[i];
        if (d->texels == texels) {
            if (!ci)
                return d;
            if (valid_pal && d->has_palette && d->palette_hash == want_hash)
                return d;
            if (first_match == NULL)
                first_match = d;
            if (seed_slot == NULL && !d->has_palette && !d->drawn)
                seed_slot = d;
            if (reusable == NULL && !d->drawn)
                reusable = d;
        } else if (d->texels == NULL && free_slot == NULL) {
            free_slot = d;
        }
    }
    if (first_match == NULL)
        return NULL;
    if (!valid_pal)
        return first_match;
    if (seed_slot != NULL)
        return seed_slot;
    // Same dynamic CI4/CI8 font page drawn with another palette (e.g. white HUD text, black speech-bubble text,
    // colored Rico/quest text): give each active palette hash its own persistent SL_TEXTURE_DYNAMIC slot so unchanged
    // font pages stay clean across frames and never spill typewriter glyph writes into the static texture cache.
    if (free_slot != NULL) {
        *free_slot = (dynamic_target){.texels = texels, .size = first_match->size, .tlut = -1, .dirty = 1};
        return free_slot;
    }
    if (reusable != NULL)
        return reusable;
    return first_match;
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

static void resident_compact(void) {
    if (resident_tombstones == 0)
        return;
    resident_target* kept_entries = (resident_target*)malloc(sizeof(residents));
    if (kept_entries == NULL)
        return;
    uint32_t n = 0;
    for (uint32_t i = 0; i < resident_slots; i++) {
        if (residents[i].state == 1)
            kept_entries[n++] = residents[i];
    }
    memset(residents, 0, sizeof residents);
    resident_live = n;
    resident_tombstones = 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t start = slot_of((uintptr_t)kept_entries[i].token, resident_slots);
        for (uint32_t step = 0; step < resident_slots; step++) {
            resident_target* dst = &residents[(start + step) & (resident_slots - 1)];
            if (dst->state == 0) {
                *dst = kept_entries[i];
                break;
            }
        }
    }
    free(kept_entries);
}

static void resident_release_range(uintptr_t begin, uintptr_t end) {
    if (resident_live == 0)
        return;
    if (end <= begin) {
        resident_target* r = resident_find((const void*)begin);
        if (r != NULL) {
            if (r->texture.id != 0)
                sl_texture_release(r->texture);
            r->token = NULL;
            r->size = 0;
            r->texture = (sl_texture){0};
            r->state = 2;
            resident_live--;
            resident_tombstones++;
        }
    } else {
        for (uint32_t i = 0; i < resident_slots; i++) {
            resident_target* r = &residents[i];
            if (r->state != 1)
                continue;
            const uintptr_t at = (uintptr_t)r->token;
            const uintptr_t r_end = at + (r->size != 0 ? (uintptr_t)r->size : 1u);
            if (at < end && r_end > begin) {
                if (r->texture.id != 0)
                    sl_texture_release(r->texture);
                r->token = NULL;
                r->size = 0;
                r->texture = (sl_texture){0};
                r->state = 2;
                resident_live--;
                resident_tombstones++;
            }
        }
    }
    if (resident_tombstones >= 128u || resident_live + resident_tombstones >= (resident_slots * 3u) / 4u)
        resident_compact();
}

static void resident_store(const void* token, sl_texture texture, uint32_t size) {
    if (token == NULL)
        return;
    if (resident_tombstones >= 128u || resident_live + resident_tombstones >= (resident_slots * 3u) / 4u)
        resident_compact();
    const uint32_t span = size != 0 ? size : 1u;
    const uint32_t start = slot_of((uintptr_t)token, resident_slots);
    resident_target* first_free = NULL;
    for (uint32_t step = 0; step < resident_slots; step++) {
        resident_target* r = &residents[(start + step) & (resident_slots - 1)];
        if (r->state == 1 && r->token == token) {
            if (r->texture.id != 0)
                sl_texture_release(r->texture);
            r->texture = texture;
            r->size = span;
            return;
        }
        if (r->state != 1 && first_free == NULL)
            first_free = r;
        if (r->state == 0)
            break;
    }
    if (first_free != NULL) {
        if (first_free->state == 2 && resident_tombstones > 0)
            resident_tombstones--;
        first_free->token = token;
        first_free->size = span;
        first_free->texture = texture;
        first_free->state = 1;
        resident_live++;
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
    // Match PvrDriver's 65,536-texel cap (256x256): step down mipmapped textures larger than 65,536 texels
    // (e.g. 512x256 -> 256x128, 512x512 -> 256x256) before decoding so we never waste RAM/CPU on oversized levels.
    const uint8_t* ptr = (const uint8_t*)src_texels;
    while (mipmap && width > 8 && height > 8 && (uint64_t)width * height > 65536u) {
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
    const uint32_t token_span =
        (token == src_texels) ? (uint32_t)((size_t)(ptr - (const uint8_t*)src_texels) + src_size) : 1u;
    sl_gx_target target = sl_gx_native_target((sl_gx_texture_format)format);
    if (target > SL_GX_TARGET_RGB565)
        target = SL_GX_TARGET_RGBA8;
    const sl_gx_texture level = {
        .format = (sl_gx_texture_format)format, .width = width, .height = height, .data = ptr, .size = src_size};
    const size_t bytes = sl_gx_texture_decoded_size(&level, target);
    if (bytes == 0)
        return;
    if (target == SL_GX_TARGET_RGBA8 && (uint64_t)width * height > 16384u && (width & 7u) == 0 && (height & 7u) == 0) {
        const uint32_t band_h = 8u;
        const size_t band_src = sl_gx_texture_size((sl_gx_texture_format)format, width, band_h);
        const size_t band_rgba = (size_t)width * band_h * 4u;
        const size_t out16_bytes = (size_t)width * height * 2u;
        uint8_t* band_buf = band_src > 0 ? (uint8_t*)malloc(band_rgba) : NULL;
        if (band_buf != NULL) {
            if (out16_bytes > dynamic_decoded_cap) {
                uint8_t* grown = realloc(dynamic_decoded, out16_bytes);
                if (grown != NULL) {
                    dynamic_decoded = grown;
                    dynamic_decoded_cap = out16_bytes;
                }
            }
            if (dynamic_decoded != NULL && dynamic_decoded_cap >= out16_bytes) {
                int ok = 1;
                const int pack_rgb5a1 = (format == SL_GX_TF_CMPR);
                uint16_t* dst16 = (uint16_t*)dynamic_decoded;
                for (uint32_t y = 0; y < height; y += band_h) {
                    sl_gx_texture band = level;
                    band.height = band_h;
                    band.data = ptr + (size_t)(y / band_h) * band_src;
                    band.size = band_src;
                    if (sl_gx_texture_decode(&band, SL_GX_TARGET_RGBA8, band_buf, band_rgba) != band_rgba) {
                        ok = 0;
                        break;
                    }
                    const size_t px_count = (size_t)width * band_h;
                    uint16_t* row_dst = dst16 + (size_t)y * width;
                    if (pack_rgb5a1) {
                        for (size_t k = 0; k < px_count; ++k) {
                            const uint8_t* px = band_buf + k * 4u;
                            row_dst[k] = (uint16_t)(((px[0] >> 3) << 11) | ((px[1] >> 3) << 6) | ((px[2] >> 3) << 1) |
                                                    (px[3] >= 128u ? 1u : 0u));
                        }
                    } else {
                        for (size_t k = 0; k < px_count; ++k) {
                            const uint8_t* px = band_buf + k * 4u;
                            row_dst[k] = (uint16_t)(((px[0] >> 4) << 12) | ((px[1] >> 4) << 8) | ((px[2] >> 4) << 4) |
                                                    (px[3] >> 4));
                        }
                    }
                }
                free(band_buf);
                band_buf = NULL;
                if (ok) {
                    sl_texture_desc desc = {SL_SIZE(sl_texture_desc)};
                    desc.width = width;
                    desc.height = height;
                    desc.mip_count = 1;
                    desc.format = pack_rgb5a1 ? SL_TEXTURE_RGB5A1 : SL_TEXTURE_RGBA4444;
                    desc.data = dynamic_decoded;
                    desc.debug_name = "preburst gvm";
                    const sl_texture tex = sl_texture_create(&desc);
                    if (tex.id != 0)
                        resident_store(token, tex, token_span);
                }
            }
            free(band_buf);
            if (dynamic_decoded_cap > 32768u) {
                free(dynamic_decoded);
                dynamic_decoded = NULL;
                dynamic_decoded_cap = 0;
            }
            return;
        }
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
    desc.format = (sl_texture_format)target;
    desc.data = dynamic_decoded;
    desc.debug_name = "preburst gvm";
    const sl_texture tex = sl_texture_create(&desc);
    if (tex.id != 0)
        resident_store(token, tex, token_span);
    if (dynamic_decoded_cap > 32768u) {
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
    while (mipmap && width > 8 && height > 8 && (uint64_t)width * height > 65536u) {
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
    const uint32_t token_span =
        (token == src_texels) ? (uint32_t)((size_t)(ptr - (const uint8_t*)src_texels) + src_size) : 1u;
    const sl_gx_texture level = {.format = (sl_gx_texture_format)format,
                                 .width = width,
                                 .height = height,
                                 .data = ptr,
                                 .size = src_size,
                                 .tlut = pal->entries,
                                 .tlut_format = (sl_gx_tlut_format)pal->format,
                                 .tlut_count = pal->count};
    const size_t bytes = sl_gx_texture_decoded_size(&level, SL_GX_TARGET_RGBA8);
    if (bytes == 0)
        return 0;
    if ((uint64_t)width * height > 16384u && (width & 7u) == 0 && (height & 7u) == 0) {
        const uint32_t band_h = 8u;
        const size_t band_src = sl_gx_texture_size((sl_gx_texture_format)format, width, band_h);
        const size_t band_rgba = (size_t)width * band_h * 4u;
        const size_t out16_bytes = (size_t)width * height * 2u;
        uint8_t* band_buf = band_src > 0 ? (uint8_t*)malloc(band_rgba) : NULL;
        if (band_buf != NULL && out16_bytes > dynamic_decoded_cap) {
            uint8_t* grown = realloc(dynamic_decoded, out16_bytes);
            if (grown != NULL) {
                dynamic_decoded = grown;
                dynamic_decoded_cap = out16_bytes;
            }
        }
        int32_t stored = 0;
        if (band_buf != NULL && dynamic_decoded != NULL && dynamic_decoded_cap >= out16_bytes) {
            int ok = 1;
            uint16_t* out16 = (uint16_t*)dynamic_decoded;
            for (uint32_t y = 0; y < height; y += band_h) {
                sl_gx_texture band = level;
                band.height = band_h;
                band.data = ptr + (size_t)(y / band_h) * band_src;
                band.size = band_src;
                if (sl_gx_texture_decode(&band, SL_GX_TARGET_RGBA8, band_buf, band_rgba) != band_rgba) {
                    ok = 0;
                    break;
                }
                const size_t px_count = (size_t)width * band_h;
                uint16_t* row_dst = out16 + (size_t)y * width;
                for (size_t k = 0; k < px_count; ++k) {
                    const uint8_t* px = band_buf + k * 4u;
                    row_dst[k] =
                        (uint16_t)(((px[0] >> 4) << 12) | ((px[1] >> 4) << 8) | ((px[2] >> 4) << 4) | (px[3] >> 4));
                }
            }
            free(band_buf);
            band_buf = NULL;
            if (ok) {
                sl_texture_desc desc = {SL_SIZE(sl_texture_desc)};
                desc.width = width;
                desc.height = height;
                desc.format = SL_TEXTURE_RGBA4444;
                desc.mip_count = 1;
                desc.data = out16;
                desc.debug_name = "preburst ci";
                const sl_texture tex = sl_texture_create(&desc);
                if (tex.id != 0) {
                    resident_store(token, tex, token_span);
                    stored = 1;
                }
            }
        }
        free(band_buf);
        if (dynamic_decoded_cap > 32768u) {
            free(dynamic_decoded);
            dynamic_decoded = NULL;
            dynamic_decoded_cap = 0;
        }
        return stored;
    }
    uint8_t* rgba = (uint8_t*)malloc(bytes);
    if (rgba == NULL)
        return 0;
    int32_t stored = 0;
    if (sl_gx_texture_decode(&level, SL_GX_TARGET_RGBA8, rgba, bytes) == bytes) {
        sl_texture_desc desc = {SL_SIZE(sl_texture_desc)};
        desc.width = width;
        desc.height = height;
        desc.format = SL_TEXTURE_RGBA8;
        desc.mip_count = 1;
        desc.data = rgba;
        desc.debug_name = "preburst ci";
        const sl_texture tex = sl_texture_create(&desc);
        if (tex.id != 0) {
            resident_store(token, tex, token_span);
            stored = 1;
        }
    }
    free(rgba);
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
#if defined(__DREAMCAST__)
    const sl_texture_format create_fmt =
        (target == SL_GX_TARGET_RGBA8 && width >= 8u && height >= 8u && (width & 7u) == 0 && (height & 7u) == 0)
            ? SL_TEXTURE_RGBA4444
            : (sl_texture_format)target;
#else
    const sl_texture_format create_fmt = (sl_texture_format)target;
#endif
    const palette* pal = ci ? &palettes[tlut] : NULL;
    if (d->texture.id != 0 && ci && (!d->has_palette || d->palette_hash != pal->hash) && d->drawn)
        return (sl_texture){0}; // all dynamic slots drawn with other palettes in this frame: fall back to static cache
    if (d->texture.id == 0 || d->width != width || d->height != height || d->format != (uint8_t)format ||
        d->target != (uint8_t)target) {
        if (d->texture.id != 0)
            sl_texture_release(d->texture);
        sl_texture_desc desc = {SL_SIZE(sl_texture_desc)};
        desc.width = width;
        desc.height = height;
        desc.format = create_fmt;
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
        if (ci) {
            if (!dynamic_snapshot_palette(d, tlut, pal))
                return (sl_texture){0};
        } else {
            d->tlut = -1;
            d->has_palette = 0;
        }
        d->dirty = 1;
    } else if (ci && (!d->has_palette || d->palette_hash != pal->hash)) {
        if (!dynamic_snapshot_palette(d, tlut, pal))
            return (sl_texture){0};
        d->dirty = 1;
    }
    d->drawn = 1;
    return d->texture;
}

static void flush_dynamics(void) {
#if defined(__DREAMCAST__)
    int flushed_large = 0;
#endif
    for (uint32_t i = 0; i < dynamic_slots; i++) {
        dynamic_target* d = &dynamics[i];
        const uint8_t was_drawn = d->drawn;
        d->drawn = 0;
        if (!was_drawn || d->texels == NULL || d->texture.id == 0 || !d->dirty)
            continue;
        if (is_ci(d->format) && (!d->has_palette || d->tlut_count == 0 || d->tlut_entries == NULL))
            continue;
        const size_t src_size = sl_gx_texture_size((sl_gx_texture_format)d->format, d->width, d->height);
        if (src_size == 0)
            continue;
        sl_gx_texture level = {.format = (sl_gx_texture_format)d->format,
                               .width = d->width,
                               .height = d->height,
                               .data = d->texels,
                               .size = src_size};
        if (is_ci(d->format)) {
            level.tlut = d->tlut_entries;
            level.tlut_format = (sl_gx_tlut_format)d->tlut_format;
            level.tlut_count = d->tlut_count;
        }
        const size_t bytes = sl_gx_texture_decoded_size(&level, (sl_gx_target)d->target);
        if (bytes == 0)
            continue;
#if defined(__DREAMCAST__)
        const sl_gx_target dtarget = (sl_gx_target)d->target;
        if ((dtarget == SL_GX_TARGET_RGBA8 || dtarget == SL_GX_TARGET_RG8 || dtarget == SL_GX_TARGET_RGB565 ||
             dtarget == SL_GX_TARGET_R8) &&
            d->width >= 8u && d->height >= 8u && (d->width & 7u) == 0 && (d->height & 7u) == 0) {
            // Decode 8-row GX tile bands directly into compact 8/16-bit pixels and update d->texture in-place
            // (never replacing or releasing d->texture mid-frame, since the current frame's recorded draws already
            // reference it).
            const uint32_t band_h = 8u;
            const size_t band_src = sl_gx_texture_size((sl_gx_texture_format)d->format, d->width, band_h);
            const size_t band_bpp = dtarget == SL_GX_TARGET_RGBA8 ? 4u : (dtarget == SL_GX_TARGET_R8 ? 1u : 2u);
            const size_t out_bpp = dtarget == SL_GX_TARGET_R8 ? 1u : 2u;
            const size_t band_bytes = (size_t)d->width * band_h * band_bpp;
            const size_t full_bytes = (size_t)d->width * d->height * out_bpp;
            if (full_bytes >= 65536u && flushed_large)
                continue; // leave additional large font pages for next frame to reuse the single 128 KiB staging pool
            if (band_src > 0 && band_bytes > 0) {
                if (full_bytes > dynamic_decoded_cap) {
                    free(dynamic_decoded);
                    dynamic_decoded = (uint8_t*)malloc(full_bytes);
                    static uint32_t last_reclaim_frame = 0;
                    if (dynamic_decoded == NULL && (frame_stamp - last_reclaim_frame) >= 60u) {
                        last_reclaim_frame = frame_stamp;
                        if (preburst_models_reclaim_ram(NULL))
                            dynamic_decoded = (uint8_t*)malloc(full_bytes);
                    }
                    dynamic_decoded_cap = dynamic_decoded != NULL ? full_bytes : 0;
                }
                uint8_t* band_buf = dynamic_decoded != NULL ? (uint8_t*)malloc(band_bytes) : NULL;
                if (band_buf != NULL) {
                    int ok = 1;
                    uint8_t* dst8 = dynamic_decoded;
                    uint16_t* dst16 = (uint16_t*)dynamic_decoded;
                    const uint8_t* src_base = (const uint8_t*)d->texels;
                    for (uint32_t y = 0; y < d->height; y += band_h) {
                        sl_gx_texture band = level;
                        band.height = band_h;
                        band.data = src_base + (size_t)(y / band_h) * band_src;
                        band.size = band_src;
                        if (sl_gx_texture_decode(&band, dtarget, band_buf, band_bytes) != band_bytes) {
                            ok = 0;
                            break;
                        }
                        if (dtarget == SL_GX_TARGET_RGBA8) {
                            const size_t px_count = (size_t)d->width * band_h;
                            uint16_t* row_dst = dst16 + (size_t)y * d->width;
                            for (size_t k = 0; k < px_count; ++k) {
                                const uint8_t* px = band_buf + k * 4u;
                                row_dst[k] = (uint16_t)(((px[0] >> 4) << 12) | ((px[1] >> 4) << 8) |
                                                        ((px[2] >> 4) << 4) | (px[3] >> 4));
                            }
                        } else if (dtarget == SL_GX_TARGET_R8) {
                            memcpy(dst8 + (size_t)y * d->width, band_buf, band_bytes);
                        } else {
                            memcpy(dst16 + (size_t)y * d->width, band_buf, band_bytes);
                        }
                    }
                    free(band_buf);
                    if (ok && sl_texture_update(d->texture, dynamic_decoded) == SL_OK) {
                        d->dirty = 0;
                        if (full_bytes >= 65536u)
                            flushed_large = 1;
                    }
                } else {
                    SL_WARN("preburst.texture", "flush_dynamics: OOM allocating %u KiB for %ux%u dynamic texture",
                            (unsigned)(full_bytes >> 10), (unsigned)d->width, (unsigned)d->height);
                }
                if (dynamic_decoded_cap > 16384u) {
                    free(dynamic_decoded);
                    dynamic_decoded = NULL;
                    dynamic_decoded_cap = 0;
                }
                continue;
            }
        }
#endif
        if (bytes > dynamic_decoded_cap) {
            uint8_t* grown = realloc(dynamic_decoded, bytes);
            if (grown == NULL)
                continue;
            dynamic_decoded = grown;
            dynamic_decoded_cap = bytes;
        }
        if (sl_gx_texture_decode(&level, (sl_gx_target)d->target, dynamic_decoded, bytes) == bytes) {
            (void)sl_texture_update(d->texture, dynamic_decoded);
            d->dirty = 0;
        }
#if defined(__DREAMCAST__)
        if (dynamic_decoded_cap > 16384u) {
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
    const uint32_t game_width = width > 640 ? 640 : width;
    const size_t size = sl_gx_texture_size((sl_gx_texture_format)format, game_width, height);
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
    return a->texels == b->texels && a->width == b->width && a->height == b->height && a->tlut == b->tlut &&
           a->min_lod == b->min_lod && a->max_lod == b->max_lod && a->lod_bias == b->lod_bias &&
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
    dynamic_target* dyn = target == NULL && b->levels == 1 ? dynamic_at_for_bind(b->texels, b->format, b->tlut) : NULL;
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
#if defined(__DREAMCAST__)
        // Dreamcast does not upload hardware mip chains (supports_mipmaps == 0), so only level 0 is sampled; reuse
        // kept_hash on level 0 instead of re-hashing every mipmapped texture's texels every frame.
        m->texture = sl_gx_texture_cache_get_hashed(cache, &levels[0], kept_hash(levels[0].data, levels[0].size));
#else
        if (count == 1)
            m->texture = sl_gx_texture_cache_get_hashed(cache, &levels[0], kept_hash(levels[0].data, levels[0].size));
        else
            m->texture = sl_gx_texture_cache_get(cache, levels, count);
#endif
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
    map* m = &maps[index];
    if (same_bind(&m->bind, &b))
        return;
    sl_gx_texture levels[SL_GX_MAX_LEVELS];
    const uint32_t count = texels != NULL ? chain(&b, NULL, levels, b.levels) : 0;
    for (uint32_t i = 0; i < count; i++)
        b.size += levels[i].size;
    m->bind = b;
    m->stale = 1;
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
    const uint32_t actual = entries != NULL ? count : 0;
    if (p->generation != 0 && p->format == (uint8_t)format && p->count == actual &&
        (actual == 0 || memcmp(p->entries, entries, actual * sizeof *p->entries) == 0))
        return;
    if (actual > p->capacity) {
        uint16_t* grown = realloc(p->entries, actual * sizeof *grown);
        if (grown == NULL) {
            SL_ERROR("preburst.texture", "out of memory for palette %u's %u entries", name, actual);
            return;
        }
        p->entries = grown;
        p->capacity = actual;
    }
    if (actual != 0)
        memcpy(p->entries, entries, actual * sizeof *p->entries);
    p->count = actual;
    p->format = (uint8_t)format;
    p->generation++;
    p->hash = actual != 0 ? sl_hash_xxh3(p->entries, actual * sizeof *p->entries, (uint64_t)(uint8_t)format + 1u) : 0;
    for (uint32_t i = 0; i < PREBURST_TEXTURE_MAPS; i++)
        if (maps[i].bind.tlut == (int32_t)name)
            maps[i].stale = 1;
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
    resident_release_range(begin, end);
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
        if (at != 0 && at < end && at + dynamics[i].size > begin)
            dynamic_reset(&dynamics[i]);
    }
}

void preburst_draw_texels_dynamic(const void* texels, uint32_t size) {
    if (texels == NULL || size == 0)
        return;
    const uintptr_t begin = (uintptr_t)texels, end = begin + size;
    for (uint32_t i = 0; i < kept_slots; i++)
        if (kept_table[i].texels != 0 && kept_table[i].texels < end &&
            kept_table[i].texels + kept_table[i].size > begin)
            kept_table[i].valid = 0;
    int found = 0;
    int any_uncreated = 0;
    dynamic_target* free_slot = NULL;
    for (uint32_t i = 0; i < dynamic_slots; i++) {
        if (dynamics[i].texels == texels) {
            dynamics[i].size = size;
            dynamics[i].dirty = 1;
            if (dynamics[i].texture.id == 0)
                any_uncreated = 1;
            found = 1;
        } else if (dynamics[i].texels == NULL && free_slot == NULL) {
            free_slot = &dynamics[i];
        }
    }
    if (!found) {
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
    if (any_uncreated) {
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
        dynamic_target* dyn = dynamic_at_for_bind(texels, format, tlut);
        if (dyn != NULL) {
            const sl_texture tex = dynamic_bind(dyn, width, height, format, tlut);
            if (tex.id != 0)
                return tex;
        }
    }
    tlut = is_ci(format) ? tlut : -1;
    const uint32_t pal_generation = (tlut >= 0 && tlut < PREBURST_TLUT_NAMES) ? palettes[tlut].generation : 0;
    made_texture* slot = &made[((uint64_t)(uintptr_t)texels * 0x9E3779B97F4A7C15ull >> 40) & (made_slots - 1)];
    if (slot->texels == texels && slot->frame == frame_stamp && slot->generation == pal_generation &&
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
#if defined(__DREAMCAST__)
    const sl_texture texture =
        sl_gx_texture_cache_get_hashed(cache, &levels[0], kept_hash(levels[0].data, levels[0].size));
#else
    const sl_texture texture =
        count == 1 ? sl_gx_texture_cache_get_hashed(cache, &levels[0], kept_hash(levels[0].data, levels[0].size))
                   : sl_gx_texture_cache_get(cache, levels, count);
#endif
    *slot = (made_texture){.texels = texture.id != 0 ? texels : NULL,
                           .size = size,
                           .width = width,
                           .height = height,
                           .frame = frame_stamp,
                           .generation = pal_generation,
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
    const copy_target* target = b != NULL ? target_at(b->texels) : NULL;
    const uint32_t w = target != NULL ? target->width : (b != NULL ? b->width : 0);
    const uint32_t h = target != NULL ? target->height : (b != NULL ? b->height : 0);
    const int given = b != NULL && b->texels != NULL && w <= 0xFFFF && h <= 0xFFFF;
    size[0] = given ? (uint16_t)w : 0;
    size[1] = given ? (uint16_t)h : 0;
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
