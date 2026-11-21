// Stand-ins for the data the fallbacks read that a unit outside the 13 defines: RenderSbssGlobals.cpp's matrix stack
// pointer and sine table. Each is a pointer, declared by the units as uaddr, u8*, GinjaMatrix* or SinCosPair*, so
// here as the one integer that holds any of them. The tests point them at arrays of their own.
#include <cstdint>

extern "C" {
uintptr_t current_matrix;
uintptr_t sin_cos_table;
}
