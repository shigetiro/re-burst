// SPDX-License-Identifier: GPL-3.0-or-later
/* The SDK's own GXTexture.c, the decompilation's (decomp/libs/dolphin/src/gx, read and never changed), compiled as an
   oracle of the video seam (seam/video.c; tests/game_frame.cpp, preburst_frame_sdk): GXGetTexBufferSize. Its functions
   and data are renamed preburst_sdk_texture_*, its GX state (gx) and the write-gather pipe it writes the hardware's
   registers through are this file's, and the pipe's writes go to one slot nobody reads. Only the test links this file;
   no name it defines or references is GX's. */
#define GXWGFifo (*preburst_sdk_texture_pipe())
#define gx preburst_sdk_texture_gx
#define __GXFlushTextureState preburst_sdk_texture_flush_texture_state
#define GXGetTexBufferSize preburst_sdk_texture_GXGetTexBufferSize
#define __GetImageTileCount preburst_sdk_texture_GetImageTileCount
#define GXInitTexObj preburst_sdk_texture_GXInitTexObj
#define GXInitTexObjCI preburst_sdk_texture_GXInitTexObjCI
#define GXInitTexObjLOD preburst_sdk_texture_GXInitTexObjLOD
#define GXGetTexObjFmt preburst_sdk_texture_GXGetTexObjFmt
#define GXLoadTexObjPreLoaded preburst_sdk_texture_GXLoadTexObjPreLoaded
#define GXLoadTexObj preburst_sdk_texture_GXLoadTexObj
#define GXInitTlutObj preburst_sdk_texture_GXInitTlutObj
#define GXLoadTlut preburst_sdk_texture_GXLoadTlut
#define GXInitTexCacheRegion preburst_sdk_texture_GXInitTexCacheRegion
#define GXInitTlutRegion preburst_sdk_texture_GXInitTlutRegion
#define GXInvalidateTexAll preburst_sdk_texture_GXInvalidateTexAll
#define GXSetTexRegionCallback preburst_sdk_texture_GXSetTexRegionCallback
#define GXSetTlutRegionCallback preburst_sdk_texture_GXSetTlutRegionCallback
#define __GXSetSUTexRegs preburst_sdk_texture_GXSetSUTexRegs
#define __GXSetTmemConfig preburst_sdk_texture_GXSetTmemConfig
#define GXTexMode0Ids preburst_sdk_texture_GXTexMode0Ids
#define GXTexMode1Ids preburst_sdk_texture_GXTexMode1Ids
#define GXTexImage0Ids preburst_sdk_texture_GXTexImage0Ids
#define GXTexImage1Ids preburst_sdk_texture_GXTexImage1Ids
#define GXTexImage2Ids preburst_sdk_texture_GXTexImage2Ids
#define GXTexImage3Ids preburst_sdk_texture_GXTexImage3Ids
#define GXTexTlutIds preburst_sdk_texture_GXTexTlutIds
#define GX2HWFiltConv preburst_sdk_texture_filter_conv
// GXGetTexBufferSize takes a mipmapped size's power of 2 with the compiler's count of leading zeros, for its asserts
// alone. sonarlib's (sonar/legacy/compiler.h) counts 32 for 0, whose shift by -1 C leaves undefined where the console's
// gives 0: 31 here, so that the oracle's arithmetic is defined for a size of 0 too. Nothing reads the power.
#undef __cntlzw
#define __cntlzw(x) ((x) == 0 ? 31 : __builtin_clz((unsigned)(x)))

// GXInitTexObj and GXInitTlutObj, which the test never calls, write an image's address as the console's 32 bits, and
// the SDK's private header keeps a callback whose index is the console's unsigned long, 32 bits there as u32 is.
#pragma GCC diagnostic ignored "-Wpointer-to-int-cast"
#pragma GCC diagnostic ignored "-Wincompatible-pointer-types"

#include "gx/GXTexture.c"

#include <stdint.h>

static struct __GXData_struct sdk_data;
struct __GXData_struct* preburst_sdk_texture_gx = &sdk_data;

void preburst_sdk_texture_flush_texture_state(void) {}

// The pipe: one slot, which the SDK's writes go to and nothing reads.
volatile PPCWGPipe* preburst_sdk_texture_pipe(void) {
    static PPCWGPipe slot;
    return &slot;
}

// GXGetTexBufferSize's size.
uint32_t preburst_sdk_texture_buffer_size(uint16_t width, uint16_t height, uint32_t format, uint8_t mipmap,
                                          uint8_t max_lod) {
    return GXGetTexBufferSize(width, height, format, mipmap, max_lod);
}
