// SPDX-License-Identifier: GPL-3.0-or-later
// GX's functions and render modes that the game's units call, as stubs until steps 15 and 17 move each file that calls
// GX to a seam on sonarlib's kits. pre:burst never links a GX front end.
//
// - A function that draws, loads or sets state does nothing, and its first call logs once, in the module "preburst.gx".
// - A getter gives back what its setter stored, as the SDK keeps it.
// - The copy clear is kept for the frame's seam (seam/frame.c), which clears each frame to it.
// - GXBegin's and GXCallDisplayList's calls are counted for the scene's view (seam/view.c), which opens a view at the
//   first 3D draw after the view's state changed.
// - Arithmetic the game's sizes read (GXGetTexBufferSize, GXGetYScaleFactor, GXAdjustForOverscan) is computed as the
//   SDK computes it, written from its behavior, in the order of its operations.
// - The render modes hold the SDK's values, which sonarlib's VIConfigure reads.
// - The fog, which GXSetFog, GXInitFogAdjTable and GXSetFogRangeAdj compute as the SDK does, is kept as GX's registers
//   keep it, for the draws (preburst_gx_fog_state). The lights and the channels' colors are the lights' seam's
//   (seam/lights.c), which the game's light functions call with no GX.
//
// The file goes with the last call to GX in the game's code.
#include <dolphin/gx.h>
#include <libc/math.h>

#include <sonar/log.h>

#include <string.h>

#include "preburst_seam.h"

// The calls of the functions that do nothing (preburst_gx_calls), relaxed: any thread may call them.
static uint64_t calls;

// The first call of the function it is in logs that it does nothing; later calls log nothing. Each call counts. Any
// thread.
#define PREBURST_GX_STUB()                                                                                             \
    do {                                                                                                               \
        static int preburst_gx_said;                                                                                   \
        (void)__atomic_fetch_add(&calls, 1, __ATOMIC_RELAXED);                                                         \
        if (!__atomic_exchange_n(&preburst_gx_said, 1, __ATOMIC_RELAXED))                                              \
            SL_WARN("preburst.gx", "%s does nothing: GX is a stub until the kits replace it", __func__);               \
    } while (0)

// What the SDK keeps of the state its getters read.
static struct {
    u32 copy_height; // GXSetDispCopySrc's height as the register keeps it: (height - 1) & 0x3FF
    GXTlutRegionCallback tlut_region;
    GXColor copy_clear; // GXSetCopyClear's color and depth, which the frame's seam clears to (preburst_gx_copy_clear)
    u32 copy_clear_z;
    GXFifoObj fifo;
} state = {.copy_clear = {64, 64, 64, 255}, .copy_clear_z = 0xFFFFFF}; // GXInit's copy clear
// GXBegin's and GXCallDisplayList's calls (preburst_gx_draws), relaxed: any thread may draw.
static uint64_t draws;
// GXInit's fog (The fog, below).
static void lighting_init(void);
// The stub's caller, for the census of GX's state (preburst_gx_census_*).
#define PREBURST_GX_CALLER __builtin_return_address(0)

// --- The render modes ---------------------------------------------------------------------------------------------

#define PREBURST_GX_SAMPLES                                                                                            \
    {{6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}}

// clang-format off: the modes' fields line up across the modes.
GXRenderModeObj GXNtsc480IntDf = {VI_TVMODE_NTSC_INT, 640, 480, 480, 40, 0, 640, 480, VI_XFBMODE_DF, 0, 0,
                                  PREBURST_GX_SAMPLES, {8, 8, 10, 12, 10, 8, 8}};
GXRenderModeObj GXNtsc480Int = {VI_TVMODE_NTSC_INT, 640, 480, 480, 40, 0, 640, 480, VI_XFBMODE_DF, 0, 0,
                                PREBURST_GX_SAMPLES, {0, 0, 21, 22, 21, 0, 0}};
