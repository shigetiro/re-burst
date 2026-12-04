// sonar-override: psov3 .text:0x803E44D4 seam
// The chunk draws' leaf, which the chunk draws' seam takes (seam/chunk.cpp): each model the game's walk draws is handed
// over with the game's current matrix, its draw state and chunk_vertex_cache_flags, and the seam marks its node drawn
// for the tree's one draw on the Ninja kit, reading nothing of the model. The game's own lines run only for a draw the
// seam leaves to them, a blended tree with no morph or a shape motion's (step 17g), whose strips the strips' seams
// count as left undrawn (preburst_draw_left). Where it records the cache's sizes (bit 0 of chunk_vertex_cache_flags),
// the original falls off its end and returns what r3 last held, which transform_chunk_object_tree reads: under a node's
// flag 0x100, a result other than 0 skips the node's children. C++ makes that path undefined, which a host's optimizer
// may drop, so it returns 0 here, as the other path does.
#include "preburst_seam.h"

s32 draw_chunk_vertices_cached(void* arg) {
    NJS_CNK_MODEL* model = (NJS_CNK_MODEL*)arg;
    ChunkCachedVertex *cache;
    s32 count = 0;
    if (chunk_render_flags & 4) return 0;
    {
        const preburst_chunk_state state = {
            model_render_flags, chunk_render_flags, ginja_draw_flags,
            {model_material_color.r, model_material_color.g, model_material_color.b, model_material_color.a},
            material_alpha_compare_reference, (u16)chunk_polygon_flags_and_mask, (u16)chunk_polygon_flags_or_mask,
            current_render_context != NULL ? current_render_context->textures : NULL};
        if (preburst_chunk_leaf(model, *current_matrix, &state, chunk_vertex_cache_flags,
                                chunk_vertex_cache_state != NULL ? &chunk_vertex_cache_state->index : NULL))
            return 0;
    }
    chunk_has_vertex_colors = 0;
    cache = chunk_vertex_cache_buffer;
    if (chunk_vertex_cache_flags & 4) {
        if (chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].bytes != 0) {
            memmove(chunk_vertex_cache_buffer, chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].vertices, chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].bytes);
        }
        chunk_vertex_cache_state->index++;
    } else if (model->vertex_list != NULL) {
        count = dispatch_chunk_vertex_list((u32 *)model->vertex_list, chunk_vertex_cache_buffer);
    }
    if (chunk_vertex_cache_flags & 1) {
        if (chunk_vertex_cache_state) {
            if (chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].vertices == 0) {
                if (count) {
                    chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].vertices = xmalloc(count << 5);
                    chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].bytes = count << 5;
                }
            } else {
                OSReport(chunk_memory_assert_message);
            }
            chunk_vertex_cache_state->index++;
        }
        return 0;
    } else {
        if (chunk_vertex_cache_flags & 2) {
            if (count) memmove(chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].vertices, chunk_vertex_cache_buffer, count << 5);
            chunk_vertex_cache_state->index++;
        }
        if (model->polygon_list) dispatch_chunk_polygon_list(model->polygon_list, cache);
        return 0;
    }
}
