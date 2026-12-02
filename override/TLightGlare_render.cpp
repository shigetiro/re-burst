// sonar-override: psov3 .text:0x800859EC seam
// A light's glare: the game projects the light's place (project_world_to_screen), keeps it on its frame and draws the
// glare's quad in its 2D there. It is marked as drawn over the scene (seam/screen.c, preburst_draw_kind), as the
// particles' sprites are (override/TParticleBallistic_draw_sprite_quad.cpp), so on a display of another shape it stays
// on the light, at the scene's size, not placed as the game's 2D, centered and at the UI scale. Nothing retires it: it
// is the glare's seam.
#include "preburst_seam.h"

void TLightGlare::render() {
    NJS_COLOR color;
    QuadSpriteRect quad;
    f32 limit;
    f32 v;
    f32 size;
    f32 w;
    f32 h;

    limit = 225.0f;
    if (light_glare_enabled == 0) {
        return;
    }
    if (occluded != 0) {
        limit = 50.0f;
    }
    if (alpha < limit) {
        v = 3.0f + alpha;
        alpha = v < 0.0f ? 0.0f : (v < limit ? v : limit);
    } else {
        v = alpha - 3.0f;
        alpha = v < limit ? limit : (v < 255.0f ? v : 255.0f);
    }
    begin_effect_render();
    if (facing > 0.0f) {
        project_world_to_screen(0, &position, screen_position);
        if (screen_position[0] > 650.0f) {
            screen_position[0] = 650.0f;
        }
        if (screen_position[0] < -10.0f) {
            screen_position[0] = -10.0f;
        }
        if (screen_position[1] > 490.0f) {
            screen_position[1] = 490.0f;
        }
        if (screen_position[1] < -10.0f) {
            screen_position[1] = -10.0f;
        }
    }
    set_additive_blend();
    const int32_t kind_was = preburst_draw_kind(PREBURST_KIND_OVER_SCENE);
    begin_screen_draw(1);
    set_texture_list(reinterpret_cast<NJS_TEXLIST *>(particle_definitions[31].texlist));
    set_draw_texture_and_color(particle_definitions[31].texture, -1);
    if (facing < 0.0f) {
        color.argb.a = 0;
    } else if (facing <= 0.5f) {
        v = facing * (2.5f * alpha);
        color.argb.a = v < 0.0f ? 0.0f : (v < 255.0f ? v : 255.0f);
    } else {
        color.argb.a = alpha;
    }
    if (scale.x < 0.0f) {
        color.argb.r = 0x80;
        color.argb.g = 0x80;
        color.argb.b = 0x80;
    } else if (scale.x >= 10.0f) {
        color.argb.r = 0x55;
        color.argb.g = 0x23;
        color.argb.b = 0;
    } else {
        color.argb.r = 0xFF;
        color.argb.g = 0x80;
        color.argb.b = 0x40;
    }
    w = particle_definitions[31].width;
    h = particle_definitions[31].height;
    size = 0.5f * glare_size;
    w *= size;
    h *= size;
    quad.x0 = screen_position[0] - w;
    quad.x1 = screen_position[0] + w;
    quad.y0 = screen_position[1] - h;
    quad.y1 = screen_position[1] + h;
    quad.u0 = 0.0f;
    quad.v0 = 0.0f;
    quad.u1 = 1.0f;
    quad.v1 = 1.0f;
    set_constant_material_color(color.color);
    draw_textured_quad_at_depth(&quad.x0, 0.1f);
    end_screen_draw();
    preburst_draw_kind(kind_was);
    end_effect_render();
}
