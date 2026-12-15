// sonar-override: psov3 .text:0x80263E40 change
// Online split-screen: check trade range using this->client_index rather than global local_client_id so each local
// player's main menu filters Trade accurately.
s32 TWindowMainMenu::filter_menu_entry(s16 *id, s32 *enabled) {
    TObjPlayer *player = get_player_by_client_id(this->client_index);
    CharacterAppearanceFields *p;
    s32 area;
    if (player == NULL) {
        return 0;
    }
    p = &player->appearance;
    if (p == NULL) {
        return 0;
    }
    *enabled = 1;
    area = get_current_floor_area();
    switch (*id) {
    case MAIN_MENU_ITEM_ACTION_PALETTE:
    case MAIN_MENU_ITEM_EQUIP:
    case MAIN_MENU_ITEM_MAG:
        if (area == AREA_LOBBY) {
            *enabled = 0;
        }
        break;
    case MAIN_MENU_ITEM_TRADE:
        if (get_main_phase() != MAIN_PHASE_ONLINE) {
            *id += 1;
            *enabled = 0;
        } else if (!is_trade_range_bit_set(this->client_index)) {
            *enabled = 0;
        }
        break;
    case MAIN_MENU_ITEM_QUEST:
        if (is_quest_active() != 1) {
            *enabled = 0;
        }
        break;
    case MAIN_MENU_ITEM_TECHNIQUE:
        if (p->classFlags & CLASS_FLAG_ANDROID) {
            return 0;
        }
        if (area == AREA_LOBBY || area == AREA_PIONEER2_EP1 || area == AREA_PIONEER2_EP2) {
            *id = MAIN_MENU_ITEM_TECHNIQUE_DISABLED;
        }
        break;
    case MAIN_MENU_ITEM_AREA_MAP:
        if (area == AREA_LOBBY || area == AREA_PIONEER2_EP1 || area == AREA_PIONEER2_EP2) {
            *enabled = 0;
        }
        break;
    case MAIN_MENU_ITEM_SIMPLE_MAIL:
        if (get_main_phase() != MAIN_PHASE_ONLINE && TLobby::get_short_mail_ctrl() <= 0) {
            *enabled = 0;
        }
        break;
    case MAIN_MENU_ITEM_QUIT:
        if (get_main_phase() == MAIN_PHASE_ONLINE) {
            *id = MAIN_MENU_ITEM_QUIT_ONLINE;
        }
        break;
    }
    if (*enabled == 0) {
        *id += 1;
    }
    return 1;
}
