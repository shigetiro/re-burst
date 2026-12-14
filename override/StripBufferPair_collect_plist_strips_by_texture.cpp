// sonar-override: psov3 .text:0x800F591C seam
// A StripBufferPair's collect of a chunk model's polygon list, which its constructor calls for each model of the tree.
// The console keeps each type 0x41 strip that follows a texture chunk of the pair's texture with a copy of its texture
// coordinates, which its scrolls write from (StripBufferPair::scroll_uvs). The walk, the strips and the copy are the
// game's, as its constructor sized them; the collect writes nothing of the model. Here the seam also keeps the
// list's models for the pair (preburst_models_strips_collected), with the walk's start and what it took. Nothing
// retires it: it is the seam of a write into a model.
#include "preburst_seam.h"

void StripBufferPair::collect_plist_strips_by_texture(s16 *plist, s32 texture_filter) {
    s16 *list = plist;
    s32 matched = plist_texture_matches_filter;
    StripUvRef *was = plist_strip_write_ptr;
    s16 c;
    s16 type;
    u32 n;
    u32 i;
    s16 len;
    s32 k;
    while ((c = *plist++) != NJD_CE) {
        if ((c & 0xFF) < NJD_TINYOFF) {
            continue;
        }
        type = c & 0xFF;
        if (type < NJD_MATOFF) {
            if ((*plist++ & NJD_TID_MASK) == texture_filter) {
                plist_texture_matches_filter = 1;
            } else {
                plist_texture_matches_filter = 0;
            }
        } else if (type < NJD_STRIPOFF) {
            s32 skip = *(u16 *)plist;
            plist++;
            plist += skip;
        } else {
            s32 skip = *(u16 *)plist;
            plist++;
            if (plist_texture_matches_filter != 0 && type == NJD_CS_UVN) {
                plist_strip_write_ptr->strip = plist;
                plist_strip_write_ptr->uv = plist_strip_uv_write_ptr;
                plist_strip_write_ptr++;
                n = *plist++ & 0x3FFF;
                for (i = 0; i < n; i++) {
                    len = *plist++;
                    if (len < 0) {
                        len = -len;
                    }
                    for (k = 0; k < len; k++) {
                        *plist_strip_uv_write_ptr++ = plist[1];
                        *plist_strip_uv_write_ptr++ = plist[2];
                        plist += 3;
                    }
                }
            } else {
                plist += skip;
            }
        }
    }
    preburst_models_strips_collected(this, list, (u32) texture_filter, matched, (u32) (plist_strip_write_ptr - was),
                                     was == strips);
}