GXRenderModeObj GXNtsc480Prog = {VI_TVMODE_NTSC_PROG, 640, 480, 480, 40, 0, 640, 480, VI_XFBMODE_SF, 0, 0,
                                 PREBURST_GX_SAMPLES, {0, 0, 21, 22, 21, 0, 0}};
GXRenderModeObj GXMpal480IntDf = {VI_TVMODE_MPAL_INT, 640, 480, 480, 40, 0, 640, 480, VI_XFBMODE_DF, 0, 0,
                                  PREBURST_GX_SAMPLES, {8, 8, 10, 12, 10, 8, 8}};
GXRenderModeObj GXPal528IntDf = {VI_TVMODE_PAL_INT, 640, 528, 528, 40, 23, 640, 528, VI_XFBMODE_DF, 0, 0,
                                 PREBURST_GX_SAMPLES, {8, 8, 10, 12, 10, 8, 8}};
// clang-format on

// --- Arithmetic ---------------------------------------------------------------------------------------------------

// A texture format's tile, as shifts of its width and height in texels: 8 x 8 for 4-bit texels, 8 x 4 for 8-bit, 4 x 4
// for 16- and 32-bit. 0 and 0 for a format GX has not.
static void tile_shift(u32 format, u32* x, u32* y) {
    switch (format) {
    case GX_TF_I4:
    case GX_TF_C4:
    case GX_TF_CMPR:
    case GX_CTF_R4:
    case GX_CTF_Z4:
        *x = 3;
        *y = 3;
        break;
    case GX_TF_I8:
    case GX_TF_IA4:
    case GX_TF_C8:
    case GX_TF_Z8:
    case GX_CTF_RA4:
    case GX_TF_A8:
    case GX_CTF_R8:
    case GX_CTF_G8:
    case GX_CTF_B8:
    case GX_CTF_Z8M:
    case GX_CTF_Z8L:
        *x = 3;
        *y = 2;
        break;
    case GX_TF_IA8:
    case GX_TF_RGB565:
    case GX_TF_RGB5A3:
    case GX_TF_RGBA8:
    case GX_TF_C14X2:
    case GX_TF_Z16:
    case GX_TF_Z24X8:
    case GX_CTF_RA8:
    case GX_CTF_RG8:
    case GX_CTF_GB8:
    case GX_CTF_Z16L:
        *x = 2;
        *y = 2;
        break;
    default:
        *x = 0;
        *y = 0;
        break;
    }
}

u32 GXGetTexBufferSize(u16 width, u16 height, u32 format, GXBool mipmap, u8 max_lod) {
    u32 shift_x;
    u32 shift_y;
    tile_shift(format, &shift_x, &shift_y);
    // A tile is 32 bytes; RGBA8's and Z24X8's take two, their halves in two passes.
    const u32 tile_bytes = format == GX_TF_RGBA8 || format == GX_TF_Z24X8 ? 64 : 32;
    if (mipmap != 1) {
        return ((width + (1u << shift_x) - 1) >> shift_x) * ((height + (1u << shift_y) - 1) >> shift_y) * tile_bytes;
    }
    u32 size = 0;
    for (u32 level = 0; level < max_lod; level++) {
        size += tile_bytes * (((width + (1u << shift_x) - 1) >> shift_x) * ((height + (1u << shift_y) - 1) >> shift_y));
        if (width == 1 && height == 1)
            break;
        width = width > 1 ? width >> 1 : 1;
        height = height > 1 ? height >> 1 : 1;
    }
    return size;
}

// The lines a display copy of `height` lines writes at the scale `scale` (256 / the vertical scale, 9 bits), at most
// 1024.
static u32 copy_lines(u32 height, u32 scale) {
    u32 lines = (height - 1) * 0x100 / scale + 1;
    if (scale > 128 && scale < 256) {
        u32 odd = scale;
        while ((odd & 1) == 0)
            odd >>= 1;
        if (height % odd == 0)
            lines++;
    }
    return lines > 1024 ? 1024 : lines;
}

