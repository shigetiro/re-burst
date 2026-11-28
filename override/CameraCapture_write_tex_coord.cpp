// sonar-override: psov3 .text:0x80084824 portability
#include <dolphin/gx/GXVert.h>

// The console's write-gather pipe is at 0xCC008000, which the host doesn't map. The SDK's GXWGFifo stands in for it
// on the host (types.h's AT_ADDRESS), as it does for every inline GX vertex call, until PSO's steps 15 and 17 draw
// through core.
static void write_tex_coord(f32 s, f32 t) {
    GXTexCoord2f32(s, t);
}
