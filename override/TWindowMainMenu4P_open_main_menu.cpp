// sonar-override: psov3 .text:0x802889A8 change
// Online split-screen: expose online-essential menu entries (Quest, Area Map, Trade, Chat/Log/Guild Card/Mail,
// Quit Online) inside TWindowMainMenu4P when playing online while keeping offline 4P menus unchanged.
#include "pso/system/GameModeQueries.h"
#include "pso/ui/keyboard/SystemBootInit.h"

void TWindowMainMenu4P::open_main_menu() {
    u8 *player;
    if (!(this->menu_flags & 1)) {
        player = (u8 *)get_player_by_client_id(client_index);
        if (player != NULL) {
            const s32 is_android = ((TObjPlayer *)player)->is_android();
            if (get_main_phase() == MAIN_PHASE_ONLINE) {
                this->open(is_android ? main_menu_1p_android_entries : main_menu_1p_entries);
            } else {
                this->open(is_android ? main_menu_4p_android_entries : main_menu_4p_entries);
            }
            this->on_menu_opened();
        }
    }
}
