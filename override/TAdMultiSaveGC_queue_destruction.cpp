// sonar-override: psov3 .text:0x802FF14C change
// Online split-screen: after TAdMultiSaveGC finishes writing all N characters on Quit from Online Split-Screen, clear
// the online split party state and return to the Title sequence (MAIN_PHASE_TIME_SET) rather than offline multi mode.
#include "online_split.h"
#include "pso/ui/keyboard/SystemBootInit.h"

void TAdMultiSaveGC::queue_destruction(TObject *fade) {
    fade->queue_destruction();
    if (online_split_is_active() || online_split_is_requested()) {
        online_split_set_requested(0);
        request_main_phase(MAIN_PHASE_TIME_SET);
        return;
    }
    TAdMultiChgGameModeGC::open_multi_chg_game_mode_scene();
}
