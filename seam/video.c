// SPDX-License-Identifier: GPL-3.0-or-later
// The game's video and system set-up with no GX: the SDK's render modes and their overscan by sonarlib's dolphin_sdk
// kit (sonar/kit/dolphin_sdk/render_mode.h), textures' buffer sizes by formats/gx (sonar/fmt/gx/texture.h), each the
// SDK's values bit for bit, the copy clear each frame clears to, and GXInit's reset of what the seams hold of GX's
// state. The overrides of the game's video and system functions, which named GX's render modes and called GXInit,
// GXAdjustForOverscan, GXGetTexBufferSize and GXSetCopyClear, call these. The SDK's own GXFrameBuf.c and GXTexture.c
// are the oracle of each (tests/game_frame_sdk.c, tests/game_texture_sdk.c, preburst_frame_sdk).
#include "preburst_seam.h"

#include <sonar/fmt/gx/texture.h>
#include <sonar/kit/dolphin_sdk/render_mode.h>

#include <stddef.h>

_Static_assert(PREBURST_RENDER_MODE_NTSC_480_INT_DF == SL_DOLPHIN_SDK_RENDER_MODE_NTSC_480_INT_DF, "the kit's order");
_Static_assert(PREBURST_RENDER_MODE_NTSC_480_INT == SL_DOLPHIN_SDK_RENDER_MODE_NTSC_480_INT, "the kit's order");
_Static_assert(PREBURST_RENDER_MODE_NTSC_480_PROG == SL_DOLPHIN_SDK_RENDER_MODE_NTSC_480_PROG, "the kit's order");
_Static_assert(PREBURST_RENDER_MODE_MPAL_480_INT_DF == SL_DOLPHIN_SDK_RENDER_MODE_MPAL_480_INT_DF, "the kit's order");
_Static_assert(PREBURST_RENDER_MODE_PAL_528_INT_DF == SL_DOLPHIN_SDK_RENDER_MODE_PAL_528_INT_DF, "the kit's order");
_Static_assert(PREBURST_RENDER_MODE_EURGB60_480_INT_DF == SL_DOLPHIN_SDK_RENDER_MODE_EURGB60_480_INT_DF,
               "the kit's order");
_Static_assert(PREBURST_RENDER_MODES == SL_DOLPHIN_SDK_RENDER_MODE_COUNT, "the kit's order");

// --- The render modes ---------------------------------------------------------------------------------------------

// The game's modes, copies of the kit's, which the game may write as it may write the SDK's. The game's
// GXRenderModeObj is the kit's layout, field for field (tests/sdk_layout.c). Filled at the first call, which the game
// makes at boot, before any thread starts.
static sl_dolphin_sdk_gx_render_mode_obj modes[SL_DOLPHIN_SDK_RENDER_MODE_COUNT];
static int modes_filled;

void* preburst_render_mode(uint32_t id) {
    if (id >= SL_DOLPHIN_SDK_RENDER_MODE_COUNT)
        return NULL;
    if (!modes_filled) {
        for (uint32_t i = 0; i < SL_DOLPHIN_SDK_RENDER_MODE_COUNT; i++)
            modes[i] = *sl_dolphin_sdk_render_mode(i);
        modes_filled = 1;
    }
    return &modes[id];
}

void preburst_adjust_for_overscan(const void* in, void* out, uint16_t hor, uint16_t ver) {
    sl_dolphin_sdk_adjust_for_overscan(in, out, hor, ver);
}

uint32_t preburst_texture_buffer_size(uint16_t width, uint16_t height, uint32_t format, uint8_t mipmap,
                                      uint8_t max_lod) {
    return sl_gx_texture_buffer_size(width, height, format, mipmap, max_lod);
}

// --- The copy clear -----------------------------------------------------------------------------------------------

// GXInit's until the game sets it. The game's thread.
static struct {
    uint8_t rgba[4];
    uint32_t depth;
} copy_clear = {{64, 64, 64, 255}, 0xFFFFFFu};

void preburst_copy_clear_set(uint8_t r, uint8_t g, uint8_t b, uint8_t a, uint32_t depth) {
    copy_clear.rgba[0] = r;
    copy_clear.rgba[1] = g;
    copy_clear.rgba[2] = b;
    copy_clear.rgba[3] = a;
    // The SDK asserts a depth past 24 bits and writes the register's id over its top 8, so its register holds the low
    // 24 alone.
    copy_clear.depth = depth & 0xFFFFFFu;
}

void preburst_copy_clear(uint8_t rgba[4], uint32_t* depth) {
    if (rgba != NULL)
        for (int i = 0; i < 4; i++)
            rgba[i] = copy_clear.rgba[i];
    if (depth != NULL)
        *depth = copy_clear.depth;
}

// --- GXInit -------------------------------------------------------------------------------------------------------

void preburst_system_init(void) {
    // GXInit's GXSetCopyClear, its GXSetChanAmbColor and GXSetChanMatColor of both channels, and its GXSetFog and
    // GXSetFogRangeAdj, in its order.
    preburst_copy_clear_set(64, 64, 64, 255, 0xFFFFFFu);
    preburst_channels_init();
    preburst_fog_init();
}
