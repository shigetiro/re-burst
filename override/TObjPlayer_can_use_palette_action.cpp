// sonar-override: psov3 .text:0x801D8044 portability
// The check of a palette action, as the game's own, with is_trap_stock_empty's bool read as a bool. The unit declares
// the function as returning s32 (TPlyDispConfigSmth.cpp, before the class's members) and tests the word; its definition
// returns bool (TObjPlayer.cpp). On the console the callee's 0 or 1 filled r3, so the word tested was the value; on the
// host a bool's return leaves the upper bits of its register as they were, and the word may be nonzero for false. The
// unit's declaration stands, so each call goes through the definition's own type. Found by GCC's LTO link
// (-Wlto-type-mismatch, tests/declarations.toml); retired when the unit declares the function as TObjPlayer.cpp defines
// it.
s32 TObjPlayer::can_use_palette_action(u8 kind, u8 arg) {
    TItemData item;
    TItem *w;
    switch (kind) {
    case 0:
        return 0;
    case 1:
        return 1;
    case 2:
        if (arg == 2) {
            w = get_equipped_weapon();
            if (w != NULL) {
                if (weapon_has_extra_attack((TItemWeapon *)w) == 0) {
                    return 0;
                }
            } else {
                return 0;
            }
        }
        if (is_controls_locked() != 0) {
            return 1;
        }
        break;
    case 3:
        if (validate_and_clear_slot(&technique_state, arg) != 0) {
            return 0;
        }
        if (is_controls_locked() != 0) {
            return 1;
        }
        break;
    case 4:
        item.init();
        item.data1.data_u8[0] = 3;
        switch (arg) {
        case 0:
            item.data1.data_u8[1] = 0;
            item.data1.data_u8[2] = 0;
            break;
        case 1:
            item.data1.data_u8[1] = 0;
            item.data1.data_u8[2] = 1;
            break;
        case 2:
            item.data1.data_u8[1] = 0;
            item.data1.data_u8[2] = 2;
            break;
        case 3:
            if (is_android() != 0) {
                return 0;
            }
            item.data1.data_u8[1] = 1;
            item.data1.data_u8[2] = 0;
            break;
        case 4:
            if (is_android() != 0) {
                return 0;
            }
            item.data1.data_u8[1] = 1;
            item.data1.data_u8[2] = 1;
            break;
        case 5:
            if (is_android() != 0) {
                return 0;
            }
            item.data1.data_u8[1] = 1;
            item.data1.data_u8[2] = 2;
            break;
        case 6:
            if (is_android() != 0) {
                return 0;
            }
            item.data1.data_u8[1] = 6;
            item.data1.data_u8[2] = 0;
            break;
        case 7:
            if (is_android() != 0) {
                return 0;
            }
            item.data1.data_u8[1] = 6;
            item.data1.data_u8[2] = 1;
            break;
        case 8:
            item.data1.data_u8[1] = 3;
            break;
        case 9:
            item.data1.data_u8[1] = 4;
            break;
        case 10:
            item.data1.data_u8[1] = 5;
            break;
        case 11:
            item.data1.data_u8[1] = 7;
            break;
        case 12:
            if (is_android() != 0) {
                return 0;
            }
            item.data1.data_u8[1] = 8;
            break;
        }
        if (arg < 0xd || arg > 0x10) {
            if (inventory_objects->set_mode_and_refresh_object(&item) == 0) {
                return 0;
            }
        } else {
            if (is_boss_area() != 0) {
                return 0;
            }
            switch (arg) {
            case 0xd:
                if (reinterpret_cast<bool (*)(TObjPlayer *, s32)>(is_trap_stock_empty)(this, 0) != 0) {
                    return 0;
                }
                if (TWindowCtrl::is_client_countdown_done(get_entity_id()) == 0) {
                    return 0;
                }
                break;
            case 0xe:
                if (reinterpret_cast<bool (*)(TObjPlayer *, s32)>(is_trap_stock_empty)(this, 1) != 0) {
                    return 0;
                }
                if (TWindowCtrl::is_client_countdown_done(get_entity_id()) == 0) {
                    return 0;
                }
                break;
            case 0xf:
                if (reinterpret_cast<bool (*)(TObjPlayer *, s32)>(is_trap_stock_empty)(this, 2) != 0) {
                    return 0;
                }
                if (TWindowCtrl::is_client_countdown_done(get_entity_id()) == 0) {
                    return 0;
                }
                break;
            case 0x10:
                if (reinterpret_cast<bool (*)(TObjPlayer *, s32)>(is_trap_stock_empty)(this, 3) != 0) {
                    return 0;
                }
                if (TWindowCtrl::is_client_countdown_done(get_entity_id()) == 0) {
                    return 0;
                }
                break;
            }
        }
        if (is_controls_locked() != 0) {
            return 1;
        }
        break;
    case 5:
        if ((s8)photon_blast_gauge.get_blast_level(arg) == (s8)get_empty_action_entry()) {
            return 0;
        }
        break;
    case 7:
        return 1;
    }
    return is_palette_entry_displayable(kind, arg) ? 1 : 0;
}
