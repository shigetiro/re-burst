// sonar-override: psov3 .text:0x800830B0 seam
// The live camera's view (a monitor that shows the scene from its own eye): the game's lines, its viewport and scissor
// recorded for the draws (seam/screen.c), and its copy of the frame's 640x480 so far, the live view's passes, into the
// render target's texture as RGB565, clearing what it copied, handed to the view's seam (preburst_view_capture), which
// records it at once and draws the 3D after it in a view of its own; bind_texture's draws then sample its copy
// target. The copy's clear goes to the video seam (preburst_copy_clear_set) and its depth mode to the draws' state
// (preburst_draw_depth), as GXSetCopyClear and GXSetZMode set them: the copy clears depth because the mode updates
// it. GXSetTexCopySrc and GXSetTexCopyDst are the capture's own arguments; GXPixModeSync, a token that waits for the
// copy's end, has no host state: core's copy runs in the frame's order. Nothing retires it: it is the live view's seam.
#include "preburst_seam.h"

void TLiveCameraView::render_shadows() {
    if (!is_split_screen()) {
        TCameraCtrl::restore_full_screen_view();
        preburst_draw_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
        preburst_draw_scissor(0, 0, 640, 480);
        Vec up = { 0.0f, 1.0f, 0.0f };
        set_perspective_projection_from_fov(camera_ctrl_instance->fov, 1.1333334f, 1.0f, 21000.0f);
        set_camera_look_at(&eye, &target, &up);
        if (camera_ctrl_instance != NULL) {
            Vec dir;
            s32 pitch;
            s32 yaw;
            dir.x = target.x - eye.x;
            dir.y = target.y - eye.y;
            dir.z = target.z - eye.z;
            direction_to_pitch_yaw(&dir, &pitch, &yaw);
            camera_ctrl_instance->calc_axes_from_angles(pitch, yaw);
        }
        const int32_t prev_subpass = preburst_view_subpass(2);
        begin_live_view_render();
        main_task.render_scene_passes();
        end_live_view_render();
        preburst_view_subpass(prev_subpass);
        if (camera_render_target_singleton != NULL) {
            preburst_copy_clear_set(0, 0, 0, 0, GX_MAX_Z24);
            preburst_draw_depth(GX_TRUE, GX_ALWAYS, GX_TRUE);
            void *pixels = camera_render_target_singleton->texture_list.textures->texture->surface->header.pixels;
            preburst_view_capture(pixels, 0, 0, 640, 480, GX_TF_RGB565, GX_TRUE);
        }
        preburst_draw_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
        preburst_draw_scissor(0, 0, 640, 480);
        TCameraCtrl::restore_saved_view();
        camera_ctrl_instance->calc_rotated_axes();
        camera_ctrl_instance->setup_default_view(0);
    }
}
