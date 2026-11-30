// SPDX-License-Identifier: GPL-3.0-or-later
// GX's functions and render modes that the game's units call, as stubs until steps 15 and 17 move each file that calls
// GX to a seam on sonarlib's kits. pre:burst never links a GX front end.
//
// - A function that draws, loads or sets state does nothing, and its first call logs once, in the module "preburst.gx".
// - A getter gives back what its setter stored, as the SDK keeps it.
// - The copy clear is kept for the frame's seam (seam/frame.c), which clears each frame to it.
// - GXBegin's and GXCallDisplayList's calls are counted for the scene's view (seam/view.c), which opens a view at the
//   first 3D draw after the view's state changed.
// - Arithmetic the game's sizes and positions read (GXGetTexBufferSize, GXGetYScaleFactor, GXAdjustForOverscan,
//   GXProject) is computed as the SDK computes it, written from its behavior, in the order of its operations.
// - The render modes hold the SDK's values, which sonarlib's VIConfigure reads.
//
// The file goes with the last call to GX in the game's code.
#include <dolphin/gx.h>

#include <sonar/log.h>

#include "preburst_seam.h"

// MatrixVector.cpp's declarations: the SDK's headers lack them.
void GXGetViewportv(f32* vp);
void GXProject(f32 x, f32 y, f32 z, f32 mtx[3][4], f32* pm, f32* vp, f32* sx, f32* sy, f32* sz);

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
    f32 projection[7]; // GXGetProjectionv's order: the type, then the six values the SDK keeps
    f32 viewport[6];   // left, top, width, height, near, far
    u32 copy_height;   // GXSetDispCopySrc's height as the register keeps it: (height - 1) & 0x3FF
    GXTlutRegionCallback tlut_region;
    GXColor copy_clear; // GXSetCopyClear's color and depth, which the frame's seam clears to (preburst_gx_copy_clear)
    u32 copy_clear_z;
    GXFifoObj fifo;
} state = {.copy_clear = {64, 64, 64, 255}, .copy_clear_z = 0xFFFFFF}; // GXInit's copy clear
// GXBegin's and GXCallDisplayList's calls (preburst_gx_draws), relaxed: any thread may draw.
static uint64_t draws;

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

void GXProject(f32 x, f32 y, f32 z, f32 mtx[3][4], f32* pm, f32* vp, f32* sx, f32* sy, f32* sz) {
    const f32 ex = mtx[0][3] + (mtx[0][2] * z + (mtx[0][0] * x + mtx[0][1] * y));
    const f32 ey = mtx[1][3] + (mtx[1][2] * z + (mtx[1][0] * x + mtx[1][1] * y));
    const f32 ez = mtx[2][3] + (mtx[2][2] * z + (mtx[2][0] * x + mtx[2][1] * y));
    f32 xc;
    f32 yc;
    f32 wc;
    if (pm[0] == 0.0f) { // GX_PERSPECTIVE
        xc = ex * pm[1] + ez * pm[2];
        yc = ey * pm[3] + ez * pm[4];
        wc = 1.0f / -ez;
    } else {
        xc = pm[2] + ex * pm[1];
        yc = pm[4] + ey * pm[3];
        wc = 1.0f;
    }
    const f32 zc = pm[6] + ez * pm[5];
    *sx = vp[2] / 2.0f + (vp[0] + wc * (xc * vp[2] / 2.0f));
    *sy = vp[3] / 2.0f + (vp[1] + wc * (-yc * vp[3] / 2.0f));
    *sz = vp[5] + wc * (zc * (vp[5] - vp[4]));
}

// --- State the getters read ---------------------------------------------------------------------------------------

