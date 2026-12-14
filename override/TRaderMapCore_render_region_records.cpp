// sonar-override: psov3 .text:0x801FAAEC interpolation
// Minimap room tiles, each record marked as its own keyed sub-part of the radar backdrop map (seam/objects.cpp,
// preburst_object_begin_part): newly discovered rooms clear bit 0 of flags and enter the draw list mid-floor, so
// drawing every room tile under the single TRaderMapCore owner shifts sl_owner_id ordinals whenever an earlier room is
// uncovered. Everything else is the game's. Nothing in the decompilation retires it: the marks are the presenter's,
// which the console has not.
#include "preburst_seam.h"

void TRaderMapCore::render_region_records(radar_view_mode_id mode) {
    TRaderMapCore *core = this;
    RadarRegion *r;
    s32 i;
    (void)mode;
    saved_model_render_flags = model_render_flags;
    copy_argb(&saved_model_draw_color, &model_material_color);
    saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
    saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
    model_render_flags |= core->radar_render_flags;
    set_chunk_material_override_pair(~NJD_FST_MASK, NJD_FST_UA | NJD_FST_IL);
    if (floor_map_resource->textures != NULL) {
        set_texture_list(floor_map_resource->textures);
    }
    i = 0;
    {
        RadarBackdropColor c = radar_map_backdrop_color;
        r = floor_map_resource->regions;
        for (; i < floor_map_resource->count; i++, r++) {
            if (!(r->flags & 1)) {
                preburst_object_begin_part(floor_map_resource, static_cast<uint64_t>(static_cast<uint32_t>(i)));
                r->fade += 0.08f;
                if (r->fade > core->alpha_limit) {
                    r->fade = core->alpha_limit;
                }
                c.r = r->fade;
                set_constant_material((const NJS_ARGB *)(((f32 *)&c)));
                push_matrix();
                translate_matrix(0, r->x, r->y, r->z);
                rotate_matrix_zyx(0, r->angles[0], r->angles[1], r->angles[2]);
                draw_ginja_model(r->model->ginja_model);
                pop_matrix();
                set_constant_material(&chunk_material_color_half_alpha_f32);
                preburst_object_end();
            }
        }
    }
    chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
    chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
    copy_argb(&model_material_color, &saved_model_draw_color);
    model_render_flags = saved_model_render_flags;
}
