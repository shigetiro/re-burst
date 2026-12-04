// sonar-override: psov3 .text:0x803E2A1C seam
// A particle strip in the camera's space, in the state its caller's setup_particle_draw set: the game's lines, its
// vertices drawn as one frame mesh on the strips' seam (seam/strip.cpp), each color word turned from ARGB to RGBA as
// the console turns it. A strip drawn through two TEV stages and an indirect texture (TTelepipeMarker::render,
// TParticle::draw_particle_refraction_quad) is drawn the same way, through the stages its caller set on the TEV seams
// (preburst_draw_tev_counts, step 17j). The console draws it under the scene's fog (apply_scene_fog's GXSetFog,
// middleware/ginja/src/SceneFog.c:60); here it is drawn without fog until step 17f's lighting seam gives it. Nothing
// retires it: it is the draws' seam.
#include "preburst_seam.h"

void emit_particle_strip_vertices(ParticleStripVertex *vertices, s32 count) {
    s32 i;
    preburst_screen_vertex *out;
    out = preburst_strip_begin(PREBURST_STRIP_PARTICLE, vertices, GX_TRIANGLESTRIP, count > 0 ? (u32)count : 0, 0);
    for (i = 0; out != NULL && i < count; i++) {
        f32 x;
        f32 y;
        f32 z;
        u32 color;
        f32 u;
        f32 v;
        z = vertices->z;
        y = vertices->y;
        x = vertices->x;
        color = vertices->color;
        v = vertices->v;
        u = vertices->u;
        preburst_screen_put(out, x, y, z, ((color & 0xFFFFFF) << 8) | ((color & 0xFF000000) >> 24), u, v);
        out++;
        vertices++;
    }
    preburst_strip_end();
}
