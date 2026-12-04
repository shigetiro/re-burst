// sonar-override: psov3 .text:0x803E3F2C seam
// A chunk's polygon list walked for the draws the chunk draws' seam leaves to the game's lines (preburst_chunk_leaf):
// the game's lines, without the texture coordinate generation GX kept for texture coordinate 0 before each strip type.
// No seam draws these strips yet: each draw function counts them as left (preburst_draw_left), and a seam that draws
// one takes the strip type's coordinates from its own record (the environment strips' normals through TEXMTX4, the
// others their texture coordinates as given), as the chunk draws' seam does for the chunks it draws.
#include "preburst_seam.h"

void dispatch_chunk_polygon_list(s16 *list, ChunkCachedVertex *vertex_buffer) {
    struct CommandState {
        s16 wire;
        int header;
    } state;
    s32 type;
    u32 strip_size;  // shorts after the size word, strip_info included
    s32 strip_info;  // [UserOffset(2)|nbStrip(14)]
    u32 changed;

    while ((state.header = (state.wire = *list++)) != NJD_CE) {
        s16 decoded = (s16)(state.header & 0xFF);
        type = decoded;
        if (type < NJD_TINYOFF) {
            switch (type) {
            case NJD_CB_BA:
                set_chunk_blend(state.header);
                break;
            case NJD_CB_CP:
                chunk_polygon_list_cache[(s16)((state.header >> 8) & 0xFF)] = list;
                chunk_polygon_cache_pending[0]++;
                return;
            case NJD_CB_DP:
                dispatch_chunk_polygon_list(chunk_polygon_list_cache[(s16)((state.header >> 8) & 0xFF)], vertex_buffer);
                chunk_polygon_cache_pending[0]--;
                break;
            }
        } else if (type < NJD_MATOFF) {
            apply_chunk_texture_command(state.header, *list);
            list++;
        } else if (type < NJD_STRIPOFF) {
            s32 size = (s16)*list++;
            set_chunk_blend(state.header);
            submit_chunk_material_color(state.header, list);
            list += size;
        } else {
            strip_size = *(u16 *)list++;
            strip_info = (s16)*list++;
            if ((u32)(model_render_flags & 0x800) != 0) {
                struct MaskWord {
                    s16 value;
                } masked;
                masked.value = state.wire;
                masked.value &= chunk_polygon_flags_and_mask;
                masked.value |= chunk_polygon_flags_or_mask;
                state.header = masked.value;
            }
            state.header = (s16)(state.header >> NJD_FST_SHIFT);
            changed = state.header ^ chunk_previous_strip_flags;
            changed |= chunk_strip_dirty_flags;
            chunk_previous_strip_flags = state.header;
            chunk_strip_dirty_flags = 0;
            if (changed & (NJD_FST_IL >> NJD_FST_SHIFT)) {
                set_strip_lighting_chan_ctrl(state.header);
            }
            switch (type) {
            case NJD_CS:
                if (state.header & (NJD_FST_ENV >> NJD_FST_SHIFT)) {
                    set_chunk_blend_depth_mode(state.header, 1);
                    setup_chunk_tev_stages();
                    draw_strip_pos_normal(list, vertex_buffer, strip_info);
                } else {
                    set_chunk_blend_depth_mode(state.header, 0);
                    setup_tev_passclr();
                    draw_strip_list_pos_nrm(list, vertex_buffer, strip_info);
                }
                break;
            case NJD_CS_UVN:
            case NJD_CS_UVH:
                set_chunk_blend_depth_mode(state.header, 1);
                if (state.header & (NJD_FST_ENV >> NJD_FST_SHIFT)) {
                    setup_chunk_tev_stages();
                    draw_triangle_strips(list, vertex_buffer, strip_info);
                } else if (chunk_has_vertex_colors != 0) {
                    setup_chunk_tev_stages();
                    draw_chunk_color_tex_strips(list, vertex_buffer, strip_info, type == NJD_CS_UVH);
                } else {
                    setup_chunk_tev_stages();
                    draw_chunk_textured_strips(list, vertex_buffer, strip_info, type == NJD_CS_UVH);
                }
                break;
            }
            list += strip_size - 1;
        }
    }
}
