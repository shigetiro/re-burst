// sonar-override: psov3 .text:0x803E44D4 portability
s32 TObjPlayer::draw_chunk_vertices_cached(void* arg) {
    ChunkModel_803E44D4* model = (ChunkModel_803E44D4*)arg;
    saddr cache;
    s32 count = 0;
    if ((u32)chunk_render_flags & 4) return 0;
    chunk_has_vertex_colors = 0;
    cache = chunk_vertex_cache_buffer;
    if (lbl_805D77E4 & 4) {
        if (chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].bytes != 0) {
            memmove((void*)chunk_vertex_cache_buffer, chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].vertices, chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].bytes);
        }
        chunk_vertex_cache_state->index++;
    } else if (model->vertices != 0) {
        count = dispatch_chunk_vertex_list(model->vertices, chunk_vertex_cache_buffer);
    }
    if (lbl_805D77E4 & 1) {
        if (chunk_vertex_cache_state) {
            if (chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].vertices == 0) {
                if (count) {
                    chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].vertices = xmalloc(count << 5);
                    chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].bytes = count << 5;
                }
            } else {
                OSReport(lbl_804FC810);
            }
            chunk_vertex_cache_state->index++;
        }
        // The console returns whatever r3 held here; no caller reads the result.
        return 0;
    } else {
        if (lbl_805D77E4 & 2) {
            if (count) memmove(chunk_vertex_cache_state->buffers[chunk_vertex_cache_state->index].vertices, (void*)chunk_vertex_cache_buffer, count << 5);
            chunk_vertex_cache_state->index++;
        }
        if (model->polygons) dispatch_chunk_polygon_list(model->polygons, cache);
        return 0;
    }
}
