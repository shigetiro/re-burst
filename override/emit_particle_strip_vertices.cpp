// sonar-override: psov3 .text:0x803E2A1C seam
// A particle strip in the camera's space, in the state its caller's setup_particle_draw set: the game's lines, its
// vertices drawn as one frame mesh on the strips' seam (seam/strip.cpp), each color word turned from ARGB to RGBA as
// the console turns it. A strip drawn through two TEV stages and an indirect texture (TTelepipeMarker::render,
// TParticle::draw_particle_refraction_quad) keeps the original lines, on GX's stubs, until step 17j. The console draws
// it under the scene's fog (apply_scene_fog's GXSetFog, src/pso/render/SceneFog.cpp:60); here it is drawn without fog
// until step 17f's lighting seam gives it. Nothing retires it: it is the draws' seam.
#include "preburst_seam.h"

void emit_particle_strip_vertices(ParticleStripVertex *vertices, s32 count) {
    s32 i;
    preburst_screen_vertex *out;
    if (preburst_strip_on_stubs()) {
        GXBegin(GX_TRIANGLESTRIP, GX_VTXFMT4, count);
        for (i = 0; i < count; i++) {
            f32 x;
            f32 y;
            f32 z;
            u32 color;
            f32 u;
            f32 v;
            z = vertices->z;
            y = vertices->y;
            x = vertices->x;
            GXPosition3f32(x, y, z);
            color = vertices->color;
            GXColor1u32(((color & 0xFFFFFF) << 8) | ((color & 0xFF000000) >> 24));
            v = vertices->v;
            u = vertices->u;
            GXTexCoord2f32(u, v);
            vertices++;
        }
        return;
    }
    out = preburst_strip_begin(PREBURST_STRIP_PARTICLE, __builtin_return_address(0), vertices, GX_TRIANGLESTRIP,
                               count > 0 ? (u32)count : 0, 0);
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
