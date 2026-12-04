// sonar-override: psov3 .sdata:0x805D2CE8 seam
// The movie's render mode: the SDK's GXNtsc480Int, as the video seam gives it (seam/video.c), set as the program starts.
// The seam fills its modes from the kit's constant table at the first call, so this initializer may run before any
// other; the game reads the mode only in calc_frame_buffer_size, for the movie's frame buffer bytes.
#include "preburst_seam.h"

GXRenderModeObj *movie_framebuffer_video_mode =
    (GXRenderModeObj *)preburst_render_mode(PREBURST_RENDER_MODE_NTSC_480_INT);
