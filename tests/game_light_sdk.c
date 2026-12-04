// SPDX-License-Identifier: GPL-3.0-or-later
/* The SDK's own GXLight.c, the decompilation's (decomp/libs/dolphin/src/gx, read and never changed), compiled as the
   oracle of the lights' seam (seam/lights.c; tests/game_lights.cpp, preburst_light_sdk). Its functions are renamed
   preburst_sdk_*, its GX state (gx) is this file's, and the write-gather pipe it writes the hardware's registers
   through gives successive slots of a queue the test reads back, so the values the hardware would read are the test's
   to compare. Only the test links this file; no name it defines or references is GX's. */
#define GXWGFifo (*preburst_sdk_pipe())
#define gx preburst_sdk_gx
#define __GXinBegin preburst_sdk_in_begin
#define GXInitLightAttnK preburst_sdk_GXInitLightAttnK
#define GXInitLightSpot preburst_sdk_GXInitLightSpot
#define GXInitLightDistAttn preburst_sdk_GXInitLightDistAttn
#define GXInitLightPos preburst_sdk_GXInitLightPos
#define GXInitLightDir preburst_sdk_GXInitLightDir
#define GXInitLightColor preburst_sdk_GXInitLightColor
#define GXLoadLightObjImm preburst_sdk_GXLoadLightObjImm
#define GXSetChanAmbColor preburst_sdk_GXSetChanAmbColor
#define GXSetChanMatColor preburst_sdk_GXSetChanMatColor
#define GXSetNumChans preburst_sdk_GXSetNumChans
#define GXSetChanCtrl preburst_sdk_GXSetChanCtrl

#include "gx/GXLight.c"

#include <stdint.h>
#include <string.h>

static struct __GXData_struct sdk_data;
struct __GXData_struct* preburst_sdk_gx = &sdk_data;

enum { queue_max = 32 };
static PPCWGPipe queue[queue_max];
static uint32_t queue_writes;

// The pipe's next slot, zeroed: the SDK writes each value through it as GXWGFifo's.
volatile PPCWGPipe* preburst_sdk_pipe(void) {
    static PPCWGPipe spare;
    PPCWGPipe* slot = queue_writes < queue_max ? &queue[queue_writes] : &spare;
    queue_writes++;
    memset(slot, 0, sizeof *slot);
    return slot;
}

// The writes since the last call: the first, the command, as GX_WRITE_U8 wrote it, and each after it as the 32 bits
// GX_WRITE_U32 or GX_WRITE_F32 wrote. Returns how many writes there were.
static uint32_t take(uint8_t* command, uint32_t* words, uint32_t max) {
    const uint32_t n = queue_writes;
    if (n > 0 && command != NULL)
        *command = queue[0].u8;
    for (uint32_t i = 1; i < n && i < queue_max && i - 1 < max; i++)
        words[i - 1] = queue[i].u32;
    queue_writes = 0;
    return n;
}

void preburst_sdk_light_attn_k(void* object, float k0, float k1, float k2) {
    GXInitLightAttnK((GXLightObj*)object, k0, k1, k2);
}

void preburst_sdk_light_spot(void* object, float cutoff, uint32_t function) {
    GXInitLightSpot((GXLightObj*)object, cutoff, (GXSpotFn)function);
}

void preburst_sdk_light_distance(void* object, float ref_distance, float ref_brightness, uint32_t function) {
    GXInitLightDistAttn((GXLightObj*)object, ref_distance, ref_brightness, (GXDistAttnFn)function);
}

void preburst_sdk_light_position(void* object, float x, float y, float z) {
    GXInitLightPos((GXLightObj*)object, x, y, z);
}

void preburst_sdk_light_direction(void* object, float x, float y, float z) {
    GXInitLightDir((GXLightObj*)object, x, y, z);
}

void preburst_sdk_light_color(void* object, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    GXColor color = {r, g, b, a};
    GXInitLightColor((GXLightObj*)object, color);
}

// GXLoadLightObjImm's writes: the command, then the register's address and its 16 words.
uint32_t preburst_sdk_light_load(void* object, uint32_t light, uint8_t* command, uint32_t words[17]) {
    queue_writes = 0;
    GXLoadLightObjImm((GXLightObj*)object, (GXLightID)light);
    return take(command, words, 17);
}

// GXSetChanAmbColor's or GXSetChanMatColor's writes, the command, the XF register's address and its value, none for a
// channel the SDK refuses.
uint32_t preburst_sdk_channel_color(int material, uint32_t channel, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                                    uint8_t* command, uint32_t words[2]) {
    GXColor color = {r, g, b, a};
    queue_writes = 0;
    if (material)
        GXSetChanMatColor((GXChannelID)channel, color);
    else
        GXSetChanAmbColor((GXChannelID)channel, color);
    return take(command, words, 2);
}

// The SDK's own copy of a channel's color register, the one its setters keep in gx.
uint32_t preburst_sdk_channel_register(int material, uint32_t index) {
    return (uint32_t)(material ? preburst_sdk_gx->matColor[index] : preburst_sdk_gx->ambColor[index]);
}
