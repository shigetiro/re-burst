// sonar-override: psov3 .text:0x801FA350 interpolation
// Minimap player arrows, each marker keyed by its player slot id (seam/objects.cpp, preburst_object_begin_part) so a
// player joining or leaving never shifts another player's marker ordinal under TRaderMapCore. Everything else is the
// game's. Nothing in the decompilation retires it: the marks are the presenter's, which the console has not.
#include "preburst_seam.h"

void TRaderMapCore::draw_player_markers() {
    RadarPlayerMarker *marker;
    s32 i;
    saved_model_render_flags = model_render_flags;
    copy_argb(&saved_model_draw_color, &model_material_color);
    saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
    saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
    model_render_flags |= this->radar_render_flags;
    set_chunk_material_override_pair(~NJD_FST_MASK, NJD_FST_IL);
    marker = player_marker_records;
    i = 0;
    do {
        if (marker->id != -1) {
            preburst_object_begin_part(this, (1ull << 32) | static_cast<uint32_t>(marker->id));
            set_constant_material(&marker->color);
            push_matrix();
            translate_matrix(0, marker->position.x, 0.0f, marker->position.z);
            rotate_matrix_y(0, marker->rot_y);
            scale_matrix(0, marker->scale, marker->scale, marker->scale);
            draw_ginja_object(this->player_marker_model);
            pop_matrix();
            set_constant_material(&chunk_material_color_half_alpha_f32);
            preburst_object_end();
        }
        i += 1;
        marker++;
    } while (i < ARRAY_COUNT(player_marker_records));
    chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
    chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
    copy_argb(&model_material_color, &saved_model_draw_color);
    model_render_flags = saved_model_render_flags;
}