GXFifoObj* GXInit(void* base, u32 size) {
    (void)base;
    (void)size;
    PREBURST_GX_STUB();
    // The SDK's GXInit sets the copy clear to a dark gray and the far depth.
    GXSetCopyClear((GXColor){64, 64, 64, 255}, 0xFFFFFF);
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

void GXSetProjection(f32 m[4][4], GXProjectionType type) {
    PREBURST_GX_STUB();
    state.projection[0] = (f32)type;
    state.projection[1] = m[0][0];
    state.projection[2] = type == GX_ORTHOGRAPHIC ? m[0][3] : m[0][2];
    state.projection[3] = m[1][1];
    state.projection[4] = type == GX_ORTHOGRAPHIC ? m[1][3] : m[1][2];
    state.projection[5] = m[2][2];
    state.projection[6] = m[2][3];
}

void GXGetProjectionv(f32* p) {
    for (int i = 0; i < 7; i++)
        p[i] = state.projection[i];
}

void GXSetViewportJitter(f32 left, f32 top, f32 wd, f32 ht, f32 nearz, f32 farz, u32 field) {
    PREBURST_GX_STUB();
    // The lower field's half line, which the SDK keeps.
    if (field == 0)
        top -= 0.5f;
    state.viewport[0] = left;
    state.viewport[1] = top;
    state.viewport[2] = wd;
    state.viewport[3] = ht;
    state.viewport[4] = nearz;
    state.viewport[5] = farz;
}

void GXSetViewport(f32 left, f32 top, f32 wd, f32 ht, f32 nearz, f32 farz) {
    GXSetViewportJitter(left, top, wd, ht, nearz, farz, 1);
}

void GXGetViewportv(f32* vp) {
    for (int i = 0; i < 6; i++)
        vp[i] = state.viewport[i];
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
void GXInitFogAdjTable(GXFogAdjTable* table, u16 width, f32 projmtx[4][4]) {
    (void)table, (void)width, (void)projmtx;
    PREBURST_GX_STUB();
}
void GXInitLightAttnK(GXLightObj* lt_obj, f32 k0, f32 k1, f32 k2) {
    (void)lt_obj, (void)k0, (void)k1, (void)k2;
    PREBURST_GX_STUB();
}
void GXInitLightColor(GXLightObj* lt_obj, GXColor color) {
    (void)lt_obj, (void)color;
    PREBURST_GX_STUB();
}
void GXInitLightDir(GXLightObj* lt_obj, f32 nx, f32 ny, f32 nz) {
    (void)lt_obj, (void)nx, (void)ny, (void)nz;
    PREBURST_GX_STUB();
}
void GXInitLightDistAttn(GXLightObj* lt_obj, f32 ref_distance, f32 ref_brightness, GXDistAttnFn dist_func) {
    (void)lt_obj, (void)ref_distance, (void)ref_brightness, (void)dist_func;
    PREBURST_GX_STUB();
}
void GXInitLightPos(GXLightObj* lt_obj, f32 x, f32 y, f32 z) {
    (void)lt_obj, (void)x, (void)y, (void)z;
    PREBURST_GX_STUB();
}
void GXInitLightSpot(GXLightObj* lt_obj, f32 cutoff, GXSpotFn spot_func) {
    (void)lt_obj, (void)cutoff, (void)spot_func;
    PREBURST_GX_STUB();
}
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
void GXInvalidateTexAll(void) { PREBURST_GX_STUB(); }
void GXInvalidateVtxCache(void) { PREBURST_GX_STUB(); }
void GXLoadLightObjImm(GXLightObj* lt_obj, GXLightID light) {
    (void)lt_obj, (void)light;
    PREBURST_GX_STUB();
}
void GXLoadNrmMtxImm(f32 mtx[3][4], u32 id) {
    (void)mtx, (void)id;
    PREBURST_GX_STUB();
}
void GXLoadPosMtxImm(f32 mtx[3][4], u32 id) {
    (void)mtx, (void)id;
    PREBURST_GX_STUB();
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
    (void)comp0, (void)ref0, (void)op, (void)comp1, (void)ref1;
    PREBURST_GX_STUB();
}
void GXSetArray(GXAttr attr, const void* data, u8 stride) {
    (void)attr, (void)data, (void)stride;
    PREBURST_GX_STUB();
}
void GXSetBlendMode(GXBlendMode type, GXBlendFactor src_factor, GXBlendFactor dst_factor, GXLogicOp op) {
    (void)type, (void)src_factor, (void)dst_factor, (void)op;
    PREBURST_GX_STUB();
}
void GXSetChanAmbColor(GXChannelID chan, GXColor amb_color) {
    (void)chan, (void)amb_color;
    PREBURST_GX_STUB();
}
void GXSetChanCtrl(GXChannelID chan, GXBool enable, GXColorSrc amb_src, GXColorSrc mat_src, u32 light_mask,
                   GXDiffuseFn diff_fn, GXAttnFn attn_fn) {
    (void)chan, (void)enable, (void)amb_src, (void)mat_src, (void)light_mask, (void)diff_fn, (void)attn_fn;
    PREBURST_GX_STUB();
}
void GXSetChanMatColor(GXChannelID chan, GXColor mat_color) {
    (void)chan, (void)mat_color;
    PREBURST_GX_STUB();
}
void GXSetColorUpdate(GXBool update_enable) {
    (void)update_enable;
    PREBURST_GX_STUB();
}
void GXSetCopyFilter(GXBool aa, const u8 sample_pattern[12][2], GXBool vf, const u8 vfilter[7]) {
    (void)aa, (void)sample_pattern, (void)vf, (void)vfilter;
    PREBURST_GX_STUB();
}
void GXSetCullMode(GXCullMode mode) {
    (void)mode;
    PREBURST_GX_STUB();
}
void GXSetCurrentMtx(u32 id) {
    (void)id;
    PREBURST_GX_STUB();
}
void GXSetDispCopyDst(u16 wd, u16 ht) {
    (void)wd, (void)ht;
    PREBURST_GX_STUB();
}
void GXSetFog(GXFogType type, f32 startz, f32 endz, f32 nearz, f32 farz, GXColor color) {
    (void)type, (void)startz, (void)endz, (void)nearz, (void)farz, (void)color;
    PREBURST_GX_STUB();
}
void GXSetFogRangeAdj(GXBool enable, u16 center, GXFogAdjTable* table) {
    (void)enable, (void)center, (void)table;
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
    (void)left, (void)top, (void)wd, (void)ht;
    PREBURST_GX_STUB();
}
void GXSetScissorBoxOffset(s32 x_off, s32 y_off) {
    (void)x_off, (void)y_off;
    PREBURST_GX_STUB();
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
    (void)before_tex;
    PREBURST_GX_STUB();
}
void GXSetZMode(GXBool compare_enable, GXCompare func, GXBool update_enable) {
    (void)compare_enable, (void)func, (void)update_enable;
    PREBURST_GX_STUB();
}
