// sonar-override: psov3 .text:0x8013F1A8 portability
// MarkerColor's virtual destructor, defined inline in TMainCursorMarkerHelpers.h (included only by TMainCursor.cpp),
// while TPlyPhotonChair.cpp and TLockOnCursor.cpp call it through MarkerColor.h's non-inline declaration. Without
// SHARED_INLINE, Clang elides the out-of-line definition and TPlyPhotonChair fails to link; upstream changing
// `inline` to `SHARED_INLINE` in TMainCursorMarkerHelpers.h retires this override.
MarkerColor::~MarkerColor() {}
