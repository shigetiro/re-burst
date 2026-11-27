// The data the fallbacks read that a unit outside the 14 defines: RenderSbssGlobals.cpp's matrix stack pointer and
// sine table, as RenderSbssGlobals.h and AngleLookup.h declare them. The tests point them at arrays of their own.
#include "pso/math/AngleLookup.h"
#include "pso/render/RenderSbssGlobals.h"

GC_Mtx *current_matrix;
SinCosPair *sin_cos_table;
