// sonar-override: psov3 .text:0x8009B1B0 seam
// The game stores a material's diffuse colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store32, seam/models.cpp): the console's word at the console's offset,
// its bytes kept as values that the model's draws take (sl_ninja_list_write); no model byte is written. Everything
// else is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TObjEneMe1CanadinLeader::apply_model_color() {
    preburst_models_store32(canadin_leader_node3_diffuse, core_color_packed);
    preburst_models_store32(canadin_leader_node2_diffuse, core_color_packed);
}
