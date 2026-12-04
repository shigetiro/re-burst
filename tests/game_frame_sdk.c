// SPDX-License-Identifier: GPL-3.0-or-later
/* The SDK's own GXFrameBuf.c, the decompilation's (decomp/libs/dolphin/src/gx, read and never changed), compiled as an
   oracle of the video seam (seam/video.c; tests/game_frame.cpp, preburst_frame_sdk): the render modes,
   GXAdjustForOverscan and GXSetCopyClear's registers. Its functions and data are renamed preburst_sdk_frame_*, its GX
   state (gx) is this file's, and the write-gather pipe it writes the hardware's registers through gives successive
   slots of a queue the test reads back, so the values the hardware would read are the test's to compare. GXTexture.c,
   whose private header is the same and declares again what this one does, is tests/game_texture_sdk.c's. Only the test
   links this file; no name it defines or references is GX's. */
#define GXWGFifo (*preburst_sdk_frame_pipe())
#define gx preburst_sdk_frame_gx
#define __GetImageTileCount preburst_sdk_frame_GetImageTileCount
#define __GXinBegin preburst_sdk_frame_in_begin
#define __GXFlushTextureState preburst_sdk_frame_flush_texture_state
// GXFrameBuf.c's.
#define GXNtsc480IntDf preburst_sdk_frame_GXNtsc480IntDf
#define GXNtsc480Int preburst_sdk_frame_GXNtsc480Int
#define GXNtsc480Prog preburst_sdk_frame_GXNtsc480Prog
#define GXMpal480IntDf preburst_sdk_frame_GXMpal480IntDf
#define GXPal528IntDf preburst_sdk_frame_GXPal528IntDf
#define GXEurgb60Hz480IntDf preburst_sdk_frame_GXEurgb60Hz480IntDf
#define GXAdjustForOverscan preburst_sdk_frame_GXAdjustForOverscan
#define GXSetDispCopySrc preburst_sdk_frame_GXSetDispCopySrc
#define GXSetTexCopySrc preburst_sdk_frame_GXSetTexCopySrc
#define GXSetDispCopyDst preburst_sdk_frame_GXSetDispCopyDst
#define GXSetTexCopyDst preburst_sdk_frame_GXSetTexCopyDst
#define GXSetDispCopyFrame2Field preburst_sdk_frame_GXSetDispCopyFrame2Field
#define GXSetCopyClamp preburst_sdk_frame_GXSetCopyClamp
#define GXGetYScaleFactor preburst_sdk_frame_GXGetYScaleFactor
#define GXSetDispCopyYScale preburst_sdk_frame_GXSetDispCopyYScale
#define GXSetCopyClear preburst_sdk_frame_GXSetCopyClear
#define GXSetCopyFilter preburst_sdk_frame_GXSetCopyFilter
#define GXSetDispCopyGamma preburst_sdk_frame_GXSetDispCopyGamma
#define GXCopyDisp preburst_sdk_frame_GXCopyDisp
#define GXCopyTex preburst_sdk_frame_GXCopyTex
#define GXClearBoundingBox preburst_sdk_frame_GXClearBoundingBox
// GXCopyDisp and GXCopyTex, which the test never calls, write the copy's address as the console's 32 bits.
#pragma GCC diagnostic ignored "-Wpointer-to-int-cast"

#include "gx/GXFrameBuf.c"

#include <stdint.h>
#include <string.h>

static struct __GXData_struct sdk_data;
struct __GXData_struct* preburst_sdk_frame_gx = &sdk_data;

void preburst_sdk_frame_flush_texture_state(void) {}

// GXSetTexCopyDst's tile count, GXTexture.c's, which the test never reaches: tests/game_texture_sdk.c has that file.
void preburst_sdk_frame_GetImageTileCount(GXTexFmt fmt, u16 wd, u16 ht, u32* rowTiles, u32* colTiles, u32* cmpTiles) {
    (void)fmt, (void)wd, (void)ht;
    *rowTiles = *colTiles = *cmpTiles = 0;
}

enum { queue_max = 32 };
static PPCWGPipe queue[queue_max];
static uint32_t queue_writes;

// The pipe's next slot, zeroed: the SDK writes each value through it as GXWGFifo's.
volatile PPCWGPipe* preburst_sdk_frame_pipe(void) {
    static PPCWGPipe spare;
    PPCWGPipe* slot = queue_writes < queue_max ? &queue[queue_writes] : &spare;
    queue_writes++;
    memset(slot, 0, sizeof *slot);
    return slot;
}

// The BP registers written since the last call, each as GX_WRITE_RAS_REG wrote it, a command byte 0x61 and the
// register's 32 bits. Returns how many there were, or -1 for a write in another form.
static int take(uint32_t* registers, uint32_t max) {
    const uint32_t n = queue_writes;
    queue_writes = 0;
    if (n % 2 != 0 || n > queue_max)
        return -1;
    for (uint32_t i = 0; i < n; i += 2) {
        if (queue[i].u8 != 0x61)
            return -1;
        if (i / 2 < max)
            registers[i / 2] = queue[i + 1].u32;
    }
    return (int)(n / 2);
}

// The SDK's render mode `id`, in the order of the seam's ids (PREBURST_RENDER_MODE_*), or NULL past the last.
const void* preburst_sdk_frame_mode(uint32_t id) {
    static const GXRenderModeObj* const modes[] = {&GXNtsc480IntDf, &GXNtsc480Int,  &GXNtsc480Prog,
                                                   &GXMpal480IntDf, &GXPal528IntDf, &GXEurgb60Hz480IntDf};
    return id < sizeof modes / sizeof modes[0] ? modes[id] : NULL;
}

// GXAdjustForOverscan's mode, of `in` into `out`, which may be the same.
void preburst_sdk_frame_adjust(void* in, void* out, uint16_t hor, uint16_t ver) {
    GXAdjustForOverscan((GXRenderModeObj*)in, (GXRenderModeObj*)out, hor, ver);
}

// GXSetCopyClear's writes: the color's two (BP 0x4F, 0x50), then the depth's (0x51).
int preburst_sdk_frame_copy_clear(uint8_t r, uint8_t g, uint8_t b, uint8_t a, uint32_t depth, uint32_t registers[3]) {
    GXColor color = {r, g, b, a};
    queue_writes = 0;
    GXSetCopyClear(color, depth);
    return take(registers, 3);
}
