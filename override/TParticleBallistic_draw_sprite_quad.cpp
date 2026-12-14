// sonar-override: psov3 .text:0x80085EE4 seam
// A particle's sprite drawn at once, not on the particle tree's lists: the game projects the particle's place itself
// (screen_projection, matrix_mult_vec) and draws the quad in its 2D at that place on the console's frame. It is marked
// as drawn over the scene (seam/screen.c, preburst_draw_kind), as the tree's sprites are
// (override/TMainTask_render_particle_effects.cpp), so on a display of another shape it stays on what it was drawn
// over, at the scene's size, in a view that widens as the scene's does, not placed as the game's 2D, centered and at
// the UI scale; the kind it replaces comes back after, for a sprite drawn inside another's mark. A sprite placed from
// the world (its type is not 1) is marked as placed by the matrix it was projected through, the tick's camera
// (seam/screen.c, preburst_draw_scene_view), as the tree's sprites are, so at a present between two ticks it moves
// with the scene's blended camera and stays where the world shows it. Nothing retires it: it is the particles' seam.
#include "preburst_seam.h"
#include "ginja/RenderSbssGlobals.h"

void TParticleEmit::draw_sprite_quad(s32 kind) {
    Vec view;
    Vec world;
    RotatedQuadSpriteRect quad;
    const f32 *uv;
    f32 sx;
    f32 sy;
    f32 x;
    f32 cy;
    f32 z;
    f32 y;
    f32 c;
    f32 s;
    u32 flags;
    f32 a;
    f32 b;

    flags = particle_definitions[kind].flags;
    if (flags & 2) {
        if (flags & 4) {
            set_inverse_alpha_blend();
        } else {
            set_default_alpha_blend();
        }
    } else if (flags & 4) {
        set_inverse_color_blend();
    } else {
        set_additive_blend();
    }
    sy = screen_projection.distance;
    x = screen_projection.center_x;
    cy = screen_projection.center_y;
    sx = sy * (480.0f / (480.0f * screen_projection.width));
    const int32_t kind_was = preburst_draw_kind(PREBURST_KIND_OVER_SCENE);
    begin_effect_render();
    begin_screen_draw(1);
    set_texture_list(reinterpret_cast<NJS_TEXLIST *>(particle_definitions[kind].texlist));
    set_draw_texture_and_color(particle_definitions[kind].texture, particle_definitions[kind].color);
    uv = particle_definitions[kind].uvs[sprite.uv_index];
    quad.u = uv[0];
    quad.v = uv[1];
    quad.edge_a_u = uv[2] - uv[0];
    quad.edge_b_u = quad.edge_a_v = 0.0f;
    quad.edge_b_v = uv[3] - uv[1];
    world.x = sprite.pos.x + sprite.offset.x;
    world.y = sprite.pos.y + sprite.offset.y;
    world.z = sprite.pos.z + sprite.offset.z;
    if (sprite.type != QUAD_SPRITE_SCREEN_SPACE) {
        matrix_mult_vec(0, &world, &view);
        view.y = -view.y;
    } else {
        VecCopy(&view, &world);
    }
    if (view.z <= -1.0f || sprite.type == QUAD_SPRITE_SCREEN_SPACE) {
        set_constant_material_color(sprite.color);
        if (sprite.type != QUAD_SPRITE_SCREEN_SPACE) {
            z = 1.0f / -view.z;
            a = sx * z;
            b = sy * z;
            sx = a;
            sy = b;
            x = __fmadds(view.x, a, x);
            y = __fmadds(view.y, b, cy);
        } else {
            sx = 1.0f;
            z = view.z;
            sy = sx;
            x = view.x;
            y = view.y;
        }
        sx *= particle_definitions[kind].width;
        sy *= particle_definitions[kind].height;
        sx *= sprite.scale_x;
        sy *= sprite.scale_y;
        c = cos_table_lookup(sprite.angle);
        s = -sin_table_lookup(sprite.angle);
        quad.depth = z;
        quad.x = x - __fmadds(sx, c, sy * s);
        quad.y = y - __fmadds(-sx, s, sy * c);
        sy += sy;
        sx += sx;
        quad.edge_a_x = sx * c;
        quad.edge_a_y = -sx * s;
        quad.edge_b_x = sy * s;
        quad.edge_b_y = sy * c;
        preburst_draw_scene_view(sprite.type != QUAD_SPRITE_SCREEN_SPACE ? *current_matrix : NULL);
        draw_rotated_quad(&quad.x);
        preburst_draw_scene_view(NULL);
    }
    end_screen_draw();
    end_effect_render();
    preburst_draw_kind(kind_was);
    set_default_alpha_blend();
}
