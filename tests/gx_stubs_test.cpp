// pre:burst's GX stubs, through the decompilation's own GX headers as the game's units include them: the SDK's
// arithmetic against values worked by hand from its tiling, copy scaling and overscan; the state its getters give back;
// the render modes; the draws counted for the scene's view; a stub that logs once; the fog kept as the SDK computes it
// (step 17f); and the census of GX's state stubs' calls. The lights and the channels' colors are seam/lights.c's
// (tests/game_lights.cpp).
#include <dolphin/gx.h>

#include <sonar/log.h>

#include <cstdio>
#include <cstring>

#include "preburst_seam.h"

namespace {

int failures = 0;

void equal(const char* what, unsigned long got, unsigned long want) {
    if (got != want) {
        ++failures;
        std::printf("%s: %lu, not %lu\n", what, got, want);
    }
}

// Every value here is exact in a float, so a difference of any bit fails.
void equal(const char* what, f32 got, f32 want) {
    if (std::memcmp(&got, &want, sizeof got) != 0) {
        ++failures;
        std::printf("%s: %a, not %a\n", what, got, want);
    }
}

// For a value from the console's cosine, whose last bits the test does not work by hand. (The game's units' headers
// take fabs and cos to the console's, as macros, so the test keeps to plain arithmetic.)
void near(const char* what, f32 got, double want) {
    const double off = got > want ? got - want : want - got;
    if (!(off <= 1e-5 * (1.0 + (want < 0 ? -want : want)))) {
        ++failures;
        std::printf("%s: %.9g, not %.9g\n", what, (double)got, want);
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
    // Getters and the SDK's arithmetic log nothing.
    GXGetTexBufferSize(8, 8, GX_TF_I8, GX_FALSE, 0);
    sl_log_set_console(1);
    sl_log_remove_sink(sink);
    equal("records from preburst.gx", (unsigned long)records.gx, 1ul);
    if (std::strstr(records.first, "GXSetCullMode") == nullptr) {
        ++failures;
        std::printf("the record does not name GXSetCullMode: %s\n", records.first);
    }
}

// --- GXGetTexBufferSize -------------------------------------------------------------------------------------------

void tex_buffer_size() {
    // Without levels: whole tiles of 32 bytes, 64 for RGBA8.
    equal("I4 30x20", GXGetTexBufferSize(30, 20, GX_TF_I4, GX_FALSE, 0), 4ul * 3 * 32);       // 8x8 tiles
    equal("I8 30x10", GXGetTexBufferSize(30, 10, GX_TF_I8, GX_FALSE, 0), 4ul * 3 * 32);       // 8x4 tiles
    equal("RGB565 10x6", GXGetTexBufferSize(10, 6, GX_TF_RGB565, GX_FALSE, 0), 3ul * 2 * 32); // 4x4 tiles
    equal("RGBA8 10x6", GXGetTexBufferSize(10, 6, GX_TF_RGBA8, GX_FALSE, 0), 3ul * 2 * 64);
    equal("CMPR 64x64", GXGetTexBufferSize(64, 64, GX_TF_CMPR, GX_FALSE, 0), 8ul * 8 * 32);
    // With levels, up to max_lod of them, each rounded to whole tiles.
    equal("RGB565 16x16, 3 levels", GXGetTexBufferSize(16, 16, GX_TF_RGB565, GX_TRUE, 3), 512ul + 128 + 32);
    equal("CMPR 30x20, 2 levels", GXGetTexBufferSize(30, 20, GX_TF_CMPR, GX_TRUE, 2), 4ul * 3 * 32 + 2 * 2 * 32);
    // 8x4, 4x2, 2x1, 1x1, and no level after 1x1 however many are asked.
    equal("I4 8x4, 10 levels", GXGetTexBufferSize(8, 4, GX_TF_I4, GX_TRUE, 10), 4ul * 32);
}

// --- Copy scaling -------------------------------------------------------------------------------------------------

void y_scale() {
    equal("480 into 480", GXGetYScaleFactor(480, 480), 1.0f);
    // 256 / (574 / 480) is 214, whose copy writes 574 lines.
    equal("480 into 574", GXGetYScaleFactor(480, 574), 574.0f / 480.0f);
    // 574 / 528 rounds to a scale of 235, which writes 575 lines, as does 573 / 528; 572 / 528, 236, writes 572,
    // the most that is not more.
    equal("528 into 574", GXGetYScaleFactor(528, 574), 572.0f / 528.0f);
    // 480 / 448 writes 481; 479 / 448, 239, writes 479.
    equal("448 into 480", GXGetYScaleFactor(448, 480), 479.0f / 448.0f);

    GXSetDispCopySrc(0, 0, 640, 528);
    equal("copy of 528 at 572 / 528", GXSetDispCopyYScale(572.0f / 528.0f), 572ul);
    GXSetDispCopySrc(0, 0, 640, 480);
    equal("copy of 480 at 1", GXSetDispCopyYScale(1.0f), 480ul);
    equal("copy of 480 at 574 / 480", GXSetDispCopyYScale(574.0f / 480.0f), 574ul);
}

// --- Overscan -----------------------------------------------------------------------------------------------------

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

void overscan() {
    GXRenderModeObj out;
    std::memset(&out, 0xAB, sizeof out);
    GXAdjustForOverscan(&GXNtsc480IntDf, &out, 16, 16);
    check_mode("NTSC 480 less 16, 16", out, 608, 448, 448, 56, 16, 608, 448);
    equal("NTSC 480 less 16, 16 tv mode", (unsigned long)out.viTVmode, (unsigned long)VI_TVMODE_NTSC_INT);
    equal("NTSC 480 less 16, 16 filter", (unsigned long)out.vfilter[3], 12ul);
    equal("NTSC 480 left as it was", (unsigned long)GXNtsc480IntDf.fbWidth, 640ul);

    GXRenderModeObj pal = GXPal528IntDf;
    GXAdjustForOverscan(&pal, &pal, 8, 8);
    check_mode("PAL 528 less 8, 8 in place", pal, 624, 512, 512, 48, 31, 624, 512);

    // A single-field frame buffer on an interlaced mode loses half the lines, one for each line of overscan.
    GXRenderModeObj field = GXNtsc480Int;
    field.xFBmode = VI_XFBMODE_SF;
    GXAdjustForOverscan(&field, &field, 0, 10);
    check_mode("NTSC 480 single field less 0, 10", field, 640, 460, 470, 40, 10, 640, 460);
    // A progressive mode's single field is the whole frame.
    GXRenderModeObj prog = GXNtsc480Prog;
    GXAdjustForOverscan(&prog, &prog, 0, 10);
    check_mode("NTSC 480 progressive less 0, 10", prog, 640, 460, 460, 40, 10, 640, 460);
}

// --- The render modes and the rest of the state -------------------------------------------------------------------

void render_modes() {
    struct Mode {
        const char* name;
        const GXRenderModeObj& mode;
        unsigned long tv, efb, y, xfb_mode, filter0;
    };
    const Mode modes[] = {
        {"GXNtsc480IntDf", GXNtsc480IntDf, VI_TVMODE_NTSC_INT, 480, 0, VI_XFBMODE_DF, 8},
        {"GXNtsc480Int", GXNtsc480Int, VI_TVMODE_NTSC_INT, 480, 0, VI_XFBMODE_DF, 0},
        {"GXNtsc480Prog", GXNtsc480Prog, VI_TVMODE_NTSC_PROG, 480, 0, VI_XFBMODE_SF, 0},
        {"GXMpal480IntDf", GXMpal480IntDf, VI_TVMODE_MPAL_INT, 480, 0, VI_XFBMODE_DF, 8},
        {"GXPal528IntDf", GXPal528IntDf, VI_TVMODE_PAL_INT, 528, 23, VI_XFBMODE_DF, 8},
    };
    char name[96];
    for (const Mode& m : modes) {
        const GXRenderModeObj& r = m.mode;
        std::snprintf(name, sizeof name, "%s tv mode", m.name);
        equal(name, (unsigned long)r.viTVmode, m.tv);
        check_mode(m.name, r, 640, (unsigned)m.efb, (unsigned)m.efb, 40, (unsigned)m.y, 640, (unsigned)m.efb);
        std::snprintf(name, sizeof name, "%s frame buffer mode", m.name);
        equal(name, (unsigned long)r.xFBmode, m.xfb_mode);
        std::snprintf(name, sizeof name, "%s filter", m.name);
        equal(name, (unsigned long)r.vfilter[0], m.filter0);
        std::snprintf(name, sizeof name, "%s samples", m.name);
        equal(name, (unsigned long)(r.sample_pattern[0][0] + r.sample_pattern[11][1]), 12ul);
        std::snprintf(name, sizeof name, "%s antialiasing", m.name);
        equal(name, (unsigned long)r.aa, 0ul);
    }
}

GXTlutRegion* region_a(u32) { return nullptr; }
GXTlutRegion* region_b(u32) { return nullptr; }

void kept_state() {
    // The FIFO object GXInit returns is the same each call, and zeroed.
    static u8 fifo[0x10000];
    GXFifoObj* first = GXInit(fifo, sizeof fifo);
    GXFifoObj* second = GXInit(fifo, sizeof fifo);
    equal("GXInit's FIFO object", (unsigned long)(first == second && first != nullptr), 1ul);
    unsigned long nonzero = 0;
    for (u8 byte : first->pad)
        nonzero += byte != 0;
    equal("GXInit's FIFO object's nonzero bytes", nonzero, 0ul);

    GXSetTlutRegionCallback(region_a);
    equal("the callback before", (unsigned long)(GXSetTlutRegionCallback(region_b) == region_a), 1ul);
    equal("the callback after", (unsigned long)(GXSetTlutRegionCallback(region_a) == region_b), 1ul);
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

// --- The fog ---------------------------------------------------------------------------------------------------

f32 from_bits(u32 bits) {
    f32 x;
    std::memcpy(&x, &bits, sizeof x);
    return x;
}

// GXSetFog, GXInitFogAdjTable and GXSetFogRangeAdj keep the registers' values, worked from the SDK's arithmetic.
void fog_kept() {
    static u8 fifo[0x10000];
    GXInit(fifo, sizeof fifo);
    const preburst_gx_fog* fog = preburst_gx_fog_state();
    equal("GXInit's fog", (unsigned long)fog->function, 0ul);
    equal("GXInit's range", (unsigned long)fog->range, 0ul);
    preburst_gx_fog_counts before;
    preburst_gx_fog_get_counts(&before);
    const uint32_t changes = fog->changes;

    // A = 1001 / (1000 * 100), B = 1.001 = 0.5005 * 2^1, C = 0.1: A is scaled by 2^-(1 + 1), and A and C keep their top
    // 11 mantissa bits.
    GXSetFog(GX_FOG_PERSP_LIN, 10.0f, 110.0f, 1.0f, 1001.0f, GXColor{10, 20, 30, 255});
    equal("function", (unsigned long)fog->function, 2ul);
    equal("a", fog->a, from_bits(0x3B240000u)); // 0x1.48p-9
    equal("c", fog->c, from_bits(0x3DCCC000u)); // 0x1.998p-4
    equal("b magnitude", (unsigned long)fog->b_magnitude, 4198513ul);
    equal("b shift", (unsigned long)fog->b_shift, 2ul);
    equal("color", (unsigned long)(fog->color[0] + (fog->color[1] << 8) + (fog->color[2] << 16)),
          10ul + (20ul << 8) + (30ul << 16));
    equal("changes", (unsigned long)(fog->changes - changes), 1ul);
    // The same fog again is no change; an orthographic type is its perspective one in the register's 3 bits.
    GXSetFog(GX_FOG_PERSP_LIN, 10.0f, 110.0f, 1.0f, 1001.0f, GXColor{10, 20, 30, 255});
    equal("changes after the same", (unsigned long)(fog->changes - changes), 1ul);
    GXSetFog(GX_FOG_ORTHO_EXP2, 10.0f, 110.0f, 1.0f, 1001.0f, GXColor{10, 20, 30, 255});
    equal("orthographic function", (unsigned long)fog->function, 5ul);
    // Equal distances: A 0, B 0.5, C 0.
    GXSetFog(GX_FOG_PERSP_EXP, 5.0f, 5.0f, 1.0f, 1001.0f, GXColor{0, 0, 0, 0});
    equal("equal a", fog->a, 0.0f);
    equal("equal c", fog->c, 0.0f);
    equal("equal b magnitude", (unsigned long)fog->b_magnitude, 4194319ul);
    equal("equal b shift", (unsigned long)fog->b_shift, 1ul);

    // A projection with a near plane of 1 and x scaled by 1: at 640 wide, the table's i-th entry is 256 times
    // sqrt(1 + (0.1 (i + 1))^2), truncated.
    f32 projection[4][4] = {{1.0f, 0.0f, 0.0f, 0.0f},
                            {0.0f, 1.0f, 0.0f, 0.0f},
                            {0.0f, 0.0f, -1.0f / 999.0f, -1000.0f / 999.0f},
                            {0.0f, 0.0f, -1.0f, 0.0f}};
    GXFogAdjTable table;
    GXInitFogAdjTable(&table, 640, projection);
    const unsigned long want[10] = {257, 261, 267, 275, 286, 298, 312, 327, 344, 362};
    char name[64];
    for (int i = 0; i < 10; i++) {
        std::snprintf(name, sizeof name, "range table %d", i);
        equal(name, (unsigned long)table.r[i], want[i]);
    }
    GXSetFogRangeAdj(GX_ENABLE, 320, &table);
    equal("range", (unsigned long)fog->range, 1ul);
    equal("range center", (unsigned long)(fog->range_center + 1000), 1320ul);
    for (int i = 0; i < 10; i++) {
        std::snprintf(name, sizeof name, "range k %d", i);
        equal(name, (unsigned long)fog->range_k[i], want[i]);
    }
    // The center's register holds center + 342 in 10 bits.
    GXSetFogRangeAdj(GX_ENABLE, 700, &table);
    equal("wrapped range center", (unsigned long)(fog->range_center + 1000), 676ul);
    // Off keeps the table's registers.
    GXSetFogRangeAdj(GX_DISABLE, 160, nullptr);
    equal("range off", (unsigned long)fog->range, 0ul);
    equal("range center off", (unsigned long)(fog->range_center + 1000), 1160ul);
    equal("range k kept", (unsigned long)fog->range_k[9], 362ul);

    preburst_gx_fog_counts after;
    preburst_gx_fog_get_counts(&after);
    equal("fog calls", (unsigned long)(after.fogs - before.fogs), 4ul);
    equal("fog changes", (unsigned long)(after.fog_set - before.fog_set), 6ul);
    equal("range calls", (unsigned long)(after.ranges - before.ranges), 3ul);
}

// The census of GX's state (seam/gx_census.c): a stub's call of another value than the draws' state holds is a change,
// and a leak when a draw on the seams reads its family before the family is set again, once a call; a call of the held
// value, or a setter of the draws' state (a NULL caller) after it, leaves no leak; a read of other families leaves it
// pending; a position matrix loaded into a slot not current is a change once GXSetCurrentMtx makes the slot current;
// GXSetColorUpdate is counted, never a change.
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
    GXSetColorUpdate(GX_FALSE);
    preburst_gx_census_read(PREBURST_GX_CENSUS_DRAWN);
    delta("color update", PREBURST_GX_CENSUS_COLOR_UPDATE, 1, 0, 0);
    GXSetCullMode(GX_CULL_BACK);
    GXSetColorUpdate(GX_TRUE);
}

} // namespace

int main() {
    logs_once();
    tex_buffer_size();
    y_scale();
    overscan();
    render_modes();
    kept_state();
    draws_counted();
    fog_kept();
    census_counted();
    if (failures == 0)
        std::printf("preburst_gx_stubs: passed\n");
    return failures != 0;
}
