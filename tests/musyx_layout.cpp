// pre:burst's MusyX (sonarlib's docs/kits-and-formats.md, "MusyX"): the decompilation's MusyX headers, as MusyX's
// units include them and compiled as they compile, as C++, checked against the layouts of sonarlib's kits/musyx,
// which stands in for MusyX's hardware layer, by its layout_check.h. It only builds.
#include "musyx/runtime/musyx_internal.h"
#include <sonar/kit/musyx/layout_check.h>

// MusyX's uaddr carries a sample's host bytes into hwSaveSample, so it must hold a host pointer: include/types.h
// declares it as uintptr_t, the host64 pass's address type. The ARAM addresses (SAMPLE_INFO's addr, the stream and
// virtual sample loop buffers) are the console's u32, which layout_check.h checks.
SL_MUSYX_STATIC_ASSERT(sizeof(uaddr) == sizeof(void*), "uaddr does not hold a host pointer");
