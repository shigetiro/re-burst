// sonar-override: psov3 .text:0x803278B0 seam
// A UvScrollBuffer's collect of a Ginja model, which its constructor calls for each model of the tree. When the first
// record of a list has the buffer's texture, the console sets that record's wraps to repeat in the model's bytes, and
// the buffer keeps each array of texture coordinates with a copy of them, which its offsets write from
// (UvScrollBuffer::apply_uv_offset). Here the repeat is a value for the models' seam, which the model's draws hand to
// the Ninja kit, and the seam keeps the model for the buffer (preburst_models_buffer_collected); nothing of the model
// is written. The buffer's entries and copy are still the game's, as its constructor sized them. The test of the
// records is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"

void collect_scroll_uv_entries(UvScrollBuffer *buffer, GinjaModel *model, s32 id) {
    u32 lists;
    GinjaVertexArray *e;
    s16 *q;
    s32 i;
    u16 n;
    u32 arrays;
    s32 first;
    lists = 0;
    if (model->primary != 0 && has_texture_scroll_entry(model->primary, (u16) id) == 1) {
        lists |= 1;
    }
    if (model->secondary != 0 && has_texture_scroll_entry(model->secondary, (u16) id) == 1) {
        lists |= 2;
    }
    if (lists != 0) {
        first = scroll_uv_entry_write_cursor == buffer->entries;
        arrays = 0;
        for (e = model->vertices; e != 0 && e->attribute != 0xFF; e++) {
            if (e->attribute == 5 || e->attribute == 6) {
                scroll_uv_entry_write_cursor->array = e;
                scroll_uv_entry_write_cursor->source = scroll_uv_coordinate_write_cursor;
                scroll_uv_entry_write_cursor++;
                arrays++;
                n = e->count;
                q = static_cast<s16 *>(e->data);
                for (i = 0; i < n; i++) {
                    *scroll_uv_coordinate_write_cursor++ = q[0];
                    *scroll_uv_coordinate_write_cursor++ = q[1];
                    q += 2;
                }
            }
        }
        preburst_models_buffer_collected(buffer, model, lists, arrays, first);
    }
}
