// sonar-override: psov3 .text:0x80141574 seam
// The game's cull, recorded for the draws (seam/screen.c).
#include "osp_seam.h"

void set_cull_front() { osp_draw_cull(GX_CULL_FRONT); }
