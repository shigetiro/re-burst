// sonar-override: psov3 .text:0x8003688C seam
// The joint's two materials lie in the shell's chunk polygon lists, which no draw on the kit reads; the game views
// them as TBoss2JointMaterial and stores the body's diffuse colour, its strip's use-alpha flag and its material
// chunk's head, and masks the rim's diffuse colour. Each store and the rim's read are the models' seam's
// (preburst_models_store32, _store16, _load16 and _load32, seam/models.cpp): the console's bytes at the console's
// offsets, kept as values that the models' draws take (sl_ninja_list_write), and read back as the console reads them;
// no model byte is written. Everything else is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TBoss2Joint::apply_flash_color() {
    u32 c;
    TBoss2JointMaterial *mat;
    u32 low_mask = ~0xFF000000;
    if (joint_flags & SHELL_BROKEN) {
        c = color;
        mat = body_material;
        preburst_models_store32(&mat->diffuse,
                                ((((c >> 16) & low_mask) | ((c << 16) & 0xFF000000)) & ~0xFF0000) | ((c << 16) & 0xFF0000));
        preburst_models_store16(&mat->strip_head, preburst_models_load16(&mat->strip_head) | NJD_FST_UA);
        preburst_models_store16(&((s16 *)mat)[-2], 0x2517);
        preburst_models_store32(&rim_material->diffuse,
                                (preburst_models_load32(&rim_material->diffuse) & ~0xFF00) | ((color >> 16) & 0xFF00));
        return;
    }
    c = color;
    mat = body_material;
    preburst_models_store32(&mat->diffuse,
                            ((((c >> 16) & low_mask) | ((c << 16) & 0xFF000000)) & ~0xFF0000) | ((c << 16) & 0xFF0000));
    preburst_models_store16(&mat->strip_head, preburst_models_load16(&mat->strip_head) & ~NJD_FST_UA);
    preburst_models_store16(&((s16 *)mat)[-2], 0x2517);
    preburst_models_store32(&rim_material->diffuse, preburst_models_load32(&rim_material->diffuse) | 0xFF00);
}