f32 GXGetYScaleFactor(u16 efbHeight, u16 xfbHeight) {
    // The scale that writes xfbHeight lines: the largest of those whose copy writes no more, then on up to the first
    // that writes all of them, the one before it returned.
    u32 target = xfbHeight;
    f32 scale = (f32)xfbHeight / (f32)efbHeight;
    u32 lines = copy_lines(efbHeight, (u32)(256.0f / scale) & 0x1FF);
    while (lines > xfbHeight) {
        target--;
        scale = (f32)target / (f32)efbHeight;
        lines = copy_lines(efbHeight, (u32)(256.0f / scale) & 0x1FF);
    }
    f32 result = scale;
    while (lines < xfbHeight) {
        result = scale;
        target++;
        scale = (f32)target / (f32)efbHeight;
        lines = copy_lines(efbHeight, (u32)(256.0f / scale) & 0x1FF);
    }
    return result;
}

void GXAdjustForOverscan(GXRenderModeObj* rmin, GXRenderModeObj* rmout, u16 hor, u16 ver) {
    const u16 hor2 = (u16)(hor * 2);
    const u16 ver2 = (u16)(ver * 2);
    if (rmin != rmout)
        *rmout = *rmin;
    rmout->fbWidth = (u16)(rmin->fbWidth - hor2);
    rmout->efbHeight = (u16)(rmin->efbHeight - (u32)ver2 * rmin->efbHeight / rmin->xfbHeight);
    // A single-field frame buffer on an interlaced mode has half the lines.
    if (rmin->xFBmode == VI_XFBMODE_SF && (rmin->viTVmode & 2) != 2)
        rmout->xfbHeight = (u16)(rmin->xfbHeight - ver);
    else
        rmout->xfbHeight = (u16)(rmin->xfbHeight - ver2);
    rmout->viWidth = (u16)(rmin->viWidth - hor2);
    rmout->viHeight = (u16)(rmin->viHeight - ver2);
    rmout->viXOrigin = (u16)(rmin->viXOrigin + hor);
    rmout->viYOrigin = (u16)(rmin->viYOrigin + ver);
}

// --- State the getters read ---------------------------------------------------------------------------------------

GXFifoObj* GXInit(void* base, u32 size) {
    (void)base;
    (void)size;
    PREBURST_GX_STUB();
    // The SDK's GXInit sets the copy clear to a dark gray and the far depth, and the fog.
    GXSetCopyClear((GXColor){64, 64, 64, 255}, 0xFFFFFF);
    lighting_init();
    return &state.fifo;
}

// The frame's seam reads it (seam/frame.c), so it is not a stub: each frame clears to it.
void GXSetCopyClear(GXColor clear_clr, u32 clear_z) {
    state.copy_clear = clear_clr;
    state.copy_clear_z = clear_z & 0xFFFFFF;
}

void preburst_gx_copy_clear(uint8_t rgba[4], uint32_t* depth) {
    if (rgba != NULL) {
        rgba[0] = state.copy_clear.r;
        rgba[1] = state.copy_clear.g;
        rgba[2] = state.copy_clear.b;
        rgba[3] = state.copy_clear.a;
    }
    if (depth != NULL)
        *depth = state.copy_clear_z;
}

uint64_t preburst_gx_draws(void) { return __atomic_load_n(&draws, __ATOMIC_RELAXED); }

uint64_t preburst_gx_calls(void) { return __atomic_load_n(&calls, __ATOMIC_RELAXED); }

// GX's texture matrices 0 to 9 (GXLoadTexMtxImm), the identity until loaded, and the loads of other ids. The game's
// thread.
#define PREBURST_GX_IDENTITY {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}
static f32 texture_matrices[10][3][4] = {
    PREBURST_GX_IDENTITY, PREBURST_GX_IDENTITY, PREBURST_GX_IDENTITY, PREBURST_GX_IDENTITY, PREBURST_GX_IDENTITY,
    PREBURST_GX_IDENTITY, PREBURST_GX_IDENTITY, PREBURST_GX_IDENTITY, PREBURST_GX_IDENTITY, PREBURST_GX_IDENTITY};
