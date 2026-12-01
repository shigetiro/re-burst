// sonar-override: psov3 .text:0x80141448 seam
// Stage 0 reads through swap table 1, 2, 3 or 0 for table 0 to 3, recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void set_tev_swap_mode(u8 table) {
    if (table < 4) {
        TevSwapSelTable swaps = tev_swap_sel_table;
        preburst_draw_swap_mode(swaps.sel[table], swaps.sel[table]);
    }
}
