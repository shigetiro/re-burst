// sonar-shadow: seam
// GX's vertex writes on the host: none. The SDK's header defines GX's write-gather FIFO, GXWGFifo, in each unit that
// includes it, and inline functions that write each vertex's attributes into it. The port has no FIFO: the game's
// draws hand their vertices to the draws' seams on sonarlib's kits. The FIFO is left out, so a unit that writes it
// fails to compile, and the vertex functions are declared, as the original's TARGET_PC branch declares them, and
// defined nowhere, so a unit that calls one fails to link. The game's FIFO helpers out of line are seams that write
// nothing (override/write_position.cpp, override/gx_write_u32.cpp and their kin), and so is DebugFont.c's
// put_debug_text_vertex, which the original inlines into its one caller (override/put_debug_text_vertex.c).
// The SDK's own units, which the tests compile as their oracles, read the SDK's header (CMakeLists.txt).
#ifndef _DOLPHIN_GXVERT
#define _DOLPHIN_GXVERT

#include <dolphin/types.h>

#ifdef __cplusplus
extern "C" {
#endif

void GXPosition3f32(f32 x, f32 y, f32 z);
void GXPosition3u16(u16 x, u16 y, u16 z);
void GXPosition3s16(s16 x, s16 y, s16 z);
void GXPosition3u8(u8 x, u8 y, u8 z);
void GXPosition3s8(s8 x, s8 y, s8 z);

void GXPosition2f32(f32 x, f32 y);
void GXPosition2u16(u16 x, u16 y);
void GXPosition2s16(s16 x, s16 y);
void GXPosition2u8(u8 x, u8 y);
void GXPosition2s8(s8 x, s8 y);

void GXPosition1x16(u16 index);
void GXPosition1x8(u8 index);

void GXNormal3f32(f32 x, f32 y, f32 z);
void GXNormal3s16(s16 x, s16 y, s16 z);
void GXNormal3s8(s8 x, s8 y, s8 z);

void GXNormal1x16(u16 index);
void GXNormal1x8(u8 index);

void GXColor4u8(u8 r, u8 g, u8 b, u8 a);

void GXColor3u8(u8 r, u8 g, u8 b);

void GXColor1u32(u32 clr);
void GXColor1u16(u16 clr);

void GXColor1x16(u16 index);
void GXColor1x8(u8 index);

void GXTexCoord2f32(f32 s, f32 t);
void GXTexCoord2u16(u16 s, u16 t);
void GXTexCoord2s16(s16 s, s16 t);
void GXTexCoord2u8(u8 s, u8 t);
void GXTexCoord2s8(s8 s, s8 t);

void GXTexCoord1f32(f32 s, f32 t);
void GXTexCoord1u16(u16 s, u16 t);
void GXTexCoord1s16(s16 s, s16 t);
void GXTexCoord1u8(u8 s, u8 t);
void GXTexCoord1s8(s8 s, s8 t);

void GXTexCoord1x16(u16 index);
void GXTexCoord1x8(u8 index);

extern void GXEnd(void);

#ifdef __cplusplus
}
#endif

#endif
