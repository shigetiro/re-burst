// sonar-override: psov3 .text:0x803DD080 seam
// The present interval: the game's lines, then the runtime's ticks set to one a frame (seam/frame.c).
#include "preburst_seam.h"

void set_present_interval(GXRenderModeObj *render_mode, s32 interval) {
    if (render_mode != NULL) {
        active_gx_render_mode = render_mode;
    } else {
        get_render_mode_for_tv_format(active_gx_render_mode, &tv_render_mode_obj);
        active_gx_render_mode = &tv_render_mode_obj;
        interval = 1;
    }
    video_present_interval_retraces = interval;
    last_present_retrace_count = VIGetRetraceCount();
    preburst_frame_set_interval(video_present_interval_retraces);
}
