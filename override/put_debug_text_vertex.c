// sonar-override: psov3 .text:0x803D85D8 seam name put_debug_text_vertex
// GX's vertex writes for one corner of a debug text quad, a static inline the original builds into its one caller,
// render_debug_text, at whose address it is named here (it has none of its own): the game's lines minus GX, which
// leaves none. The FIFO it wrote is not on the host (include/dolphin/gx/GXVert.h), and render_debug_text is a seam that
// hands each quad's corners to the screen's seam as text (override/render_debug_text.cpp), so nothing calls it.
#include "preburst_seam.h"

static inline void put_debug_text_vertex(s32 x, s32 y, u32 color, s32 s, s32 t) {}
