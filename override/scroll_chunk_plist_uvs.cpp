// sonar-override: psov3 .text:0x8023DEE0 seam
// A scroll of a chunk polygon list's UVs, which writes the model's bytes: the model whose list it is is marked written
// for the models' seam (preburst_models_plist_written), and its draws take the game's own path until step 17g draws
// them. Everything else is the game's.
#include "preburst_seam.h"

void scroll_chunk_plist_uvs(s16 *p, s16 du, s16 dv, u16 texture_id) {
    s16 dy;
    s16 dx;
    s32 t;
    u16 n;
    s16 c;
    preburst_models_plist_written(p);
    dx = du % 256;
    dy = dv % 256;
    while ((t = (u8)*p) != 0xFF) {
        if (t == 8 && (p[1] & 0x1FFF) == texture_id) {
            *p &= ~0x3000;
            advance_chunk_plist(&p);
            p += 2;
            n = *p & 0x1FFF;
            p++;
            while (n != 0) {
                c = *p;
                if (c < 0) {
                    c = -c;
                }
                p++;
                while (c != 0) {
                    c--;
                    *++p += dx;
                    *++p += dy;
                    p++;
                }
                n--;
            }
        } else {
            advance_chunk_plist(&p);
        }
    }
}