#undef PREBURST_GX_IDENTITY
static uint64_t texture_matrices_ignored;

const float (*preburst_gx_texture_matrices(uint64_t* ignored))[3][4] {
    if (ignored != NULL)
        *ignored = texture_matrices_ignored;
    return (const float (*)[3][4])texture_matrices;
}

void preburst_gx_set_texture_matrix(uint32_t index, const float matrix[3][4]) {
    if (index >= 10)
        return;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c)
            texture_matrices[index][r][c] = matrix[r][c];
}

void GXSetViewport(f32 left, f32 top, f32 wd, f32 ht, f32 nearz, f32 farz) {
    PREBURST_GX_STUB();
    preburst_gx_census_viewport((const float[6]){left, top, wd, ht, nearz, farz}, PREBURST_GX_CALLER);
}

void GXSetDispCopySrc(u16 left, u16 top, u16 wd, u16 ht) {
    (void)left;
    (void)top;
    (void)wd;
    PREBURST_GX_STUB();
    state.copy_height = (u32)(ht - 1) & 0x3FF;
}

u32 GXSetDispCopyYScale(f32 vscale) {
    PREBURST_GX_STUB();
    return copy_lines(state.copy_height + 1, (u32)(256.0f / vscale) & 0x1FF);
}

GXTlutRegionCallback GXSetTlutRegionCallback(GXTlutRegionCallback f) {
    PREBURST_GX_STUB();
    const GXTlutRegionCallback before = state.tlut_region;
    state.tlut_region = f;
    return before;
}

// --- The fog (step 17f) -----------------------------------------------------------------------------------------

// The fog's registers as GXSetFog and GXSetFogRangeAdj last set them (preburst_gx_fog_state). The game's thread.
static struct {
    preburst_gx_fog fog;
    preburst_gx_fog_counts counts;
} lighting;

// The console's 1 << n as an int (slw), whose count is taken mod 64, giving 0 from 32.
static s32 shift_one(u32 n) {
    n &= 63;
    return n < 32 ? (s32)(1u << n) : 0;
}

// A fog register's A or C: the float's sign, exponent and top 11 mantissa bits.
static f32 fog_register(f32 x) {
    u32 bits;
    memcpy(&bits, &x, sizeof bits);
    bits &= 0xFFFFF000u;
    memcpy(&x, &bits, sizeof x);
    return x;
}

// The fog set to `fog`: a change, when any of its values' bits differ, is counted.
static void fog_set(const preburst_gx_fog* fog) {
    const preburst_gx_fog* now = &lighting.fog;
    if (fog->function == now->function && memcmp(&fog->a, &now->a, sizeof fog->a) == 0 &&
        memcmp(&fog->c, &now->c, sizeof fog->c) == 0 && fog->b_magnitude == now->b_magnitude &&
        fog->b_shift == now->b_shift && memcmp(fog->color, now->color, sizeof fog->color) == 0 &&
        fog->range == now->range && fog->range_center == now->range_center &&
        memcmp(fog->range_k, now->range_k, sizeof fog->range_k) == 0)
        return;
    const uint32_t changes = now->changes + 1;
    lighting.fog = *fog;
    lighting.fog.changes = changes;
    lighting.counts.fog_set++;
}

