// SPDX-License-Identifier: GPL-3.0-or-later
/* The SDK's own GXPixel.c, the decompilation's (decomp/libs/dolphin/src/gx, read and never changed), compiled as the
   oracle of the fog's seam (seam/lights.c; tests/game_lights.cpp, preburst_fog_sdk). Its functions are renamed
   preburst_sdk_fog_*, its GX state (gx) is this file's, and the write-gather pipe it writes the hardware's registers
   through gives successive slots of a queue the test reads back, so the values the hardware would read are the test's
   to compare. Only the test links this file; no name it defines or references is GX's. */
#define GXWGFifo (*preburst_sdk_fog_pipe())
#define gx preburst_sdk_fog_gx
#define __GXinBegin preburst_sdk_fog_in_begin
#define __GXFlushTextureState preburst_sdk_fog_flush_texture_state
#define GXSetFog preburst_sdk_fog_GXSetFog
#define GXInitFogAdjTable preburst_sdk_fog_GXInitFogAdjTable
#define GXSetFogRangeAdj preburst_sdk_fog_GXSetFogRangeAdj
#define GXSetBlendMode preburst_sdk_fog_GXSetBlendMode
#define GXSetColorUpdate preburst_sdk_fog_GXSetColorUpdate
#define GXSetAlphaUpdate preburst_sdk_fog_GXSetAlphaUpdate
#define GXSetZMode preburst_sdk_fog_GXSetZMode
#define GXSetZCompLoc preburst_sdk_fog_GXSetZCompLoc
#define GXSetPixelFmt preburst_sdk_fog_GXSetPixelFmt
#define GXSetDither preburst_sdk_fog_GXSetDither
#define GXSetDstAlpha preburst_sdk_fog_GXSetDstAlpha
#define GXSetFieldMask preburst_sdk_fog_GXSetFieldMask
#define GXSetFieldMode preburst_sdk_fog_GXSetFieldMode

#include "gx/GXPixel.c"

#include <stdint.h>
#include <string.h>

static struct __GXData_struct sdk_data;
struct __GXData_struct* preburst_sdk_fog_gx = &sdk_data;

void preburst_sdk_fog_flush_texture_state(void) {}

enum { queue_max = 32 };
static PPCWGPipe queue[queue_max];
static uint32_t queue_writes;

// The pipe's next slot, zeroed: the SDK writes each value through it as GXWGFifo's.
volatile PPCWGPipe* preburst_sdk_fog_pipe(void) {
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

// GXSetFog's writes: fog0 to fog3 (BP 0xEE to 0xF1), then the color's (0xF2).
int preburst_sdk_fog_set(uint32_t type, float startz, float endz, float nearz, float farz, uint8_t r, uint8_t g,
                         uint8_t b, uint32_t registers[5]) {
    GXColor color = {r, g, b, 0xFF};
    queue_writes = 0;
    GXSetFog((GXFogType)type, startz, endz, nearz, farz, color);
    return take(registers, 5);
}

// GXInitFogAdjTable's table.
void preburst_sdk_fog_table(uint16_t width, const float projection[4][4], uint16_t out[10]) {
    GXFogAdjTable table;
    f32 m[4][4];
    memcpy(m, projection, sizeof m);
    GXInitFogAdjTable(&table, width, m);
    memcpy(out, table.r, sizeof table.r);
}

// GXSetFogRangeAdj's writes: the table's five (BP 0xE9 to 0xED) for a nonzero enable, then the center's (0xE8).
int preburst_sdk_fog_range(uint8_t enable, uint16_t center, const uint16_t table[10], uint32_t registers[6]) {
    GXFogAdjTable copy;
    if (table != NULL)
        memcpy(copy.r, table, sizeof copy.r);
    queue_writes = 0;
    GXSetFogRangeAdj(enable, center, table != NULL ? &copy : NULL);
    return take(registers, 6);
}
