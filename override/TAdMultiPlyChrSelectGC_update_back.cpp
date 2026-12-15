// sonar-override: psov3 .text:0x802DCD14 enhancement
// Restores shared Player 1 seating when immediately backing out of Multi Mode Character Select to Game Mode Select.
#include "online_split.h"
#include "preburst_seam.h"

void TAdMultiPlyChrSelectGC::update_back() {
    reset_slot_selections();
    online_split_reset_party();
    switch (this->mode) {
    case MODE_SELECT:
        if (get_chr_select_state() != 0) {
            TAdMultiChgGameModeGC::open_multi_chg_game_mode_scene();
            return;
        }
        preburst_coop_char_select_leave(1);
        TAdMultiChgGameModeGC::open_select_game_mode_scene();
        return;
    case MODE_SAVE:
        TAdMultiChgGameModeGC::open_time_set_scene();
        return;
    case MODE_CHANGE:
        TAdMultiChgGameModeGC::open_multi_chg_game_mode_scene();
        return;
    }
}
