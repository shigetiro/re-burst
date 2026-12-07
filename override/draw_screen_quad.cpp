// sonar-override: psov3 .text:0x80084038 seam
// The quad of the shared capture texture over the whole screen, which the motion blur's overlay draws
// (TCameraCapturePass::render): the game's lines, its four vertices drawn on the screen's seam (seam/screen.c) through
// the one stage GXSetTevOp sets, the capture's color over the vertex color by the texture's alpha (GX_DECAL), so the
// vertex alpha blends the last frame's copy over the frame. The vertex format and coordinate generator the game set in
// GX are the seam's own. Nothing retires it: it is the screen's seam.
#include "preburst_seam.h"

void draw_screen_quad(u32 argb, s32 cropped, f32 border) {
    if (preburst_movie_is_ending() != 0) {
        preburst_movie_draw_frame();
        return;
    }
    f32 top_left;
    f32 right;
    f32 bottom;
    f32 z;
    u32 rgba;
    GinjaSurfaceState *surface;
    preburst_screen_vertex *v;
    set_texture_list(&shared_capture_texture_list);
    if (cropped != 0) {
        surface = shared_capture_texture_list.textures->texture->surface;
        surface->header.width = 256;
        surface->header.height = 192;
    }
    load_list_texture(0, 0, 0, 0);
    set_default_alpha_blend();
    load_screen_space_matrix();
    setup_blended_textured_draw();
    preburst_draw_tev_stage(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0, GX_DECAL);
    z = -2.0f;
    top_left = -border * z;
    right = (640.0f + border) * z;
    bottom = (480.0f + border) * z;
    rgba = (argb << 8) | (argb >> 24);
    v = preburst_screen_begin(GX_QUADS, 4);
    if (v != NULL) {
        preburst_screen_put(&v[0], top_left, top_left, z, rgba, 0.0f, 0.0f);
        preburst_screen_put(&v[1], right, top_left, z, rgba, 1.0f, 0.0f);
        preburst_screen_put(&v[2], right, bottom, z, rgba, 1.0f, 1.0f);
        preburst_screen_put(&v[3], top_left, bottom, z, rgba, 0.0f, 1.0f);
    }
    preburst_screen_end();
    TObjPlayer::end_screen_quad();
    set_default_alpha_blend();
    if (cropped != 0) {
        surface = shared_capture_texture_list.textures->texture->surface;
        surface->header.width = 640;
        surface->header.height = 480;
    }
}
