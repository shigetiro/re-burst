// pre:burst's GX stubs, through the decompilation's own GX headers as the game's units include them: the render mode a
// unit still reads; the copy clear handed to the video seam; the draws counted for the scene's view; a stub that logs
// once; and the census of GX's state stubs' calls. The SDK's render modes, overscan, texture sizes and GXInit's resets
// are the video seam's (seam/video.c, tests/game_frame.cpp), and the lights, the channels' colors and the fog
// seam/lights.c's (tests/game_lights.cpp).
#include <dolphin/gx.h>

#include <sonar/log.h>

#include <cstdio>
#include <cstring>

#include "preburst_seam.h"

// The video seam's copy clear (seam/video.c), which GXSetCopyClear hands its values to; this test links GX's stubs
// alone, so it records them.
static struct {
    unsigned long calls;
    u8 rgba[4];
    u32 depth;
} copy_clear;
extern "C" void preburst_copy_clear_set(uint8_t r, uint8_t g, uint8_t b, uint8_t a, uint32_t depth) {
    copy_clear.calls++;
    copy_clear.rgba[0] = r;
    copy_clear.rgba[1] = g;
    copy_clear.rgba[2] = b;
    copy_clear.rgba[3] = a;
    copy_clear.depth = depth;
}

namespace {

int failures = 0;

void equal(const char* what, unsigned long got, unsigned long want) {
    if (got != want) {
        ++failures;
        std::printf("%s: %lu, not %lu\n", what, got, want);
    }
}

// --- A stub logs once ---------------------------------------------------------------------------------------------

struct Records {
    int gx = 0;
    char first[128] = {};
};

void capture(void* user, const sl_log_record* record) {
    auto* records = static_cast<Records*>(user);
    if (record->module == nullptr || std::strcmp(record->module, "preburst.gx") != 0)
        return;
    if (records->gx++ == 0)
        std::snprintf(records->first, sizeof records->first, "%s", record->message);
}

void logs_once() {
    Records records;
    sl_log_sink sink{};
    if (sl_log_add_sink(capture, &records, &sink) != SL_OK) {
        ++failures;
        std::printf("log sink: not added\n");
        return;
    }
    sl_log_set_console(0);
    GXSetCullMode(GX_CULL_BACK);
    GXSetCullMode(GX_CULL_NONE);
    // A call a seam takes logs nothing.
    GXSetCopyClear(GXColor{0, 0, 0, 0}, 0);
    sl_log_set_console(1);
    sl_log_remove_sink(sink);
    equal("records from preburst.gx", (unsigned long)records.gx, 1ul);
    if (std::strstr(records.first, "GXSetCullMode") == nullptr) {
        ++failures;
        std::printf("the record does not name GXSetCullMode: %s\n", records.first);
    }
}

// --- The render mode and the copy clear ---------------------------------------------------------------------------

void check_mode(const char* what, const GXRenderModeObj& m, unsigned fb, unsigned efb, unsigned xfb, unsigned x,
                unsigned y, unsigned w, unsigned h) {
    char name[96];
    const unsigned long got[] = {m.fbWidth, m.efbHeight, m.xfbHeight, m.viXOrigin, m.viYOrigin, m.viWidth, m.viHeight};
    const unsigned long want[] = {fb, efb, xfb, x, y, w, h};
    const char* fields[] = {"fbWidth", "efbHeight", "xfbHeight", "viXOrigin", "viYOrigin", "viWidth", "viHeight"};
    for (int i = 0; i < 7; i++) {
        std::snprintf(name, sizeof name, "%s %s", what, fields[i]);
        equal(name, got[i], want[i]);
    }
}

void render_mode() {
    const GXRenderModeObj& r = GXNtsc480Int;
    equal("GXNtsc480Int tv mode", (unsigned long)r.viTVmode, (unsigned long)VI_TVMODE_NTSC_INT);
    check_mode("GXNtsc480Int", r, 640, 480, 480, 40, 0, 640, 480);
    equal("GXNtsc480Int frame buffer mode", (unsigned long)r.xFBmode, (unsigned long)VI_XFBMODE_DF);
    equal("GXNtsc480Int field rendering", (unsigned long)r.field_rendering, 0ul);
    equal("GXNtsc480Int antialiasing", (unsigned long)r.aa, 0ul);
    unsigned long samples = 0;
    for (const auto& sample : r.sample_pattern)
        samples += (sample[0] == 6) + (sample[1] == 6);
    equal("GXNtsc480Int samples at the center", samples, 24ul);
    const u8 filter[7] = {0, 0, 21, 22, 21, 0, 0};
    equal("GXNtsc480Int filter", (unsigned long)std::memcmp(r.vfilter, filter, sizeof filter), 0ul);
}

// GXSetCopyClear hands its color and depth to the video seam as they are.
void copy_clear_handed() {
    const unsigned long before = copy_clear.calls;
    GXSetCopyClear(GXColor{1, 2, 3, 4}, 0x1234567);
    equal("the copy clear's calls", copy_clear.calls - before, 1ul);
    equal("the copy clear's color",
          (unsigned long)copy_clear.rgba[0] << 24 | (unsigned long)copy_clear.rgba[1] << 16 |
              (unsigned long)copy_clear.rgba[2] << 8 | copy_clear.rgba[3],
          0x01020304ul);
    equal("the copy clear's depth", (unsigned long)copy_clear.depth, 0x1234567ul);
}

// GXBegin and GXCallDisplayList each count one draw, and a state call none.
void draws_counted() {
    const uint64_t before = preburst_gx_draws();
    GXBegin(GX_TRIANGLES, GX_VTXFMT0, 3);
    GXEnd();
    static u8 list[32];
    GXCallDisplayList(list, sizeof list);
    GXSetCullMode(GX_CULL_BACK);
    equal("the draws counted", (unsigned long)(preburst_gx_draws() - before), 2ul);
}

// The census of GX's state (seam/gx_census.c): a stub's call of another value than the draws' state holds is a change,
// and a leak when a draw on the seams reads its family before the family is set again, once a call; a call of the held
// value, or a setter of the draws' state (a NULL caller) after it, leaves no leak; a read of other families leaves it
// pending; a position matrix loaded into a slot not current is a change once GXSetCurrentMtx makes the slot current;
// the color update is counted, never a change.
void census_counted() {
    static f32 identity[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    static f32 moved[3][4] = {{1, 0, 0, 5}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    // What the tests before left pending, read; slot 0 current, holding the identity, the draws' matrix.
    GXSetCurrentMtx(GX_PNMTX0);
    GXLoadPosMtxImm(identity, GX_PNMTX0);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    preburst_gx_census_counts before, after;
    preburst_gx_census_get_counts(&before);
    const auto delta = [&](const char* what, uint32_t family, unsigned long calls, unsigned long changes,
                           unsigned long leaks) {
        preburst_gx_census_get_counts(&after);
        char name[96];
        std::snprintf(name, sizeof name, "%s: %s calls", what, preburst_gx_census_family(family));
        equal(name, (unsigned long)(after.calls[family] - before.calls[family]), calls);
        std::snprintf(name, sizeof name, "%s: %s changes", what, preburst_gx_census_family(family));
        equal(name, (unsigned long)(after.changes[family] - before.changes[family]), changes);
        std::snprintf(name, sizeof name, "%s: %s leaks", what, preburst_gx_census_family(family));
        equal(name, (unsigned long)(after.leaks[family] - before.leaks[family]), leaks);
    };

    // A changed offset, read by two draws: one leak.
    GXSetScissorBoxOffset(10, 20);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    delta("offset read twice", PREBURST_GX_CENSUS_OFFSET, 1, 1, 1);
    // The draws' state takes it: the same call again is no change.
    preburst_gx_census_scissor_offset(10, 20, nullptr);
    GXSetScissorBoxOffset(10, 20);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    delta("offset held", PREBURST_GX_CENSUS_OFFSET, 2, 1, 1);
    // A changed scissor the draws' setter sets again before the draw: a change, no leak.
    GXSetScissor(1, 2, 3, 4);
    preburst_gx_census_scissor(0, 0, 640, 480, nullptr);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    delta("scissor set again", PREBURST_GX_CENSUS_SCISSOR, 1, 1, 0);
    // A changed culling, read first by a draw that reads the depth alone, then by one that reads it.
    GXSetCullMode(GX_CULL_NONE);
    preburst_gx_census_read(PREBURST_GX_CENSUS_BIT(PREBURST_GX_CENSUS_DEPTH));
    delta("cull, depth read", PREBURST_GX_CENSUS_CULL, 1, 1, 0);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    delta("cull read", PREBURST_GX_CENSUS_CULL, 1, 1, 1);
    // Slot 1 loaded while slot 0 is current is not counted, as the family is the current matrix; made current, it is
    // a change; slot 0 again, the identity, ends it.
    GXLoadPosMtxImm(moved, GX_PNMTX1);
    delta("slot 1 loaded", PREBURST_GX_CENSUS_POSITION, 0, 0, 0);
    GXSetCurrentMtx(GX_PNMTX1);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    delta("slot 1 current", PREBURST_GX_CENSUS_POSITION, 1, 1, 1);
    GXSetCurrentMtx(GX_PNMTX0);
    GXSetCurrentMtx(GX_PNMTX1);
    GXSetCurrentMtx(GX_PNMTX0);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    delta("slot 0 again", PREBURST_GX_CENSUS_POSITION, 4, 2, 1);
    // The color update: counted, never a change.
    static const char caller = 0;
    preburst_gx_census_color_update(0, &caller);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    delta("color update", PREBURST_GX_CENSUS_COLOR_UPDATE, 1, 0, 0);
    GXSetCullMode(GX_CULL_BACK);
    preburst_gx_census_color_update(1, &caller);
}

} // namespace

int main() {
    logs_once();
    render_mode();
    copy_clear_handed();
    draws_counted();
    census_counted();
    if (failures == 0)
        std::printf("preburst_gx_stubs: passed\n");
    return failures != 0;
}
