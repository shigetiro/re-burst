// SPDX-License-Identifier: GPL-3.0-or-later
// The video and system set-up with no GX (seam/video.c, step 17k) against the SDK's own GXFrameBuf.c and GXTexture.c,
// the decomp's, compiled as the oracles (tests/game_frame_sdk.c, tests/game_texture_sdk.c): the render modes field for
// field, GXAdjustForOverscan's mode, GXGetTexBufferSize's size and what the hardware reads of GXSetCopyClear's
// registers, bit for bit; and GXInit's reset of the copy clear, the channels' colors and the fog, with the lights kept,
// as GXInit (decomp/libs/dolphin/src/gx/GXInit.c) leaves them. Each check runs in a process of its own, as the seams'
// state lives for the program: frame_sdk and system_init (preburst_*).
#include "types.h"
#include <dolphin/gx.h>

#include "preburst_seam.h"

#include <sonar/sonar.h>

#include <cstdio>
#include <cstring>

extern "C" {
const void* preburst_sdk_frame_mode(uint32_t id);
void preburst_sdk_frame_adjust(void* in, void* out, uint16_t hor, uint16_t ver);
int preburst_sdk_frame_copy_clear(uint8_t r, uint8_t g, uint8_t b, uint8_t a, uint32_t depth, uint32_t registers[3]);
uint32_t preburst_sdk_texture_buffer_size(uint16_t width, uint16_t height, uint32_t format, uint8_t mipmap,
                                          uint8_t max_lod);
}

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_frame.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

bool start() {
    sl_init_desc init{};
    init.struct_size = sizeof init;
    init.app_name = "preburst_frame";
    init.log_level = SL_LOG_ERROR;
    init.flags = SL_INIT_NO_LOG_FILE;
    return sl_init(&init) == SL_OK;
}

int finish(const char* name) {
    sl_shutdown();
    if (failures == 0)
        std::printf("preburst_%s: passed\n", name);
    return failures != 0;
}

// Every field equal; the padding is not compared.
bool same(const GXRenderModeObj& a, const GXRenderModeObj& b) {
    return a.viTVmode == b.viTVmode && a.fbWidth == b.fbWidth && a.efbHeight == b.efbHeight &&
           a.xfbHeight == b.xfbHeight && a.viXOrigin == b.viXOrigin && a.viYOrigin == b.viYOrigin &&
           a.viWidth == b.viWidth && a.viHeight == b.viHeight && a.xFBmode == b.xFBmode &&
           a.field_rendering == b.field_rendering && a.aa == b.aa &&
           std::memcmp(a.sample_pattern, b.sample_pattern, sizeof a.sample_pattern) == 0 &&
           std::memcmp(a.vfilter, b.vfilter, sizeof a.vfilter) == 0;
}

GXRenderModeObj zeroed() {
    GXRenderModeObj m;
    std::memset(&m, 0, sizeof m);
    return m;
}

} // namespace

