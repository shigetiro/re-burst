// sonar-override: psov3 .text:0x8010F2AC portability
// A model's slot in the item loader's buffer is the host's, PREBURST_ITEM_MODEL_SLOT_BYTES, not the console's 0x2C00,
// as TItemLoad::alloc_all_models sizes the buffer (override/TItemLoad_alloc_all_models.cpp). Everything else is the
// game's. Retired with that override, when pso-decomp names the slot's size once in TItemLoad.h.
#include "preburst_seam.h"

void TItemModelLoadTask::run_task() {
    s32 i;

    switch (state) {
    case 1:
        if ((item_model_chunk_loader != NULL) && (item_texture_archive_loader != NULL)) {
            item_model_chunk_loader->start_load_with_id(item_load_model_buffer + slot * PREBURST_ITEM_MODEL_SLOT_BYTES,
                                                        model_index);
            state = 2;
        }
        return;
    case 2:
        if (item_model_chunk_loader->is_loaded() == 1) {
            for (i = 0; i != 4; i++) {
                resource.models[i] = item_model_chunk_loader->get_model(i);
            }
            resource.texlist = item_model_chunk_loader->get_texlist();
            resource.motion = item_model_chunk_loader->get_motion();
            if (resource.texlist != NULL) {
                state = 3;
                item_texture_archive_loader->begin_load_if_pending(resource.texlist, texture_index);
                return;
            }
            state = 0;
            return;
        }
        break;
    case 3:
        if (item_texture_archive_loader->is_loaded() == 1) {
            state = 0;
        }
        break;
    }
}
