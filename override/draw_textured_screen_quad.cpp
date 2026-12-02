// sonar-override: psov3 .text:0x800842A4 seam
// A quad of the shared capture texture at a place and size on the screen, which De Rol Le's tunnel and the capture
// pass's previews draw (TObjBoss2Tunnel_Snapshot.cpp, CameraCapture.cpp): the game's lines, its four vertices drawn on
// the screen's seam (seam/screen.c) through the one stage GXSetTevOp sets, the capture's color over the vertex color by
// the texture's alpha (GX_DECAL), as draw_screen_quad draws. The vertex format and coordinate generator the game set in
// GX are the seam's own. Nothing retires it: it is the screen's seam.
#include "preburst_seam.h"

void draw_textured_screen_quad(u32 argb, f32 *pos, f32 *size, s32 cropped) {
    u32 rgba;
    GinjaSurfaceState *surface;
    f32 z;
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
    z = -1.0f;
    rgba = (argb << 8) | (argb >> 24);
    v = preburst_screen_begin(GX_QUADS, 4);
    if (v != NULL) {
        preburst_screen_put(&v[0], pos[0] * z, pos[1] * z, z, rgba, 0.0f, 0.0f);
        preburst_screen_put(&v[1], z * (pos[0] + size[0]), pos[1] * z, z, rgba, 1.0f, 0.0f);
        preburst_screen_put(&v[2], z * (pos[0] + size[0]), z * (pos[1] + size[1]), z, rgba, 1.0f, 1.0f);
        preburst_screen_put(&v[3], pos[0] * z, z * (pos[1] + size[1]), z, rgba, 0.0f, 1.0f);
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
