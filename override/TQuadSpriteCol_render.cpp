// sonar-override: psov3 .text:0x801E4FF0 seam
// The particle tree's TQuadSpriteCol sprites: the game projects each sprite's place from the world through the matrix it
// draws by, the tick's camera (matrix_mult_vec), and draws the quad in its 2D at that place, over the scene
// (override/TMainTask_render_particle_effects.cpp). A sprite so placed (its type is not 1; a type-1 sprite's place
// is the screen's) is marked as placed by that camera (seam/screen.c, preburst_draw_scene_view), so the kit records
// it in the world and at a present between two ticks it moves with the scene's blended camera, as the world does,
// not a tick ahead of it. Every other line is the game's.
// The game's test draws such a sprite only behind the eye (out.z >= one, where the other kinds test out.z <= -1), so
// none shows on the console either: kept, as the game's.
// Nothing retires it: it is the particles' seam.
#include "preburst_seam.h"
#include "ginja/RenderSbssGlobals.h"
void TQuadSpriteCol::render() {
    QuadSpriteRect q;
    Vec out;
    Vec pos;
    u32 flags;
    f32 sw;
    f32 sh;
    f32 cx;
    f32 cy;
    f32 one;
    s32 i;
    QuadSpriteNode *n;
    flags = definition->flags;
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
    sw = screen_projection.distance;
    cx = screen_projection.center_x;
    cy = screen_projection.center_y;
    sh = sw * (480.0f / (480.0f * screen_projection.width));
    begin_effect_render();
    begin_screen_draw(1);
    set_texture_list(definition->texlist);
    set_draw_texture_and_color(definition->texture, definition->color);
    one = 1.0f;
    for (i = 0; i < definition->uv_count; i++) {
        const f32 *uv;
        n = lists[i].next;
        uv = definition->uvs[i];
        q.u0 = uv[0];
        q.v0 = uv[1];
        q.u1 = uv[2];
        q.v1 = uv[3];
        while (n != NULL) {
            f32 d, sx, sy, x, y, w, h;
            pos.x = n->pos.x + n->offset.x;
            pos.y = n->pos.y + n->offset.y;
            pos.z = n->pos.z + n->offset.z;
            if (n->type != QUAD_SPRITE_SCREEN_SPACE) {
                matrix_mult_vec(0, &pos, &out);
                out.y = -out.y;
            } else {
                VecCopy(&out, &pos);
            }
            if (out.z >= one || n->type == QUAD_SPRITE_SCREEN_SPACE) {
                set_constant_material_color(n->color);
                if (n->type != QUAD_SPRITE_SCREEN_SPACE) {
                    d = 1.0f / -out.z;
                    sx = sh * d;
                    sy = sw * d;
                    x = __fmadds(out.x, sx, cx);
                    y = __fmadds(out.y, sy, cy);
                    w = sx;
                    h = sy;
                } else {
                    h = w = 1.0f;
                    d = out.z;
                    x = out.x;
                    y = out.y;
                }
                w *= definition->width;
                h *= definition->height;
                q.x0 = x - w;
                q.x1 = x + w;
                q.y0 = y - h;
                q.y1 = y + h;
                preburst_draw_scene_view(n->type != 1 ? *current_matrix : NULL);
                draw_textured_quad_at_depth(&q.x0, d);
            }
            n = n->next;
        }
        end_screen_draw();
    }
    preburst_draw_scene_view(NULL);
    end_effect_render();
    quad_sprite_reset_entries();
    set_default_alpha_blend();
}
