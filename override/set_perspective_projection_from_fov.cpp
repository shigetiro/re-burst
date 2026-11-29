// sonar-override: psov3 .text:0x803D676C seam
// The scene's perspective: the game's lines, its projection recorded for the draws (seam/screen.c) as well as in
// GX's state, which GXGetProjectionv reads.
#include "preburst_seam.h"

void set_perspective_projection_from_fov(s32 fov, f32 aspect, f32 near_z, f32 far_z) {
    s32 half;
    f32 c;
    f32 r;
    f32 width;
    f32 scale;
    f32 scale_y;
    f32 scale_x;
    f32 one;
    half = (s32)((f32)fov * fov_angle_scale) / 2;
    c = cos_table_lookup(half);
    r = atan((sin_table_lookup(half) / c) / aspect);
    C_MTXPerspective(scene_projection_state.matrix, angle_to_degrees * ((s32)(radians_to_angle * r) * 2), aspect, near_z, far_z);
    GXSetProjection(scene_projection_state.matrix, GX_PERSPECTIVE);
    preburst_draw_projection(scene_projection_state.matrix, GX_FALSE);
    scene_projection_state.type = 0;
    scene_projection_state.near_z = near_z;
    scene_projection_state.far_z = far_z;
    scene_projection_state.aspect = aspect;
    scale = screen_half_scale * ((f32)active_gx_render_mode->efbHeight * scene_projection_state.matrix[1][1]);
    scene_projection_state.screen_scale = scale;
    one = projection_unit;
    scene_projection_state.inv_screen_scale = one / scale;
    screen_projection.distance = scale;
    width = aspect / screen_aspect_ratio;
    screen_projection.width = width;
    screen_projection.height = one;
    screen_projection.aspect = one / aspect;
    scale_x = width * (f32)(f64)screen_projection.distance;
    screen_projection.scale_x = scale_x;
    scale_y = -(one * (f32)(f64)screen_projection.distance);
    screen_projection.scale_y = scale_y;
    screen_projection.inv_scale_x = one / scale_x;
    screen_projection.inv_scale_y = one / (f32)(f64)scale_y;
    camera_clip_parameters[0] = far_z;
    camera_clip_parameters[1] = near_z;
}
