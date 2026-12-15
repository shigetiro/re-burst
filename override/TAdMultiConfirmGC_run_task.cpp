// sonar-override: psov3 .text:0x802FF87C change
// Online split-screen: when confirming a 2-4P party under Online Game (get_data() == 0), prepare the online
// split-screen seat map and proceed to the Hunter's License agreement & server selection flow.
#include "online_split.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"

void TAdMultiConfirmGC::run_task() {
    u32 j;
    u32 i;
    switch (this->state) {
    case STATE_START:
        this->state = STATE_REQUEST_PLAYER_MODELS;
        break;
    case STATE_REQUEST_PLAYER_MODELS:
        for (i = 0; i < ARRAY_COUNT(players); i++) {
            if (players[i] != NULL) {
                players[i]->request_state(TAdChrSelPlayerGC::STATE_LOAD + 1);
            }
        }
        this->state = STATE_WAIT_PLAYER_MODELS;
        break;
    case STATE_WAIT_PLAYER_MODELS:
        i = 1;
        for (j = 0; j < this->count; j++) {
            if (players[j] != NULL && !is_player_model_shown(players[j])) {
                i = 0;
                break;
            }
        }
        if ((s32)i == 1) {
            for (i = 0; i < this->count; i++) {
                if (players[i] != NULL) {
                    enable_spin_model(players[i]);
                    reset_animation_ticks(players[i]);
                }
            }
            this->state = STATE_WAIT_CONFIRM;
        }
        break;
    case STATE_WAIT_CONFIRM:
        if (ok->multi_confirm_cancel_requested() != 0) {
            online_split_reset_party();
            TAdMultiChgGameModeGC::open_multi_ply_chr_select_scene();
        } else if (ok->are_all_entries_finished()) {
            if (TAdSinglePlyChrSelectGC::get_data() == 0) {
                online_split_set_requested(1);
                online_split_prepare_party_from_select();
                TAdMultiChgGameModeGC::open_lic_agreement_scene();
            } else {
                online_split_set_requested(0);
                TAdMultiChgGameModeGC::open_multi_sel_game_mode_scene();
            }
        }
        break;
    }
}
