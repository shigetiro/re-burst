// sonar-override: psov3 .text:0x803DF528 seam
// The light's load: the game's lines, its light object left in the slot of its bit for the draws
// (seam/lights.c), as GXLoadLightObjImm leaves it in the hardware's light registers.
#include "preburst_seam.h"

void load_gx_light_slot(s32 light) {
    assert_light_id(light);
    preburst_light_load(&gx_light_objects[light], light_slot_mask_table[light]);
}