void GXSetFog(GXFogType type, f32 startz, f32 endz, f32 nearz, f32 farz, GXColor color) {
    lighting.counts.fogs++;
    f32 A;
    f32 B;
    f32 C;
    if (farz == nearz || endz == startz) {
        A = 0.0f;
        B = 0.5f;
        C = 0.0f;
    } else {
        A = (farz * nearz) / ((farz - nearz) * (endz - startz));
        B = farz / (farz - nearz);
        C = startz / (endz - startz);
    }
    // B's mantissa, from 0.5 to 1, and exponent, unless B is not positive; the exponent wraps as an unsigned.
    f32 B_mant = B;
    u32 B_expn = 0;
    while (B_mant > 1.0) {
        B_mant *= 0.5f;
        B_expn++;
    }
    while (B_mant > 0.0f && B_mant < 0.5) {
        B_mant *= 2.0f;
        B_expn--;
    }
    preburst_gx_fog fog = lighting.fog;
    // The type in the register's 3 bits, whose fourth, the orthographic types', the register's id clears.
    fog.function = (u32)type & 7;
    fog.a = fog_register(A / (f32)shift_one(B_expn + 1));
    fog.c = fog_register(C);
    // Below 2^24 from a mantissa. The runtime's conversion to unsigned (__cvt_fp2unsigned) gives 0 below 0 and all ones
    // for a NaN, of which GXSetFog keeps the register's 24 bits.
    const f32 magnitude = 8.388638e6f * B_mant;
    fog.b_magnitude = magnitude > 0.0f ? (u32)magnitude & 0xFFFFFF : magnitude != magnitude ? 0xFFFFFF : 0;
    fog.b_shift = (B_expn + 1) & 31;
    fog.color[0] = color.r;
    fog.color[1] = color.g;
    fog.color[2] = color.b;
    fog_set(&fog);
}

void GXInitFogAdjTable(GXFogAdjTable* table, u16 width, f32 projmtx[4][4]) {
    f32 nearZ;
    f32 sideX;
    if (0.0 == projmtx[3][3]) {
        nearZ = projmtx[2][3] / (projmtx[2][2] - 1.0f);
        sideX = (nearZ * (1.0f + projmtx[0][2])) / projmtx[0][0];
    } else {
        nearZ = (1.0f + projmtx[2][3]) / projmtx[2][2];
        sideX = -(projmtx[0][3] - 1.0f) / projmtx[0][0];
    }
    const f32 iw = 2.0f / width;
    for (u32 i = 0; i < 10; i++) {
        f32 xi = (f32)((i + 1) << 5);
        xi *= iw;
        xi *= sideX;
        const f32 rangeVal = sqrtf(1.0f + ((xi * xi) / (nearZ * nearZ)));
        table->r[i] = (u16)((u32)(256.0f * rangeVal) & 0xFFF);
    }
}

void preburst_gx_fog_get_counts(preburst_gx_fog_counts* out) { *out = lighting.counts; }

void preburst_gx_frame_end(void) { preburst_gx_census_frame_end(); }

void GXSetFogRangeAdj(GXBool enable, u16 center, GXFogAdjTable* table) {
    lighting.counts.ranges++;
    preburst_gx_fog fog = lighting.fog;
    // The table's registers keep its entries while the adjustment is off.
    if (enable) {
        for (u32 i = 0; i < 10; i++)
            fog.range_k[i] = table->r[i] & 0xFFF;
    }
    fog.range = enable ? 1 : 0;
    fog.range_center = (s16)((s32)((center + 342u) & 0x3FF) - 342);
    fog_set(&fog);
}

const preburst_gx_fog* preburst_gx_fog_state(void) { return &lighting.fog; }

// GXInit's fog: none, and no range adjustment. Nothing is counted. (GXInit's lights and channels are the lights' seam's
// own start, seam/lights.c.)
static void lighting_init(void) {
    const preburst_gx_fog_counts counts = lighting.counts;
    const uint32_t changes = lighting.fog.changes;
    memset(&lighting.fog, 0, sizeof lighting.fog);
    GXSetFog(GX_FOG_NONE, 0.0f, 1.0f, 0.1f, 1.0f, (GXColor){0, 0, 0, 0});
    GXSetFogRangeAdj(GX_DISABLE, 0, NULL);
    lighting.fog.changes = changes;
    lighting.counts = counts;
}

// --- Drawing, loading and state that nothing reads back ----------------------------------------------------------

