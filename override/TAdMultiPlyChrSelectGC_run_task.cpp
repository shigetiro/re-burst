// sonar-override: psov3 .text:0x802DF114 enhancement
// Poll shared-port hot-plug co-op splitting and overlay close debounce, keep Player 1 active when only 1 controller is
// connected, and display a clear actionable guide bar using pointer-stable string literals for TAdGuideTxtGC.
#include "preburst_seam.h"

void TAdMultiPlyChrSelectGC::run_task() {
    static const char k_guide_browse_l0[] = "Connect Controller 2 to join. P1 can browse or create.";
    static const char k_guide_browse_ui_l1[] = "Press Start for Players Setup, or B to go back.";
    static const char k_guide_browse_plain_l1[] = "Press B to go back.";
    static const char k_guide_ready_l0[] = "Player 1 ready. Connect Controller 2 to join.";
    static const char k_guide_ready_ui_l1[] = "Press Start for Players Setup, or B to cancel P1.";
    static const char k_guide_ready_plain_l1[] = "Press B to cancel Player 1.";
    TAdMultiChgGameModeGC::set_default_camera();
    if (this->mode != MODE_SAVE) {
        preburst_coop_char_select_poll(count_ready());
    }
    this->controllers_ready = 1;
    if (this->mode != MODE_SAVE && !is_controller_connected(0)) {
        this->controllers_ready = 0;
        this->guide->set_line(0, get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                          TEXT_MULTI_CHARACTER_SELECT_NO_CONTROLLER_IN_SOCKET_1));
        this->guide->set_line(1, "");
    } else if (this->mode != MODE_SAVE && count_ready() < 2) {
        if (this->show_flag_notice != 0) {
            this->guide->set_line(0, get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                              TEXT_MULTI_CHARACTER_SELECT_NOT_CLOSED_NORMALLY));
            this->guide->set_line(1, get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                              TEXT_MULTI_CHARACTER_SELECT_ITEM_DATA_ELIMINATED));
        } else if (this->state >= STATE_WAIT_SLOT_B_WINDOW && this->state < STATE_SLOT_CHOSEN) {
            if (count_selected_slots() > 0 && is_controller_connected(get_last_selected_player())) {
                this->guide->set_line(
                    0, reinterpret_cast<const char *>(this->format_player_number_text(get_last_selected_player())));
                this->guide->set_line(1, "");
            } else {
                this->guide->set_line(0, "");
                this->guide->set_line(1, "");
            }
        } else if (count_selected_slots() > 0) {
            this->guide->set_line(0, k_guide_ready_l0);
            this->guide->set_line(1, preburst_ui_available() != 0 ? k_guide_ready_ui_l1 : k_guide_ready_plain_l1);
        } else {
            this->guide->set_line(0, k_guide_browse_l0);
            this->guide->set_line(1, preburst_ui_available() != 0 ? k_guide_browse_ui_l1 : k_guide_browse_plain_l1);
        }
    } else {
        switch (this->mode) {
        case MODE_SELECT:
        case MODE_CHANGE:
            if (this->state >= STATE_WAIT_SLOT_B_WINDOW && this->state < STATE_SLOT_CHOSEN) {
                if (count_selected_slots() > 0) {
                    if (this->show_flag_notice == 0) {
                        if (is_controller_connected(get_last_selected_player())) {
                            this->guide->set_line(0, reinterpret_cast<const char *>(
                                                         this->format_player_number_text(get_last_selected_player())));
                            this->guide->set_line(1, "");
                        } else {
                            this->guide->set_line(0, "");
                            this->guide->set_line(1, "");
                        }
                    } else {
                        this->guide->set_line(
                            0, get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                        TEXT_MULTI_CHARACTER_SELECT_NOT_CLOSED_NORMALLY));
                        this->guide->set_line(
                            1, get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                        TEXT_MULTI_CHARACTER_SELECT_ITEM_DATA_ELIMINATED));
                    }
                } else if (this->show_flag_notice == 0) {
                    this->guide->set_line(0, "");
                    this->guide->set_line(1, "");
                } else {
                    this->guide->set_line(0, get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                                      TEXT_MULTI_CHARACTER_SELECT_NOT_CLOSED_NORMALLY));
                    this->guide->set_line(1,
                                          get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                                   TEXT_MULTI_CHARACTER_SELECT_ITEM_DATA_ELIMINATED));
                }
            } else if (this->state >= STATE_SELECT_SLOT && is_controller_connected(get_clamped_cursor())) {
                if (this->show_flag_notice == 0) {
                    this->update_guide_text(get_clamped_cursor());
                } else {
                    this->guide->set_line(0, get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                                      TEXT_MULTI_CHARACTER_SELECT_NOT_CLOSED_NORMALLY));
                    this->guide->set_line(1,
                                          get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                                   TEXT_MULTI_CHARACTER_SELECT_ITEM_DATA_ELIMINATED));
                }
            } else if (this->show_flag_notice == 0) {
                this->guide->set_line(0, "");
                this->guide->set_line(1, "");
            } else {
                this->guide->set_line(0, get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                                  TEXT_MULTI_CHARACTER_SELECT_NOT_CLOSED_NORMALLY));
                this->guide->set_line(1, get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                                  TEXT_MULTI_CHARACTER_SELECT_ITEM_DATA_ELIMINATED));
            }
            break;
        case MODE_SAVE:
            this->guide->set_line(0,
                                  get_localized_text_entry(TEXT_GROUP_MULTI_CHARACTER_SELECT,
                                                           TEXT_MULTI_CHARACTER_SELECT_RETURNING_CHARACTER_TO_SLOT_A));
            this->guide->set_line(1, "");
            break;
        }
    }
    static void (TAdMultiPlyChrSelectGC::*handlers[STATE_COUNT])() = {
        &TAdMultiPlyChrSelectGC::update_wait_slot_a_window,
        &TAdMultiPlyChrSelectGC::update_add_slot_positions,
        &TAdMultiPlyChrSelectGC::update_wait_controllers,
        &TAdMultiPlyChrSelectGC::update_select_slot,
        &TAdMultiPlyChrSelectGC::update_create_character_prompt,
        &TAdMultiPlyChrSelectGC::update_choice_menu,
        &TAdMultiPlyChrSelectGC::update_delete_prompt,
        &TAdMultiPlyChrSelectGC::update_transferred_prompt,
        &TAdMultiPlyChrSelectGC::update_wait_slot_a_save,
        &TAdMultiPlyChrSelectGC::update_open_slot_b_window,
        &TAdMultiPlyChrSelectGC::update_open_slot_b_window_for_return,
        &TAdMultiPlyChrSelectGC::update_close_slot_b_window,
        &TAdMultiPlyChrSelectGC::update_wait_slot_b_window,
        &TAdMultiPlyChrSelectGC::update_add_slot_b_positions,
        &TAdMultiPlyChrSelectGC::update_select_slot_b,
        &TAdMultiPlyChrSelectGC::update_move_prompt,
        &TAdMultiPlyChrSelectGC::update_slot_b_transferred_prompt,
        &TAdMultiPlyChrSelectGC::update_move_wait_slot_b_save,
        &TAdMultiPlyChrSelectGC::update_move_slot_b_save_failed,
        &TAdMultiPlyChrSelectGC::update_move_wait_slot_a_save,
        &TAdMultiPlyChrSelectGC::update_wait_slot_b_save,
        &TAdMultiPlyChrSelectGC::update_return_find_slot,
        &TAdMultiPlyChrSelectGC::update_return_wait_slot_a_save,
        &TAdMultiPlyChrSelectGC::update_return_slot_a_save_failed,
        &TAdMultiPlyChrSelectGC::update_return_wait_slot_b_save,
        &TAdMultiPlyChrSelectGC::update_slot_chosen,
        &TAdMultiPlyChrSelectGC::update_wait_plate_animation,
        &TAdMultiPlyChrSelectGC::update_back,
        &TAdMultiPlyChrSelectGC::update_exit,
        &TAdMultiPlyChrSelectGC::update_save_wait_slot_windows,
        &TAdMultiPlyChrSelectGC::update_save_add_slot_positions,
        &TAdMultiPlyChrSelectGC::update_save_find_character,
        &TAdMultiPlyChrSelectGC::update_save_return_prompt,
        &TAdMultiPlyChrSelectGC::update_save_find_slot,
        &TAdMultiPlyChrSelectGC::update_save_original_missing_notice,
        &TAdMultiPlyChrSelectGC::update_save_wait_slot_a_save,
        &TAdMultiPlyChrSelectGC::update_save_slot_a_save_failed,
        &TAdMultiPlyChrSelectGC::update_save_wait_slot_b_save,
        &TAdMultiPlyChrSelectGC::update_save_leave,
    };
    this->prev_state = this->state;
    this->cursor = get_clamped_cursor();
    (this->*handlers[this->state])();
    if (this->prev_state != this->state) {
        this->state_frames = 0;
    }
}
