// sonar-override: psov3 .text:0x80082CDC seam
// The tunnel's snapshot (TObjBoss2Tunnel's, for the memory card): the game's lines, each of its copies (GXCopyTex of
// the rectangle GXSetTexCopySrc sets, as RGB565, clearing what it copied) handed to the view's seam
// (preburst_view_capture) with its rectangle, and the copy's clear to the video seam (preburst_copy_clear_set), as
// GXSetCopyClear sets it. The rectangle's corner converts to the copy's unsigned 16 bits as GXSetTexCopySrc's arguments
// take it; move_snapshot_frame keeps it inside the frame. GXPixModeSync, a token that waits for the copy's end, has no
// host state: core's copy runs in the frame's order. The second copy, after the quad and the caption bar, reads core's
// scene, which holds no 2D: core draws the 2D over it at the present. Neither copy reaches the game's memory: the
// card's snapshot reads the texels' bytes, which core's copy target does not write. Nothing retires it: it is the
// snapshot's seam.
#include "preburst_seam.h"

void copy_screen_to_texture(s32 mode, NJS_POINT2 *center) {
    f32 pos[2];
    f32 size[2];
    NJS_POINT2 corner;
    ControllerInputContext *pad;
    preburst_copy_clear_set(0, 0, 0, 0, GX_MAX_Z24);
    switch (mode) {
    case 0:
        if (center != NULL) {
            copy_vec2(&corner, center);
            corner.x -= 128.0f;
            corner.y -= 96.0f;
        } else {
            corner.x = 192.0f;
            corner.y = 144.0f;
        }
        preburst_view_capture(shared_capture_texture_list.textures->texture->surface->header.pixels, (u16)corner.x,
                              (u16)corner.y, 256, 192, GX_TF_RGB565, GX_TRUE);
        pad = &controller_physical_port_bank.controllers[3];
        pos[0] = 192.0f;
        pos[1] = 144.0f;
        size[0] = 256.0f;
        size[1] = 192.0f;
        if (test_previous_buttons_packed(pad, BUTTON_Z)) {
            set_tev_swap_mode(0);
        }
        draw_textured_screen_quad(0xFFFFFFFF, pos, size, 1);
        if (test_previous_buttons_packed(pad, BUTTON_Z)) {
            init_tev_swap();
        }
        draw_capture_caption_bar();
        preburst_view_capture(shared_capture_texture_list.textures->texture->surface->header.pixels, 192, 144, 256,
                              192, GX_TF_RGB565, GX_TRUE);
        break;
    case 1:
        preburst_copy_clear_set(0, 0, 0, 0, GX_MAX_Z24);
        preburst_view_capture(shared_capture_texture_list.textures->texture->surface->header.pixels, 0, 0, 640, 480,
                              GX_TF_RGB565, GX_TRUE);
        pad = &controller_physical_port_bank.controllers[3];
        pos[0] = 192.0f;
        pos[1] = 144.0f;
        size[0] = 256.0f;
        size[1] = 192.0f;
        if (test_previous_buttons_packed(pad, BUTTON_Z)) {
            set_tev_swap_mode(0);
        }
        draw_textured_screen_quad(0xFFFFFFFF, pos, size, 0);
        if (test_previous_buttons_packed(pad, BUTTON_Z)) {
            init_tev_swap();
        }
        draw_capture_caption_bar();
        preburst_view_capture(shared_capture_texture_list.textures->texture->surface->header.pixels, 192, 144, 256,
                              192, GX_TF_RGB565, GX_TRUE);
        break;
    }
}
