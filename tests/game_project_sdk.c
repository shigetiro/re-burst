// SPDX-License-Identifier: GPL-3.0-or-later
/* The SDK's own GXTransform.c, the decompilation's (decomp/libs/dolphin/src/gx, read and never changed), compiled as
   the oracle of the draws' projection (seam/screen.c, preburst_draw_project; tests/game_view.cpp,
   preburst_view_project_sdk): GXSetProjection and GXSetViewport, read back by GXGetProjectionv and GXGetViewportv, and
   GXProject, as the game's project_world_to_screen calls them. Its functions are renamed preburst_sdk_project_*, its GX
   state (gx) and the write-gather pipe it writes the hardware's registers through are this file's, and the pipe's
   writes go to one slot nobody reads. Its three matrix writers are the console's paired-single assembly, which the
   build includes as empty files (the oracle's orig_asm, CMakeLists.txt) and the test never reaches. Only the test
   links this file; no name it defines or references is GX's. */
#define GXWGFifo (*preburst_sdk_project_pipe())
#define gx preburst_sdk_project_gx
#define __GXinBegin preburst_sdk_project_in_begin
#define __GXSetRange preburst_sdk_project_set_range
#define __GXSetMatrixIndex preburst_sdk_project_set_matrix_index
#define GXProject preburst_sdk_project_GXProject
#define GXSetProjection preburst_sdk_project_GXSetProjection
#define GXGetProjectionv preburst_sdk_project_GXGetProjectionv
#define GXLoadPosMtxImm preburst_sdk_project_GXLoadPosMtxImm
#define GXLoadNrmMtxImm preburst_sdk_project_GXLoadNrmMtxImm
#define GXSetCurrentMtx preburst_sdk_project_GXSetCurrentMtx
#define GXLoadTexMtxImm preburst_sdk_project_GXLoadTexMtxImm
#define GXSetViewportJitter preburst_sdk_project_GXSetViewportJitter
#define GXSetViewport preburst_sdk_project_GXSetViewport
#define GXGetViewportv preburst_sdk_project_GXGetViewportv
#define GXSetScissor preburst_sdk_project_GXSetScissor
#define GXSetScissorBoxOffset preburst_sdk_project_GXSetScissorBoxOffset
#define GXSetClipMode preburst_sdk_project_GXSetClipMode
// The matrix writers' `static asm` is CodeWarrior's assembly function: here a plain one, its body the empty include.
#define asm
#pragma GCC diagnostic ignored "-Wunused-parameter"

#include "gx/GXTransform.c"

#undef asm

#include <stdint.h>

static struct __GXData_struct sdk_data;
struct __GXData_struct* preburst_sdk_project_gx = &sdk_data;

// The fog's range, which GXSetViewport sets again when it is on; the test leaves it off.
void preburst_sdk_project_set_range(f32 nearz, f32 fgSideX) { (void)nearz, (void)fgSideX; }

// The pipe: one slot, which the SDK's writes go to and nothing reads.
volatile PPCWGPipe* preburst_sdk_project_pipe(void) {
    static PPCWGPipe slot;
    return &slot;
}

// The point `point` through the model-view `mtx`, as project_world_to_screen (decomp/middleware/ginja/src/
// MatrixVector.c) projects it after the game set the projection `projection` of its type (orthographic nonzero:
// GX_ORTHOGRAPHIC) and the viewport `vp`: GXGetProjectionv's and GXGetViewportv's values given to GXProject. out[0]
// and out[1] are what the game keeps, out[2] the depth it drops.
void preburst_sdk_project_point(const float projection[4][4], int orthographic, const float vp[6],
                                const float mtx[3][4], const float point[3], float out[3]) {
    f32 p[4][4];
    f32 m[3][4];
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            p[r][c] = projection[r][c];
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++)
            m[r][c] = mtx[r][c];
    GXSetProjection(p, orthographic ? GX_ORTHOGRAPHIC : GX_PERSPECTIVE);
    GXSetViewport(vp[0], vp[1], vp[2], vp[3], vp[4], vp[5]);
    f32 proj[7];
    f32 view[6];
    GXGetProjectionv(proj);
    GXGetViewportv(view);
    GXProject(point[0], point[1], point[2], m, proj, view, &out[0], &out[1], &out[2]);
}
