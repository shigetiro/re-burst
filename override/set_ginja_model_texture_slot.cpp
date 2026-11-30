// sonar-override: psov3 .text:0x8023DC68 seam
// A Ginja model's texture slot, which the console writes into the texture parameters of its two lists' first records,
// where a draw then reads it. Here the slot is a value for the models' seam (preburst_models_ginja_slot), given when
// a parameter would change; the model's draws hand it to the Ninja kit. The game's write of the parameters stays, as
// the game reads them back (has_texture_scroll_entry); no draw reads them. A slot the parameters already hold gives
// nothing, and the model is drawn as bound. Nothing retires it: it is the seam of a write into a model.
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
        preburst_models_ginja_slot(model, (model->primary != NULL ? 1u : 0u) | (model->secondary != NULL ? 2u : 0u),
                                   slot);
    }
    if (model->primary != NULL) {
        set_material_texture_slot(model->primary, slot);
    }
    if (model->secondary != NULL) {
        set_material_texture_slot(model->secondary, slot);
    }
}
