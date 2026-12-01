// sonar-override: psov3 .text:0x801414B0 seam
// Swap table 1 set to the given channels and stage 0 reading through it, recorded for the draws (seam/screen.c). As
// the original, it tests g twice and never b or a: a b or an a past 3, which no caller passes, reads past the
// original's table, and the seam ignores the table.
#include "preburst_seam.h"

void set_tev_swap_channels(u8 r, u8 g, u8 b, u8 a) {
    if (r >= 4) {
        return;
    }
    if (g >= 4 || g >= 4) {
        return;
    }
    {
        TevChannelTable chans = tev_channel_table;
        preburst_draw_swap_table(GX_TEV_SWAP1, chans.chan[r], chans.chan[g], b < 4 ? chans.chan[b] : 4,
                                 a < 4 ? chans.chan[a] : 4);
        preburst_draw_swap_mode(GX_TEV_SWAP1, GX_TEV_SWAP1);
    }
}