// A draw counts, for the scene's view (preburst_gx_draws).
void GXBegin(GXPrimitive type, GXVtxFmt vtxfmt, u16 nverts) {
    (void)type, (void)vtxfmt, (void)nverts;
    PREBURST_GX_STUB();
    (void)__atomic_fetch_add(&draws, 1, __ATOMIC_RELAXED);
}
void GXCallDisplayList(void* list, u32 nbytes) {
    (void)list, (void)nbytes;
    PREBURST_GX_STUB();
    (void)__atomic_fetch_add(&draws, 1, __ATOMIC_RELAXED);
}
void GXClearVtxDesc(void) { PREBURST_GX_STUB(); }
void GXCopyDisp(void* dest, GXBool clear) {
    (void)dest, (void)clear;
    PREBURST_GX_STUB();
}
void GXCopyTex(void* dest, GXBool clear) {
    (void)dest, (void)clear;
    PREBURST_GX_STUB();
}
void GXDrawDone(void) { PREBURST_GX_STUB(); }
void GXInitTexObj(GXTexObj* obj, void* image_ptr, u16 width, u16 height, GXTexFmt format, GXTexWrapMode wrap_s,
                  GXTexWrapMode wrap_t, u8 mipmap) {
    (void)obj, (void)image_ptr, (void)width, (void)height, (void)format, (void)wrap_s, (void)wrap_t, (void)mipmap;
    PREBURST_GX_STUB();
}
void GXInitTexObjCI(GXTexObj* obj, void* image_ptr, u16 width, u16 height, GXCITexFmt format, GXTexWrapMode wrap_s,
                    GXTexWrapMode wrap_t, u8 mipmap, u32 tlut_name) {
    (void)obj, (void)image_ptr, (void)width, (void)height, (void)format, (void)wrap_s, (void)wrap_t, (void)mipmap;
    (void)tlut_name;
    PREBURST_GX_STUB();
}
void GXInitTexObjLOD(GXTexObj* obj, GXTexFilter min_filt, GXTexFilter mag_filt, f32 min_lod, f32 max_lod, f32 lod_bias,
                     GXBool bias_clamp, GXBool do_edge_lod, GXAnisotropy max_aniso) {
    (void)obj, (void)min_filt, (void)mag_filt, (void)min_lod, (void)max_lod, (void)lod_bias, (void)bias_clamp;
    (void)do_edge_lod, (void)max_aniso;
    PREBURST_GX_STUB();
}
void GXInitTlutObj(GXTlutObj* tlut_obj, void* lut, GXTlutFmt fmt, u16 n_entries) {
    (void)tlut_obj, (void)lut, (void)fmt, (void)n_entries;
    PREBURST_GX_STUB();
}
void GXInitTlutRegion(GXTlutRegion* region, u32 tmem_addr, GXTlutSize tlut_size) {
    (void)region, (void)tmem_addr, (void)tlut_size;
    PREBURST_GX_STUB();
}
void GXLoadNrmMtxImm(f32 mtx[3][4], u32 id) {
    (void)mtx, (void)id;
    PREBURST_GX_STUB();
}
void GXLoadPosMtxImm(f32 mtx[3][4], u32 id) {
    PREBURST_GX_STUB();
    preburst_gx_census_position((const float (*)[4])mtx, id, PREBURST_GX_CALLER);
}
// Kept for the Ginja draws (preburst_gx_texture_matrices), not a stub.
void GXLoadTexMtxImm(f32 mtx[][4], u32 id, GXTexMtxType type) {
    if (id < GX_TEXMTX0 || id > GX_TEXMTX9 || (id - GX_TEXMTX0) % 3 != 0) {
        texture_matrices_ignored++;
        return;
    }
    f32(*kept)[4] = texture_matrices[(id - GX_TEXMTX0) / 3];
    const int rows = type == GX_MTX2x4 ? 2 : 3;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < 4; ++c)
            kept[r][c] = mtx[r][c];
}
void GXLoadTexObj(GXTexObj* obj, GXTexMapID id) {
    (void)obj, (void)id;
    PREBURST_GX_STUB();
}
void GXLoadTlut(GXTlutObj* obj, u32 idx) {
    (void)obj, (void)idx;
    PREBURST_GX_STUB();
}
void GXPixModeSync(void) { PREBURST_GX_STUB(); }
void GXSetAlphaCompare(GXCompare comp0, u8 ref0, GXAlphaOp op, GXCompare comp1, u8 ref1) {
    PREBURST_GX_STUB();
    preburst_gx_census_alpha_compare(comp0, ref0, op, comp1, ref1, PREBURST_GX_CALLER);
}
void GXSetArray(GXAttr attr, const void* data, u8 stride) {
    (void)attr, (void)data, (void)stride;
    PREBURST_GX_STUB();
}
void GXSetBlendMode(GXBlendMode type, GXBlendFactor src_factor, GXBlendFactor dst_factor, GXLogicOp op) {
    PREBURST_GX_STUB();
    preburst_gx_census_blend(type, src_factor, dst_factor, op, PREBURST_GX_CALLER);
}
void GXSetChanCtrl(GXChannelID chan, GXBool enable, GXColorSrc amb_src, GXColorSrc mat_src, u32 light_mask,
                   GXDiffuseFn diff_fn, GXAttnFn attn_fn) {
    (void)chan, (void)enable, (void)amb_src, (void)mat_src, (void)light_mask, (void)diff_fn, (void)attn_fn;
    PREBURST_GX_STUB();
}
void GXSetColorUpdate(GXBool update_enable) {
    PREBURST_GX_STUB();
    preburst_gx_census_color_update(update_enable, PREBURST_GX_CALLER);
}
void GXSetCopyFilter(GXBool aa, const u8 sample_pattern[12][2], GXBool vf, const u8 vfilter[7]) {
    (void)aa, (void)sample_pattern, (void)vf, (void)vfilter;
    PREBURST_GX_STUB();
}
void GXSetCullMode(GXCullMode mode) {
    PREBURST_GX_STUB();
    preburst_gx_census_cull(mode, PREBURST_GX_CALLER);
}
void GXSetCurrentMtx(u32 id) {
    PREBURST_GX_STUB();
    preburst_gx_census_current(id, PREBURST_GX_CALLER);
}
void GXSetDispCopyDst(u16 wd, u16 ht) {
    (void)wd, (void)ht;
    PREBURST_GX_STUB();
}
void GXSetIndTexCoordScale(GXIndTexStageID ind_state, GXIndTexScale scale_s, GXIndTexScale scale_t) {
    (void)ind_state, (void)scale_s, (void)scale_t;
    PREBURST_GX_STUB();
}
void GXSetIndTexMtx(GXIndTexMtxID mtx_sel, f32 offset[2][3], s8 scale_exp) {
    (void)mtx_sel, (void)offset, (void)scale_exp;
    PREBURST_GX_STUB();
}
void GXSetIndTexOrder(GXIndTexStageID ind_stage, GXTexCoordID tex_coord, GXTexMapID tex_map) {
    (void)ind_stage, (void)tex_coord, (void)tex_map;
    PREBURST_GX_STUB();
}
void GXSetLineWidth(u8 width, GXTexOffset texOffsets) {
    (void)width, (void)texOffsets;
    PREBURST_GX_STUB();
}
void GXSetNumChans(u8 nChans) {
    (void)nChans;
    PREBURST_GX_STUB();
}
void GXSetNumIndStages(u8 nIndStages) {
    (void)nIndStages;
    PREBURST_GX_STUB();
}
void GXSetNumTevStages(u8 nStages) {
    (void)nStages;
    PREBURST_GX_STUB();
}
void GXSetNumTexGens(u8 nTexGens) {
    (void)nTexGens;
    PREBURST_GX_STUB();
}
void GXSetPixelFmt(GXPixelFmt pix_fmt, GXZFmt16 z_fmt) {
    (void)pix_fmt, (void)z_fmt;
    PREBURST_GX_STUB();
}
void GXSetScissor(u32 left, u32 top, u32 wd, u32 ht) {
    PREBURST_GX_STUB();
    preburst_gx_census_scissor(left, top, wd, ht, PREBURST_GX_CALLER);
}
void GXSetScissorBoxOffset(s32 x_off, s32 y_off) {
    PREBURST_GX_STUB();
    preburst_gx_census_scissor_offset(x_off, y_off, PREBURST_GX_CALLER);
}
void GXSetTevColorIn(GXTevStageID stage, GXTevColorArg a, GXTevColorArg b, GXTevColorArg c, GXTevColorArg d) {
    (void)stage, (void)a, (void)b, (void)c, (void)d;
    PREBURST_GX_STUB();
}
void GXSetTevColorOp(GXTevStageID stage, GXTevOp op, GXTevBias bias, GXTevScale scale, GXBool clamp,
                     GXTevRegID out_reg) {
    (void)stage, (void)op, (void)bias, (void)scale, (void)clamp, (void)out_reg;
    PREBURST_GX_STUB();
}
void GXSetTevDirect(GXTevStageID tev_stage) {
    (void)tev_stage;
    PREBURST_GX_STUB();
}
void GXSetTevIndWarp(GXTevStageID tev_stage, GXIndTexStageID ind_stage, GXBool signed_offsets, GXBool replace_mode,
                     GXIndTexMtxID matrix_sel) {
    (void)tev_stage, (void)ind_stage, (void)signed_offsets, (void)replace_mode, (void)matrix_sel;
    PREBURST_GX_STUB();
}
void GXSetTevOp(GXTevStageID id, GXTevMode mode) {
    (void)id, (void)mode;
    PREBURST_GX_STUB();
}
void GXSetTevOrder(GXTevStageID stage, GXTexCoordID coord, GXTexMapID map, GXChannelID color) {
    (void)stage, (void)coord, (void)map, (void)color;
    PREBURST_GX_STUB();
}
void GXSetTevSwapMode(GXTevStageID stage, GXTevSwapSel ras_sel, GXTevSwapSel tex_sel) {
    (void)stage, (void)ras_sel, (void)tex_sel;
    PREBURST_GX_STUB();
}
void GXSetTevSwapModeTable(GXTevSwapSel table, GXTevColorChan red, GXTevColorChan green, GXTevColorChan blue,
                           GXTevColorChan alpha) {
    (void)table, (void)red, (void)green, (void)blue, (void)alpha;
    PREBURST_GX_STUB();
}
void GXSetTexCoordGen2(GXTexCoordID dst_coord, GXTexGenType func, GXTexGenSrc src_param, u32 mtx, GXBool normalize,
                       u32 postmtx) {
    (void)dst_coord, (void)func, (void)src_param, (void)mtx, (void)normalize, (void)postmtx;
    PREBURST_GX_STUB();
}
void GXSetTexCopyDst(u16 wd, u16 ht, GXTexFmt fmt, GXBool mipmap) {
    (void)wd, (void)ht, (void)fmt, (void)mipmap;
    PREBURST_GX_STUB();
}
void GXSetTexCopySrc(u16 left, u16 top, u16 wd, u16 ht) {
    (void)left, (void)top, (void)wd, (void)ht;
    PREBURST_GX_STUB();
}
void GXSetVtxAttrFmt(GXVtxFmt vtxfmt, GXAttr attr, GXCompCnt cnt, GXCompType type, u8 frac) {
    (void)vtxfmt, (void)attr, (void)cnt, (void)type, (void)frac;
    PREBURST_GX_STUB();
}
void GXSetVtxDesc(GXAttr attr, GXAttrType type) {
    (void)attr, (void)type;
    PREBURST_GX_STUB();
}
void GXSetZCompLoc(GXBool before_tex) {
    PREBURST_GX_STUB();
    preburst_gx_census_early_depth(before_tex, PREBURST_GX_CALLER);
}
void GXSetZMode(GXBool compare_enable, GXCompare func, GXBool update_enable) {
    PREBURST_GX_STUB();
    preburst_gx_census_depth(compare_enable, func, update_enable, PREBURST_GX_CALLER);
}
