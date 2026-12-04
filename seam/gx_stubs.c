// SPDX-License-Identifier: GPL-3.0-or-later
// GX's functions and render modes that the game's units call, as stubs until steps 15 and 17 move each file that calls
// GX to a seam on sonarlib's kits. pre:burst never links a GX front end.
//
// - A function that draws, loads or sets state does nothing, and its first call logs once, in the module "preburst.gx".
// - GXSetCopyClear hands the copy's clear to the video seam (seam/video.c), which the frame's seam clears each frame
//   to.
// - GXBegin's and GXCallDisplayList's calls are counted for the scene's view (seam/view.c), which opens a view at the
//   first 3D draw after the view's state changed.
// - GXNtsc480Int, the one render mode a unit still reads, holds the SDK's values.
// - The lights, the channels' colors and the fog are the lights' seam's (seam/lights.c), which the game's light and fog
//   functions call with no GX.
//
// The file goes with the last call to GX in the game's code.
#include <dolphin/gx.h>

#include <sonar/log.h>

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

// GXBegin's and GXCallDisplayList's calls (preburst_gx_draws), relaxed: any thread may draw.
static uint64_t draws;
// The stub's caller, for the census of GX's state (preburst_gx_census_*).
#define PREBURST_GX_CALLER __builtin_return_address(0)

// --- The render mode ----------------------------------------------------------------------------------------------

// GXNtsc480Int, which the movie's unit names in its data (MovieFramePack.cpp's movie_framebuffer_video_mode).
#define PREBURST_GX_SAMPLES                                                                                            \
    {{6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}}
// clang-format off: the mode's fields as GXFrameBuf.c lists them.
GXRenderModeObj GXNtsc480Int = {VI_TVMODE_NTSC_INT, 640, 480, 480, 40, 0, 640, 480, VI_XFBMODE_DF, 0, 0,
                                PREBURST_GX_SAMPLES, {0, 0, 21, 22, 21, 0, 0}};
// clang-format on

// --- State the seams read -----------------------------------------------------------------------------------------

// The units that still set the copy's clear hand it to the video seam (seam/video.c).
void GXSetCopyClear(GXColor clear_clr, u32 clear_z) {
    preburst_copy_clear_set(clear_clr.r, clear_clr.g, clear_clr.b, clear_clr.a, clear_z);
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

// The frame ends (seam/frame.c).
void preburst_gx_frame_end(void) { preburst_gx_census_frame_end(); }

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
void GXCopyTex(void* dest, GXBool clear) {
    (void)dest, (void)clear;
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
void GXSetCullMode(GXCullMode mode) {
    PREBURST_GX_STUB();
    preburst_gx_census_cull(mode, PREBURST_GX_CALLER);
}
void GXSetCurrentMtx(u32 id) {
    PREBURST_GX_STUB();
    preburst_gx_census_current(id, PREBURST_GX_CALLER);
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
