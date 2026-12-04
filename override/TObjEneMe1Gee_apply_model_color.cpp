// sonar-override: psov3 .text:0x800CB684 seam
// The game stores a material's diffuse colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store32, seam/models.cpp): the console's word at the console's offset,
// its bytes kept as values that the model's draws take (sl_ninja_list_write); no model byte is written. Everything
// else is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TObjEneMe1Gee::apply_model_color() {
    if (gee_node4_diffuse != NULL) {
        preburst_models_store32(gee_node4_diffuse, this->core_color_packed);
    }
}
