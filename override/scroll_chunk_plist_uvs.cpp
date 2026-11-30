// sonar-override: psov3 .text:0x8023DEE0 seam
// A scroll of a chunk polygon list's UVs. The console steps the coordinates of the strips after each texture chunk of
// texture_id and clears that chunk's clamps, in the model's bytes, which a draw then reads. Here the step is a value
// for the models' seam (preburst_models_plist_scrolled), which sums it for the model whose list it is; the model's
// draws hand the sum to the Ninja kit, and the list is neither walked nor written. The step's remainder is the game's.
// Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"

void scroll_chunk_plist_uvs(s16 *p, s16 du, s16 dv, u16 texture_id) {
    s16 dy;
    s16 dx;
    dx = du % 256;
    dy = dv % 256;
    preburst_models_plist_scrolled(p, dx, dy, texture_id);
}
