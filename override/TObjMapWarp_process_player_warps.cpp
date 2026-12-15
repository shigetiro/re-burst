// sonar-override: psov3 .text:0x8019D250 change
// Online split-screen: restrict split-screen intra-map warp polling to local seats so remote players in slots 0..3
// never open local warp prompts or consume local pad input.
#include "online_split.h"

void TObjMapWarp::process_player_warps() {
    s32 i;
    TObjPlayer *t;
    s32 j;
    if (is_split_screen_active() == 1) {
        for (i = 0; i < ARRAY_COUNT(playerPopups); i++) {
            if (online_split_is_in_game() && !online_split_is_local_client(i)) {
                if (playerPopups[i] != NULL) {
                    playerPopups[i]->close();
                    playerPopups[i] = NULL;
                }
                continue;
            }
            if (!can_warp(i)) {
                if (playerPopups[i] != NULL) {
                    playerPopups[i]->close();
                    playerPopups[i] = NULL;
                }
            } else {
                if (playerPopups[i] != NULL) {
                    ((TObject *)playerPopups[i])->clear_update_suspension();
                    ((TObject *)playerPopups[i])->allow_rendering();
                }
                t = find_warp_player_in_range(this, i, this->warp_range);
                if (t != NULL) {
                    this->open_confirm_window(t->get_entity_id());
                    if (t->is_target_valid() && this->is_choice_confirmed_by(t->get_controller_port()) != 0) {
                        for (j = 0; j < ARRAY_COUNT(destinations); j++) {
                            if (test_player_body_overlap_at(this, t, &destinations[j]) == 0) {
                                ActiveClientScope scope(t->get_entity_id());
                                send_6x55_intra_map_warp(t->get_entity_id(), &destinations[j], this->set_params[0]);
                            }
                        }
                    }
                } else {
                    this->closePlayerWindow(i);
                }
            }
        }
        return;
    }
    if (!is_warp_enabled()) {
        if (this->menu_window != NULL) {
            this->menu_window->close();
            this->menu_window = NULL;
        }
    } else {
        TObjPlayer *t2;
        s32 j2;
        if (this->menu_window != NULL) {
            this->menu_window->clear_update_suspension();
            this->menu_window->allow_rendering();
        }
        t2 = find_warp_player_in_range(this, local_client_id, this->warp_range);
        if (t2 != NULL) {
            this->open_confirm_window(local_client_id);
            if (t2->is_target_valid() && this->is_choice_confirmed_by(t2->get_controller_port()) != 0) {
                for (j2 = 0; j2 < ARRAY_COUNT(destinations); j2++) {
                    if (test_player_body_overlap_at(this, t2, &destinations[j2]) == 0) {
                        send_6x55_intra_map_warp(t2->get_entity_id(), &destinations[j2], this->set_params[0]);
                    }
                }
            }
        } else {
            this->close_menu();
        }
    }
}
