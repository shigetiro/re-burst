// Project OSP's MusyX (sonarlib's docs/kits-and-formats.md, "MusyX"): the decompilation's MusyX headers, as MusyX's
// units include them and compiled as they compile, as C++, checked against the layouts of sonarlib's kits/musyx,
// which stands in for MusyX's hardware layer, by its layout_check.h. It only builds.
#include "musyx/runtime/musyx_internal.h"
#include <sonar/kit/musyx/layout_check.h>

// MusyX's uaddr holds the addresses the layer and the rest of MusyX pass each other (hwSaveSample,
// hwGetStreamPlayBuffer, the virtual sample loop buffer), so it must hold a host pointer: include/types.h declares it
// as uintptr_t, the host64 pass's address type.
SL_MUSYX_STATIC_ASSERT(sizeof(uaddr) == sizeof(void*), "uaddr does not hold a host pointer");
