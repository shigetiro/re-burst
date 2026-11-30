// sonar-override: psov3 .text:0x803DCF2C seam
// The frame's end: the game's lines, with its wait for the frame's retraces as the runtime's wait for the next tick
// (seam/frame.c), which is one of the game's frames at the present interval (set_present_interval). The console's
// loop counted retraces with interrupts off, which a host has no reason to do: the runtime paces the frames.
#include "preburst_seam.h"

void present_frame_and_wait_vsync(void) {
    VISetNextFrameBuffer(video_current_framebuffer);
    if (video_black_pending != 0) {
        VISetBlack(FALSE);
        video_black_pending = 0;
    }
    VIFlush();
    preburst_frame_wait();
    last_present_retrace_count = VIGetRetraceCount();
    if (frame_update_callback != NULL) {
        frame_update_callback();
    }
    video_current_framebuffer = (video_current_framebuffer == video_initial_display_framebuffer)
                                    ? video_initial_draw_framebuffer
                                    : video_initial_display_framebuffer;
}