// The seam's video against the SDK's: every render mode field for field, and none past the last; every mode, each
// with the other frame buffer mode and the other TV modes, adjusted for overscans to the u16's edges into another mode
// and in place; GXGetTexBufferSize over every format's value and more, sizes from 0 to 65535, mipmaps and levels; and
// GXSetCopyClear's three registers, the colors' and the depth's, read as the hardware reads them from what the seam
// keeps, over colors and depths past the register's 24 bits.
int preburst_check_frame_sdk() {
    if (!start())
        return 1;
    uint32_t differ = 0;
    const auto differs = [&](const char* what, uint32_t index) {
        if (differ++ < 10)
            std::printf("game_frame.cpp: %s, case %u: not the SDK's\n", what, index);
    };

    // The render modes.
    for (uint32_t id = 0; id < PREBURST_RENDER_MODES; id++) {
        const auto* seam = static_cast<const GXRenderModeObj*>(preburst_render_mode(id));
        const auto* sdk = static_cast<const GXRenderModeObj*>(preburst_sdk_frame_mode(id));
        CHECK(seam != nullptr && sdk != nullptr);
        if (seam != nullptr && sdk != nullptr && !same(*seam, *sdk))
            differs("the render mode", id);
    }
    CHECK(preburst_render_mode(PREBURST_RENDER_MODES) == nullptr);
    CHECK(preburst_render_mode(0xFFFFFFFFu) == nullptr);

    // GXAdjustForOverscan. No mode has an external frame buffer height of 0, which the SDK divides by.
    const uint16_t edges[] = {0, 1, 2, 7, 16, 40, 320, 32767, 32768, 65535};
    uint32_t overscans = 0;
    for (uint32_t id = 0; id < PREBURST_RENDER_MODES; id++)
        for (uint32_t variant = 0; variant < 4; variant++) {
            GXRenderModeObj in = *static_cast<const GXRenderModeObj*>(preburst_sdk_frame_mode(id));
            if (variant & 1)
                in.xFBmode = static_cast<VIXFBMode>(in.xFBmode ^ 1);
            if (variant & 2)
                in.viTVmode = static_cast<VITVMode>(in.viTVmode ^ 3);
            for (const uint16_t hor : edges)
                for (const uint16_t ver : edges) {
                    const uint32_t index = overscans++;
                    GXRenderModeObj sdk_in = in, sdk = zeroed(), seam = zeroed();
                    preburst_sdk_frame_adjust(&sdk_in, &sdk, hor, ver);
                    preburst_adjust_for_overscan(&in, &seam, hor, ver);
                    GXRenderModeObj sdk_both = in, both = in;
                    preburst_sdk_frame_adjust(&sdk_both, &sdk_both, hor, ver);
                    preburst_adjust_for_overscan(&both, &both, hor, ver);
                    if (!same(sdk, seam) || !same(sdk_both, both))
                        differs("the overscan's mode", index);
                }
        }

    // GXGetTexBufferSize.
    const uint16_t sizes[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 31, 32, 33, 100, 255, 256, 640, 1023, 1024, 1025, 4096, 65535};
    const uint8_t mipmaps[] = {0, 1, 2, 255};
    const uint8_t lods[] = {0, 1, 2, 5, 11, 100, 255};
    uint32_t buffers = 0;
    for (uint32_t f = 0; f < 66; f++) {
        const uint32_t format = f < 64 ? f : f == 64 ? 0x100u : 0xFFFFFFFFu;
        for (const uint16_t width : sizes)
            for (const uint16_t height : sizes)
                for (const uint8_t mipmap : mipmaps)
                    for (const uint8_t lod : lods) {
                        const uint32_t index = buffers++;
                        if (preburst_texture_buffer_size(width, height, format, mipmap, lod) !=
                            preburst_sdk_texture_buffer_size(width, height, format, mipmap, lod))
                            differs("the buffer's size", index);
                    }
    }

    // GXSetCopyClear: the color's registers keep red and alpha (BP 0x4F), blue and green (0x50); the depth's its low
    // 24 bits (0x51).
    const uint8_t channels[] = {0, 1, 0x40, 0x7F, 0x80, 0xFE, 0xFF};
    const uint32_t depths[] = {0, 1, 0x123456, 0xFFFFFE, 0xFFFFFF, 0x1000000, 0x1234567, 0x80000000u, 0xFFFFFFFFu};
    uint32_t clears = 0;
    for (const uint8_t r : channels)
        for (const uint8_t g : channels)
            for (const uint8_t b : channels)
                for (uint32_t i = 0; i < 9; i++) {
                    const uint32_t index = clears++;
                    const uint8_t a = channels[(r + 3u * g + 5u * b + i) % 7];
                    uint32_t sdk[3] = {};
                    const int writes = preburst_sdk_frame_copy_clear(r, g, b, a, depths[i], sdk);
                    preburst_copy_clear_set(r, g, b, a, depths[i]);
                    uint8_t rgba[4];
                    uint32_t depth = 0;
                    preburst_copy_clear(rgba, &depth);
                    if (writes != 3 || sdk[0] >> 24 != 0x4Fu || sdk[1] >> 24 != 0x50u || sdk[2] >> 24 != 0x51u ||
                        (sdk[0] & 0xFF0000u) != 0 || (sdk[1] & 0xFF0000u) != 0) {
                        differs("GXSetCopyClear's writes", index);
                        continue;
                    }
                    if (rgba[0] != (sdk[0] & 0xFFu) || rgba[3] != (sdk[0] >> 8 & 0xFFu) ||
                        rgba[2] != (sdk[1] & 0xFFu) || rgba[1] != (sdk[1] >> 8 & 0xFFu) ||
                        depth != (sdk[2] & 0xFFFFFFu))
                        differs("the copy clear", index);
                }

    std::printf("frame sdk: %u modes, %u overscans, %u buffer sizes, %u copy clears\n", (unsigned)PREBURST_RENDER_MODES,
                overscans, buffers, clears);
    CHECK(differ == 0);
    CHECK(overscans == 6u * 4u * 10u * 10u);
    CHECK(buffers == 66u * 21u * 21u * 4u * 7u);
    CHECK(clears == 7u * 7u * 7u * 9u);
    return finish("frame_sdk");
}

