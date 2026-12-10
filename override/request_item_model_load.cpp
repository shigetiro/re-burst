// sonar-override: psov3 .text:0x8011029C portability
// Item model load slot request: matches TItemLoad.cpp on desktop and bounds the scan to the allocated item model slots
// on Dreamcast.
#if defined(__DREAMCAST__)
#include <dolphin/os/OSAlloc.h>
#endif

s32 request_item_model_load(u8 *item) {
    ItemPmtHeader *parm;
    s32 model;
    s32 texture;
    s32 i;
    if (item != NULL) {
        parm = (ItemPmtHeader *)lookup_item_pmt_record(item);
        if (parm != NULL) {
            model = parm->model;
            texture = parm->texture;
            if (model != -1 && texture != -1) {
                model += item_class_model_offsets[item[0]];
                texture += item_class_texture_offsets[item[0]];
                if (TItemLoad::model_load_task_root != NULL && TItemLoad::model_slot_in_use != NULL) {
#if defined(__DREAMCAST__)
                    s32 max_slots = (item_load_model_buffer != NULL)
                                        ? (s32)(OSReferentSize(item_load_model_buffer) / ITEM_MODEL_SLOT_SIZE)
                                        : 0;
                    if (max_slots > ITEM_MODEL_SLOT_COUNT)
                        max_slots = ITEM_MODEL_SLOT_COUNT;
#else
                    const s32 max_slots = ITEM_MODEL_SLOT_COUNT;
#endif
                    for (i = 0; i < max_slots; i++) {
                        if (TItemLoad::model_slot_in_use[i] == 0) {
                            TItemLoad::model_slot_in_use[i] = 1;
                            new TItemModelLoadTask(TItemLoad::model_load_task_root, i, model, texture);
                            return i;
                        }
                    }
                }
            }
        }
    }
    return -1;
}
