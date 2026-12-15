// sonar-override: psov3 .text:0x80279444 change
// Online split-screen: route Quit Game (whether triggered in-game or from the full-screen Lobby) through multi-seat
// character capture and MAIN_PHASE_MULTI_SAVE so all N local characters save cleanly.
#include "online_split.h"

void init_char_select(TObject *) {
    if (is_split_screen() || online_split_is_active()) {
        TAdSinglePlyChrSelectGC::setup_player_battle_ctrls();
        request_main_phase(MAIN_PHASE_MULTI_SAVE);
        return;
    }
    TAdSinglePlyChrSelectGC::init();
    set_queued_main_phase(MAIN_PHASE_TIME_SET);
    request_main_phase(MAIN_PHASE_CHAR_SELECT);
}
