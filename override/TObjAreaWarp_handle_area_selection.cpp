// sonar-override: psov3 .text:0x8019CAB0 change
// Online split-screen: poll area warps only for local seats (using each player's controller port rather than raw
// client_id) so mixed local + remote parties handle warps cleanly for arbitrary server slots.
#include "online_split.h"

void TObjAreaWarp::handle_area_selection() {
    s32 found;
    s32 i;
    TObjPlayer *t;
    if (!is_warp_enabled()) {
        if (menu_window != NULL) {
            menu_window->close();
            menu_window = NULL;
        }
    } else {
        if (menu_window != NULL) {
            menu_window->clear_update_suspension();
            menu_window->allow_rendering();
        }
        if (is_split_screen()) {
            found = 0;
            if (party_check != NULL) {
                party_check->update_visibility();
                if (party_check->get_all_in_range() == 0) {
                    this->close_menu();
                    return;
                }
            }
            if (online_split_is_in_game()) {
                const s32 count = online_split_seat_count();
                for (i = 0; i < count; i++) {
                    const s32 cid = online_split_seat_to_client(i);
                    if (cid < 0) {
                        continue;
                    }
                    t = find_warp_player_in_range(this, cid, warp_range);
                    if (t != NULL) {
                        found = 1;
                        if (party_check != NULL) {
                            this->open_confirm_window(party_check->find_active_player());
                        } else {
                            this->open_confirm_window(t->get_entity_id());
                        }
                        if (this->is_choice_confirmed_by(t->get_controller_port()) != 0) {
                            this->close_menu();
                            this->confirm_area_transfer(t);
                            break;
                        }
                    }
                }
            } else {
                for (i = 0; i < 4; i++) {
                    t = find_warp_player_in_range(this, i, warp_range);
                    if (t != NULL) {
                        found = 1;
                        if (party_check != NULL) {
                            this->open_confirm_window(party_check->find_active_player());
                        } else {
                            this->open_confirm_window(t->get_entity_id());
                        }
                        if (this->is_choice_confirmed_by(i) != 0) {
                            this->close_menu();
                            this->confirm_area_transfer(t);
                        }
                    }
                }
            }
            if (found == 0) {
                this->close_menu();
            }
        } else {
            TObjPlayer *t2 = find_warp_player_in_range(this, local_client_id, warp_range);
            if (t2 != NULL) {
                this->open_confirm_window(local_client_id);
                if (this->is_choice_confirmed_by(t2->get_controller_port()) != 0) {
                    this->close_menu();
                    this->confirm_area_transfer(t2);
                }
            } else {
                this->close_menu();
            }
        }
    }
}
