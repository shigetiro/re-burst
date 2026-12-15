// sonar-override: psov3 .text:0x802DCCA4 enhancement
// Commits any automatic shared-port split when advancing from Multi Mode Character Select into gameplay confirmation.
#include "preburst_seam.h"

void TAdMultiPlyChrSelectGC::update_exit() {
    multi_chr_select_serial_access_state = TAdEnterSerialAccessGC::get_serial_seed();
    switch (exit_action) {
    case EXIT_NONE:
        break;
    case EXIT_OPENING_MOVIE:
        set_opening_movie_purpose(OPENING_MOVIE_PURPOSE_NEW_CHARACTER);
        request_main_phase(MAIN_PHASE_OPENING_MOVIE);
        break;
    case EXIT_CONFIRM:
        preburst_coop_char_select_leave(0);
        collect_player_slots();
        TAdMultiChgGameModeGC::open_multi_confirm_scene();
        break;
    }
}
