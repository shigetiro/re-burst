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
// - The light objects are the lights' seam (step 17f): GXInitLight* compute and keep their values in the object as the
//   SDK does, and GXLoadLightObjImm hands them to the draws in its slot (preburst_gx_light_slot). The channels' ambient
//   and material colors and the fog, which GXSetFog, GXInitFogAdjTable and GXSetFogRangeAdj compute as the SDK does,
//   are kept as GX's registers keep them, for the draws (preburst_gx_channel_colors, preburst_gx_fog_state).
//
// The file goes with the last call to GX in the game's code.
#include <dolphin/gx.h>
#include <libc/math.h>

#include <sonar/log.h>

#include <string.h>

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
// GXInit's lights, channels and fog (The lights, the channels' colors and the fog, below).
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
    // The SDK's GXInit sets the copy clear to a dark gray and the far depth, and the lights, channels and fog.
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

static int32_t tev_stages = 1; // GXSetNumTevStages' count (preburst_gx_tev_stages)

int32_t preburst_gx_tev_stages(void) { return tev_stages; }

void preburst_gx_set_tev_stages(int32_t count) { tev_stages = count; }

void GXSetProjection(f32 m[4][4], GXProjectionType type) {
    PREBURST_GX_STUB();
    preburst_gx_census_projection((const float (*)[4])m, type == GX_ORTHOGRAPHIC, PREBURST_GX_CALLER);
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

static void set_viewport(f32 left, f32 top, f32 wd, f32 ht, f32 nearz, f32 farz, u32 field, const void* caller) {
    // The lower field's half line, which the SDK keeps.
    if (field == 0)
        top -= 0.5f;
    state.viewport[0] = left;
    state.viewport[1] = top;
    state.viewport[2] = wd;
    state.viewport[3] = ht;
    state.viewport[4] = nearz;
    state.viewport[5] = farz;
    preburst_gx_census_viewport(state.viewport, caller);
}

void GXSetViewportJitter(f32 left, f32 top, f32 wd, f32 ht, f32 nearz, f32 farz, u32 field) {
    PREBURST_GX_STUB();
    set_viewport(left, top, wd, ht, nearz, farz, field, PREBURST_GX_CALLER);
}

void GXSetViewport(f32 left, f32 top, f32 wd, f32 ht, f32 nearz, f32 farz) {
    PREBURST_GX_STUB();
    set_viewport(left, top, wd, ht, nearz, farz, 1, PREBURST_GX_CALLER);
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

// --- The lights, the channels' colors and the fog (step 17f) ------------------------------------------------------

// The SDK's light object (GXLight.c), in GXLightObj's 64 bytes, which GXInitLight* write and GXLoadLightObjImm loads.
typedef struct {
    u32 reserved[3];
    u32 color; // red in the top byte
    f32 a[3];  // the angle attenuation
    f32 k[3];  // the distance attenuation
    f32 lpos[3];
    f32 ldir[3];
} light_object;
_Static_assert(sizeof(light_object) == sizeof(GXLightObj), "the SDK's light object fills GXLightObj");

// The values GXLoadLightObjImm loaded into GX's 8 slots, the channels' colors and the fog (preburst_gx_light_slot,
// preburst_gx_channel_colors and preburst_gx_fog_state). The game's thread.
static struct {
    preburst_gx_light slots[8];
    uint64_t changed_at[8]; // drawn() when the slot last changed, or at the frame's end after it
    uint32_t values[8];     // the slot's values drawn with in this frame, but for its current one
    u32 ambient[2];         // the channels' ambient and material registers: red in the top byte
    u32 material[2];
    preburst_gx_fog fog;
    uint64_t lights_drawn; // preburst_gx_lights_drawn's calls
    preburst_gx_light_counts counts;
} lighting = {.material = {0xFFFFFFFFu, 0xFFFFFFFFu}}; // GXInit's white; GXInit sets the rest (lighting_init)

// The draws that took GX's lights so far, for held and between: GX's and the kits'.
static uint64_t drawn(void) { return __atomic_load_n(&draws, __ATOMIC_RELAXED) + lighting.lights_drawn; }

static light_object light_read(const GXLightObj* lt_obj) {
    light_object obj;
    memcpy(&obj, lt_obj, sizeof obj);
    return obj;
}

static void light_write(GXLightObj* lt_obj, const light_object* obj) {
    memcpy(lt_obj, obj, sizeof *obj);
    lighting.counts.inits++;
}

void GXInitLightAttnK(GXLightObj* lt_obj, f32 k0, f32 k1, f32 k2) {
    light_object obj = light_read(lt_obj);
    obj.k[0] = k0;
    obj.k[1] = k1;
    obj.k[2] = k2;
    light_write(lt_obj, &obj);
}

void GXInitLightSpot(GXLightObj* lt_obj, f32 cutoff, GXSpotFn spot_func) {
    if (cutoff <= 0.0f || cutoff > 90.0f)
        spot_func = GX_SP_OFF;
    const f32 r = (3.1415927f * cutoff) / 180.0f;
    const f32 cr = cosf(r);
    f32 a0;
    f32 a1;
    f32 a2;
    f32 d;
    switch (spot_func) {
    case GX_SP_FLAT:
        a0 = -1000.0f * cr;
        a1 = 1000.0f;
        a2 = 0.0f;
        break;
    case GX_SP_COS:
        a0 = -cr / (1.0f - cr);
        a1 = 1.0f / (1.0f - cr);
        a2 = 0.0f;
        break;
    case GX_SP_COS2:
        a0 = 0.0f;
        a1 = -cr / (1.0f - cr);
        a2 = 1.0f / (1.0f - cr);
        break;
    case GX_SP_SHARP:
        d = (1.0f - cr) * (1.0f - cr);
        a0 = (cr * (cr - 2.0f)) / d;
        a1 = 2.0f / d;
        a2 = -1.0f / d;
        break;
    case GX_SP_RING1:
        d = (1.0f - cr) * (1.0f - cr);
        a0 = (-4.0f * cr) / d;
        a1 = (4.0f * (1.0f + cr)) / d;
        a2 = -4.0f / d;
        break;
    case GX_SP_RING2:
        d = (1.0f - cr) * (1.0f - cr);
        a0 = 1.0f - ((2.0f * cr * cr) / d);
        a1 = (4.0f * cr) / d;
        a2 = -2.0f / d;
        break;
    case GX_SP_OFF:
    default:
        a0 = 1.0f;
        a1 = 0.0f;
        a2 = 0.0f;
        break;
    }
    light_object obj = light_read(lt_obj);
    obj.a[0] = a0;
    obj.a[1] = a1;
    obj.a[2] = a2;
    light_write(lt_obj, &obj);
}

void GXInitLightDistAttn(GXLightObj* lt_obj, f32 ref_distance, f32 ref_brightness, GXDistAttnFn dist_func) {
    if (ref_distance < 0.0f)
        dist_func = GX_DA_OFF;
    if (ref_brightness <= 0.0f || ref_brightness >= 1.0f)
        dist_func = GX_DA_OFF;
    f32 k0;
    f32 k1;
    f32 k2;
    switch (dist_func) {
    case GX_DA_GENTLE:
        k0 = 1.0f;
        k1 = (1.0f - ref_brightness) / (ref_brightness * ref_distance);
        k2 = 0.0f;
        break;
    case GX_DA_MEDIUM:
        k0 = 1.0f;
        k1 = (0.5f * (1.0f - ref_brightness)) / (ref_brightness * ref_distance);
        k2 = (0.5f * (1.0f - ref_brightness)) / (ref_brightness * ref_distance * ref_distance);
        break;
    case GX_DA_STEEP:
        k0 = 1.0f;
        k1 = 0.0f;
        k2 = (1.0f - ref_brightness) / (ref_brightness * ref_distance * ref_distance);
        break;
    case GX_DA_OFF:
    default:
        k0 = 1.0f;
        k1 = 0.0f;
        k2 = 0.0f;
        break;
    }
    GXInitLightAttnK(lt_obj, k0, k1, k2);
}

void GXInitLightPos(GXLightObj* lt_obj, f32 x, f32 y, f32 z) {
    light_object obj = light_read(lt_obj);
    obj.lpos[0] = x;
    obj.lpos[1] = y;
    obj.lpos[2] = z;
    light_write(lt_obj, &obj);
}

void GXInitLightDir(GXLightObj* lt_obj, f32 nx, f32 ny, f32 nz) {
    light_object obj = light_read(lt_obj);
    obj.ldir[0] = -nx;
    obj.ldir[1] = -ny;
    obj.ldir[2] = -nz;
    light_write(lt_obj, &obj);
}

void GXInitLightColor(GXLightObj* lt_obj, GXColor color) {
    light_object obj = light_read(lt_obj);
    obj.color = ((u32)color.r << 24) | ((u32)color.g << 16) | ((u32)color.b << 8) | color.a;
    light_write(lt_obj, &obj);
}

void GXLoadLightObjImm(GXLightObj* lt_obj, GXLightID light) {
    lighting.counts.loads++;
    // The SDK's slot for each of GX_LIGHT0 to 7, and slot 0 for any other value.
    u32 slot = 0;
    for (u32 i = 0; i < 8; i++) {
        if (light == (GXLightID)(1u << i))
            slot = i;
    }
    const light_object obj = light_read(lt_obj);
    preburst_gx_light value;
    memset(&value, 0, sizeof value);
    value.color[0] = (uint8_t)(obj.color >> 24);
    value.color[1] = (uint8_t)(obj.color >> 16);
    value.color[2] = (uint8_t)(obj.color >> 8);
    value.color[3] = (uint8_t)obj.color;
    memcpy(value.angle_attenuation, obj.a, sizeof obj.a);
    memcpy(value.distance_attenuation, obj.k, sizeof obj.k);
    memcpy(value.position, obj.lpos, sizeof obj.lpos);
    memcpy(value.direction, obj.ldir, sizeof obj.ldir);
    preburst_gx_light* current = &lighting.slots[slot];
    value.changes = current->changes;
    if (current->changes != 0 && memcmp(&value, current, sizeof value) == 0)
        return;
    // The value before it counts toward the frame when a draw took it.
    const uint64_t now = drawn();
    if (current->changes != 0 && now > lighting.changed_at[slot])
        lighting.values[slot]++;
    lighting.changed_at[slot] = now;
    value.changes = current->changes + 1;
    *current = value;
    lighting.counts.changed++;
}

const preburst_gx_light* preburst_gx_light_slot(uint32_t slot) { return slot < 8 ? &lighting.slots[slot] : NULL; }

void preburst_gx_lights_drawn(void) { lighting.lights_drawn++; }

void preburst_gx_frame_end(void) {
    preburst_gx_census_frame_end();
    const uint64_t now = drawn();
    for (u32 i = 0; i < 8; i++) {
        uint32_t values = lighting.values[i];
        if (lighting.slots[i].changes != 0 && now > lighting.changed_at[i])
            values++;
        if (values == 1)
            lighting.counts.held++;
        else if (values > 1) {
            lighting.counts.between++;
            lighting.counts.values += values;
        }
        lighting.values[i] = 0;
        lighting.changed_at[i] = now;
    }
}

void preburst_gx_light_get_counts(preburst_gx_light_counts* out) { *out = lighting.counts; }

// A channel's color register after GXSetChanAmbColor's or GXSetChanMatColor's write of `color` to `chan`: COLOR0 and
// COLOR1 set red, green and blue and keep the alpha, ALPHA0 and ALPHA1 set the alpha alone, and COLOR0A0 and COLOR1A1
// set all four. Any other channel changes nothing.
static void channel_color(u32 registers[2], GXChannelID chan, GXColor color) {
    const u32 rgb = ((u32)color.r << 24) | ((u32)color.g << 16) | ((u32)color.b << 8);
    switch (chan) {
    case GX_COLOR0:
    case GX_COLOR1: registers[chan - GX_COLOR0] = rgb | (registers[chan - GX_COLOR0] & 0xFF); break;
    case GX_ALPHA0:
    case GX_ALPHA1: registers[chan - GX_ALPHA0] = (registers[chan - GX_ALPHA0] & ~0xFFu) | color.a; break;
    case GX_COLOR0A0:
    case GX_COLOR1A1: registers[chan - GX_COLOR0A0] = rgb | color.a; break;
    default: break;
    }
}

void GXSetChanAmbColor(GXChannelID chan, GXColor amb_color) {
    lighting.counts.colors++;
    channel_color(lighting.ambient, chan, amb_color);
}

void GXSetChanMatColor(GXChannelID chan, GXColor mat_color) {
    lighting.counts.colors++;
    channel_color(lighting.material, chan, mat_color);
}

void preburst_gx_channel_colors(uint8_t ambient[2][4], uint8_t material[2][4]) {
    for (u32 c = 0; c < 2; c++) {
        for (u32 i = 0; i < 4; i++) {
            if (ambient != NULL)
                ambient[c][i] = (uint8_t)(lighting.ambient[c] >> (24 - 8 * i));
            if (material != NULL)
                material[c][i] = (uint8_t)(lighting.material[c] >> (24 - 8 * i));
        }
    }
}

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

// GXInit's lights, channels and fog: no light loaded, black ambient and white material colors, no fog and no range
// adjustment. Nothing is counted.
static void lighting_init(void) {
    memset(lighting.slots, 0, sizeof lighting.slots);
    memset(lighting.values, 0, sizeof lighting.values);
    lighting.ambient[0] = lighting.ambient[1] = 0;
    lighting.material[0] = lighting.material[1] = 0xFFFFFFFFu;
    const preburst_gx_light_counts counts = lighting.counts;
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
void GXInvalidateTexAll(void) { PREBURST_GX_STUB(); }
void GXInvalidateVtxCache(void) { PREBURST_GX_STUB(); }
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
// The count is kept (preburst_gx_tev_stages): the game's 3D strips leave a draw of two stages on the stubs
// (seam/strip.cpp).
void GXSetNumTevStages(u8 nStages) {
    PREBURST_GX_STUB();
    tev_stages = nStages;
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