// GXInit's reset, as GXInit.c writes it: the copy clear to {64, 64, 64, 255} and the largest depth, both channels'
// ambient to black with alpha 0 and material to white, and the fog to GXSetFog(GX_FOG_NONE, 0, 1, 0.1, 1, black) with
// GXSetFogRangeAdj(GX_DISABLE, 0, NULL); it loads no light, so the lights' slots keep what they held.
int preburst_check_system_init() {
    if (!start())
        return 1;
    preburst_fog_init();
    preburst_fog d;
    std::memcpy(&d, preburst_fog_state(), sizeof d);
    preburst_light slots[8];
    for (uint32_t i = 0; i < 8; i++)
        std::memcpy(&slots[i], preburst_light_slot(i), sizeof slots[i]);

    // Everything changed from GXInit's.
    preburst_copy_clear_set(1, 2, 3, 4, 5);
    preburst_channel_ambient(GX_COLOR0A0, 9, 8, 7, 6);
    preburst_channel_material(GX_COLOR1A1, 5, 4, 3, 2);
    preburst_fog_set(GX_FOG_EXP2, 10.0f, 500.0f, 1.0f, 1000.0f, 7, 8, 9);
    const uint16_t table[10] = {257, 261, 267, 275, 286, 298, 312, 327, 344, 362};
    preburst_fog_range(1, 320, table);
    const uint32_t changes = preburst_fog_state()->changes;

    preburst_system_init();

    uint8_t rgba[4];
    uint32_t depth = 0;
    preburst_copy_clear(rgba, &depth);
    const uint8_t want_clear[4] = {64, 64, 64, 255};
    CHECK(std::memcmp(rgba, want_clear, 4) == 0);
    CHECK(depth == 0xFFFFFFu);
    uint8_t ambient[2][4], material[2][4];
    preburst_channel_colors(ambient, material);
    const uint8_t black[4] = {0, 0, 0, 0}, white[4] = {255, 255, 255, 255};
    for (int c = 0; c < 2; c++) {
        CHECK(std::memcmp(ambient[c], black, 4) == 0);
        CHECK(std::memcmp(material[c], white, 4) == 0);
    }
    const preburst_fog* fog = preburst_fog_state();
    CHECK(fog->function == 0u);
    CHECK(std::memcmp(&fog->a, &d.a, sizeof d.a) == 0 && std::memcmp(&fog->c, &d.c, sizeof d.c) == 0);
    CHECK(fog->b_magnitude == d.b_magnitude && fog->b_shift == d.b_shift);
    CHECK(std::memcmp(fog->color, d.color, sizeof d.color) == 0);
    CHECK(fog->range == 0 && fog->range_center == d.range_center);
    CHECK(std::memcmp(fog->range_k, d.range_k, sizeof d.range_k) == 0);
    CHECK(fog->changes == changes);
    for (uint32_t i = 0; i < 8; i++)
        CHECK(std::memcmp(&slots[i], preburst_light_slot(i), sizeof slots[i]) == 0);
    return finish("system_init");
}
