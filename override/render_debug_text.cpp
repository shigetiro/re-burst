// sonar-override: psov3 .text:0x803D85D8 seam
// The debug text, drawn for the draws (seam/screen.c): the game's font, projection, matrix, stage and blend handed
// over as it sets them in GX, the projection kept in GX's state as well, which GXGetProjectionv reads, and each
// record's quads as it writes them, marked as text (preburst_draw_text). Its texture matrix scales the coordinates'
// halves (GX_S16 with one fraction bit) by 1/128, so a coordinate is the game's over 256.
#include "preburst_seam.h"

void render_debug_text(u32 enabled) {
    Mtx44 proj;
    GC_Mtx ident;
    DebugTextRecord *r;

    preburst_draw_texture(0, debug_font_texture_i4, 128, 128, GX_TF_I4, GX_CLAMP, GX_CLAMP, GX_FALSE, -1);
    preburst_draw_texture_lod(0, GX_NEAR, GX_NEAR, 0.0f, 0.0f, 0.0f);
    C_MTXOrtho(proj, 0.0f, 480.0f, 0.0f, 640.0f, 0.0f, 100.0f);
    GXSetProjection(proj, GX_ORTHOGRAPHIC);
    preburst_draw_projection(proj, GX_TRUE);
    PSMTXIdentity(ident);
    preburst_draw_position_matrix(ident);
    preburst_draw_textured(GX_TRUE);
    preburst_draw_blend(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    if (enabled == 1) {
        preburst_draw_text(1);
        for (r = debug_text_records; r != debug_text_record_cursor; r++) {
            u32 color;
            s32 len;
            s16 x;
            s16 size;
            s16 y;
            s32 i;
            preburst_screen_vertex *v;
            x = r->x;
            y = r->y;
            size = r->size;
            len = strlen(r->text);
            color = r->color;
            v = preburst_screen_begin(GX_QUADS, len * 4);
            if (v == NULL) {
                continue;
            }
            for (i = 0; i < len; i++, x += size, v += 4) {
                char c = r->text[i];
                s16 s = (c & 0xF) << 4;
                s16 t = c & ~0xF;
                preburst_screen_put(&v[0], x, y, -1.0f, color, s / 256.0f, t / 256.0f);
                preburst_screen_put(&v[1], (s16)(x + size), y, -1.0f, color, (s + 16) / 256.0f, t / 256.0f);
                preburst_screen_put(&v[2], (s16)(x + size), (s16)(y + size), -1.0f, color, (s + 16) / 256.0f,
                                    (t + 16) / 256.0f);
                preburst_screen_put(&v[3], x, (s16)(y + size), -1.0f, color, s / 256.0f, (t + 16) / 256.0f);
            }
            preburst_screen_end();
        }
        preburst_draw_text(0);
    }
    debug_text_record_cursor = debug_text_records;
    debug_text_pool_cursor = debug_text_pool;
}
