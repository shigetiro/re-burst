// sonar-override: psov3 .text:0x8023DC68 seam
// A Ginja model's texture slot, which writes the texture parameters of its two lists' first records: when one of them
// would change, the model is marked written for the models' seam (preburst_models_written) before the write, and its
// tree's draws take the game's own path until a step draws such writes as values. A slot the parameters already hold
// writes nothing, and the model stays drawn as bound. Everything else is the game's.
#include "preburst_seam.h"

// Whether set_material_texture_slot would change a texture parameter of the record at draw.
static bool texture_slot_changes(const GinjaDrawRecord *draw, u32 slot) {
    if (draw == NULL) {
        return false;
    }
    const GinjaParameter *p = draw->parameters;
    for (u32 i = 0; i < draw->parameter_count; i++, p++) {
        if (p->kind == 8 && (p->value & 0x1FFF) != (slot & 0x1FFF)) {
            return true;
        }
    }
    return false;
}

void set_ginja_model_texture_slot(GinjaModel *model, u32 slot) {
    if (texture_slot_changes(model->primary, slot) || texture_slot_changes(model->secondary, slot)) {
        preburst_models_written(model);
    }
    if (model->primary != NULL) {
        set_material_texture_slot(model->primary, slot);
    }
    if (model->secondary != NULL) {
        set_material_texture_slot(model->secondary, slot);
    }
}
