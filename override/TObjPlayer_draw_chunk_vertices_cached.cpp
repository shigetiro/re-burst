// sonar-override: psov3 .text:0x803E44D4 portability
// Where it records the cache's sizes (bit 0 of chunk_vertex_cache_flags), the original falls off its end and returns
// what r3 last held, which no caller reads. C++ makes that path undefined, which a host's optimizer may drop, so it
// returns 0 here. Each model it draws is counted for the models' seam, which counts those nothing bound at their load
// (seam/models.cpp). Everything else is the game's.
#include "preburst_seam.h"

s32 draw_chunk_vertices_cached(void* arg) {
    NJS_CNK_MODEL* model = (NJS_CNK_MODEL*)arg;
    ChunkCachedVertex *cache;
    s32 count = 0;
    if (chunk_render_flags & 4) return 0;
    preburst_models_drawn(model, 0);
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
