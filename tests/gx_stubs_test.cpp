// pre:burst's GX stubs, through the decompilation's own GX headers as the game's units include them: the SDK's
// arithmetic against values worked by hand from its tiling, copy scaling, overscan and projection; the state its
// getters give back; the render modes; the draws counted for the scene's view; and a stub that logs once.
#include <dolphin/gx.h>

#include <sonar/log.h>

#include <cstdio>
#include <cstring>

extern "C" {
void GXGetViewportv(f32* vp);
void GXProject(f32 x, f32 y, f32 z, f32 mtx[3][4], f32* pm, f32* vp, f32* sx, f32* sy, f32* sz);
uint64_t preburst_gx_draws(void);
}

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
    f32 p[7];
    GXGetProjectionv(p);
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

// --- Projection and viewport --------------------------------------------------------------------------------------

void projection_and_viewport() {
    f32 persp[4][4] = {{2, 0, 0.5f, 0}, {0, 1, 0.25f, 0}, {0, 0, -1, -2}, {0, 0, -1, 0}};
    GXSetProjection(persp, GX_PERSPECTIVE);
    f32 p[7];
    GXGetProjectionv(p);
    const f32 want_persp[7] = {0, 2, 0.5f, 1, 0.25f, -1, -2};
    for (int i = 0; i < 7; i++)
        equal("perspective projection", p[i], want_persp[i]);

    f32 ortho[4][4] = {{0.5f, 0, 0, 0}, {0, 0.25f, 0, 0}, {0, 0, 0.25f, -1}, {0, 0, 0, 1}};
    GXSetProjection(ortho, GX_ORTHOGRAPHIC);
    GXGetProjectionv(p);
    const f32 want_ortho[7] = {1, 0.5f, 0, 0.25f, 0, 0.25f, -1};
    for (int i = 0; i < 7; i++)
        equal("orthographic projection", p[i], want_ortho[i]);

    f32 vp[6];
    GXSetViewport(0, 0, 640, 480, 0, 1);
    GXGetViewportv(vp);
    const f32 want_vp[6] = {0, 0, 640, 480, 0, 1};
    for (int i = 0; i < 6; i++)
        equal("viewport", vp[i], want_vp[i]);
    // The lower field starts half a line up.
    GXSetViewportJitter(10, 20, 640, 480, 0, 1, 0);
    GXGetViewportv(vp);
    equal("jittered viewport top", vp[1], 19.5f);
    equal("jittered viewport left", vp[0], 10.0f);
}

void project() {
    // A model view that moves (1, 1, 0) to (2, 3, -4) in eye space.
    f32 mtx[3][4] = {{1, 0, 0, 1}, {0, 1, 0, 2}, {0, 0, 1, -4}};
    f32 vp[6] = {0, 0, 640, 480, 0, 1};
    f32 sx;
    f32 sy;
    f32 sz;

    // Clip (2, 2, 2) over w = 4: x at 3/4 of the width, y at 1/4 of the height from the top, z at 3/2.
    f32 persp[7] = {0, 2, 0.5f, 1, 0.25f, -1, -2};
    GXProject(1, 1, 0, mtx, persp, vp, &sx, &sy, &sz);
    equal("perspective x", sx, 480.0f);
    equal("perspective y", sy, 120.0f);
    equal("perspective z", sz, 1.5f);

    // (1, 0.75, -2): x at the right edge, y at 1/8 of the height from the top.
    f32 ortho[7] = {1, 0.5f, 0, 0.25f, 0, 0.25f, -1};
    GXProject(1, 1, 0, mtx, ortho, vp, &sx, &sy, &sz);
    equal("orthographic x", sx, 640.0f);
    equal("orthographic y", sy, 60.0f);
    equal("orthographic z", sz, -1.0f);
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

} // namespace

int main() {
    logs_once();
    tex_buffer_size();
    y_scale();
    overscan();
    projection_and_viewport();
    project();
    render_modes();
    kept_state();
    draws_counted();
    if (failures == 0)
        std::printf("preburst_gx_stubs: passed\n");
    return failures != 0;
}
