// sonar-override: psov3 .text:0x801FA1E0 interpolation
// Minimap gate bars and enemy/item markers, each static gate bar keyed by its world position and rotation
// (seam/objects.cpp, preburst_object_begin_part): radar_marker_buffer is rebuilt every tick from objects within the
// 300-unit radar radius, so drawing every gate bar under the single TRaderMapCore owner shifts sl_owner_id ordinals
// whenever a gate enters or leaves radar range, sliding gate bars across the minimap on interpolated subframes.
// Everything else is the game's. Nothing in the decompilation retires it: the marks are the presenter's, which the
// console has not.
#include "preburst_seam.h"

#include <cstring>

namespace {

uint64_t gate_marker_key(const RadarMarker &g) {
    uint32_t words[3];
    std::memcpy(&words[0], &g.x, sizeof(float));
    std::memcpy(&words[1], &g.z, sizeof(float));
    words[2] = static_cast<uint32_t>(g.rot);
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t w : words) {
        h ^= w;
        h *= 0x100000001b3ull;
    }
    return (h & ~(3ull << 62)) | (2ull << 62);
}

} // namespace

void TRaderMapCore::draw_enemy_gate_markers() {
    RadarMarker *g;
    s32 i;
    saved_model_render_flags = model_render_flags;
    copy_argb(&saved_model_draw_color, &model_material_color);
    saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
    saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
    model_render_flags |= this->radar_render_flags;
    set_chunk_material_override_pair(~NJD_FST_MASK, NJD_FST_IL);
    for (i = 0, g = radar_marker_buffer; i < radar_marker_count; i++, g++) {
        if (g->kind == 0) {
            preburst_object_begin_part(this, gate_marker_key(*g));
        }
        set_radar_marker_color(this, g->color);
        push_matrix();
        translate_matrix(0, g->x, 0.0f, g->z);
        rotate_matrix_y(0, g->rot);
        switch (g->kind) {
        case 0:
            scale_matrix(0, 13.6f * g->scale, 8.0f, 5.6f * g->scale);
            draw_ginja_object(this->wide_marker_model);
            break;
        case 1:
            scale_matrix(0, 8.0f * g->scale, 8.0f, 8.0f * g->scale);
            draw_ginja_object(this->square_marker_model);
            break;
        }
        pop_matrix();
        if (g->kind == 0) {
            preburst_object_end();
        }
    }
    set_constant_material(&chunk_material_color_half_alpha_f32);
    chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
    chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
    copy_argb(&model_material_color, &saved_model_draw_color);
    model_render_flags = saved_model_render_flags;
}
