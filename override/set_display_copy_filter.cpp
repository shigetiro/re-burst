// sonar-override: psov3 .text:0x8036EF0C seam
// De Rol Le's display copy filter turned on or off: the game's flag kept, without GXSetCopyFilter, which sets the
// display copy's anti-aliasing samples and vertical filter; the port has no display copy, and the frame's seam presents
// the embedded frame unfiltered (seam/frame.c), so the deflicker filter is not drawn either way.
#include "preburst_seam.h"

void set_display_copy_filter(int enabled) {
    display_copy_filter_enabled = enabled;
}
