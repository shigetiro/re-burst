// sonar-override: psov3 .text:0x8023FBBC portability
// The game reads each bank's range through the console's address of sound_effect_bank_range_routes, as an offset
// from sound_bank_file_sizes (0x728, 0x744, 0x79C and 0x7F4, the routes' four tables), and each route as a 4-byte
// pointer. A host lays its data out as it chooses and its pointers at its own width, so the routes are read here by
// their names. Everything else is the game's.
s32 resolve_sound_effect_bank(SoundControlState *owner, s32 kind, s32 bank, s32 index) {
    s32 result = -1;
    SoundEffectRange *r = NULL;
    switch (kind) {
    case 0:
        switch (bank) {
        case 0:
        case 1:
        case 2:
        case 5:
            r = sound_effect_bank_range_routes.common[bank];
            break;
        case 3:
            if (owner->group_state >= 0 && owner->group_state < 22) {
                r = sound_effect_bank_range_routes.area_effects[owner->group_state];
            }
            break;
        case 4:
            if (owner->group_state >= 0 && owner->group_state < 22) {
                r = sound_effect_bank_range_routes.area_backgrounds[owner->group_state];
            }
            break;
        case 6:
            if (owner->group_state >= 0 && owner->group_state < 22) {
                r = sound_effect_bank_range_routes.extra_effects[owner->group_state];
            }
            break;
        }
        break;
    }
    if (r != NULL && index >= 0 && index <= r->end - r->start) {
        result = index + r->start;
    }
    return result;
}
