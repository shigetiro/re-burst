// sonar-override: psov3 .text:0x80156BBC enhancement
// The boxes' fade by the camera's distance (TObjContainerBase::render; TLazerFenceSw's too), whose distance asks the
// draw distance's seam (seam/preburst_seam.h, The draw distance): the game fades a box out past fade_distance, 300,
// and in within it, a step a tick (step_fade), and while the box is being drawn for the drawing and
// sonar.video.draw_distance reaches it the drawing takes it as faded in whole, so it neither vanishes past 300 nor
// fades in when the camera nears. The game's fade_out and its alpha are the game's. With the setting at its default
// the factor is 1 and every line is the game's. Nothing in the decompilation retires it: the hook is the port's
// enhancement.
#include "preburst_seam.h"

s32 CameraDistanceFade::update_visibility(const Vec *pos) {
    if (is_split_screen_active() == 1) {
        return 1;
    }
    const f32 distance = xz_distance_squared(&camera_ctrl_instance->pos, pos);
    if (distance < fade_distance * fade_distance) {
        fade_out = 0;
    } else {
        fade_out = 1;
    }
    const f32 factor = preburst_distance_factor(this);
    if (factor != 1.0f && color.a != 0.0f && distance < fade_distance * fade_distance * factor * factor) {
        color.a = 0.0f;
        preburst_distance_differs();
    }
    return is_visible();
}
