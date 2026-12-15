// sonar-override: psov3 .text:0x802DE7D0 enhancement
// Suppress slot input while the Players overlay is open or closing, allow Port 0 Start to open Players Setup when
// waiting for a 2nd controller, and ensure Port 0 B always backs out cleanly when no character slot is selected.
#include "preburst_seam.h"

void TAdMultiPlyChrSelectGC::update_select_slot() {
    static const NJS_POINT2 yes_no_prompt_position = { 91.0f, 160.0f };
    static const NJS_POINT2 create_character_prompt_position = { 428.0f, 132.0f };
    SlotGridPosition split;
    s32 card_index;
    s32 slot_index;
    s32 cancel_pressed;
    if (this->create_character_prompt != NULL) {
        this->create_character_prompt->close();
        this->create_character_prompt = NULL;
    }
    if (this->yes_no_prompt != NULL) {
        this->yes_no_prompt->close();
        this->yes_no_prompt = NULL;
    }
    if (this->choice_menu != NULL) {
        this->choice_menu->close();
        this->choice_menu = NULL;
    }
    if (this->delete_prompt != NULL) {
        this->delete_prompt->close();
        this->delete_prompt = NULL;
    }
    if (this->fade_task != NULL) {
        this->fade_task->queue_destruction();
        this->fade_task = NULL;
    }
    if (preburst_coop_ui_suppressed() != 0) {
        return;
    }
    if (this->mode != MODE_SAVE && count_ready() < 2 && is_controller_connected(0) && preburst_ui_available() != 0 &&
        test_pressed_buttons_packed(&controller_physical_port_bank.controllers[0], BUTTON_START)) {
        play_sound_effect(0x52D01, 0, 0, 0);
        preburst_ui_open_players();
        return;
    }
    if (count_selected_slots() > 0) {
        cancel_pressed = test_pressed_buttons_packed(
            &controller_physical_port_bank.controllers[get_last_selected_player()], BUTTON_B);
    } else {
        cancel_pressed =
            test_pressed_buttons_packed(&controller_physical_port_bank.controllers[(get_clamped_cursor())], BUTTON_B) ||
            test_pressed_buttons_packed(&controller_physical_port_bank.controllers[0], BUTTON_B);
    }
    if (cancel_pressed != 0) {
        play_sound_effect(0x52F16, 0, 0, 0);
        if (count_selected_slots() > 0) {
            split_slot_index(get_last_selected_player(), &split.cursor_column, &split.card_slot);
            init();
            player_plate->set_cursor_column(split.cursor_column);
            player_plate->set_active_card_slot(split.card_slot);
            return;
        }
        if (get_chr_select_state() == 0) {
            this->state = STATE_BACK;
        }
    } else {
        slot_index = 0;
        do {
            if (is_multiplayer_character_slot_selected(slot_index) && !is_controller_connected(slot_index)) {
                deselect_slot(slot_index);
            }
            slot_index += 1;
        } while (slot_index < 4);
        if (this->a_slot->get_state() == TAdChrSelASlotGC::STATE_NO_CARD) {
            reset_slot_selections();
            this->state = STATE_WAIT_SLOT_A_WINDOW;
            return;
        }
        card_index = cursor_to_card_index(player_plate->get_cursor());
        if ((this->last_card_slot != player_plate->get_active_card_slot()) ||
            (this->last_cursor != player_plate->get_cursor())) {
            player_preview->request_state(TAdChrSelPlayerGC::STATE_NONE + 1);
            this->show_flag_notice = 0;
            if (get_card_slot_summary(card_index) != NULL) {
                load_tables(card_index);
                player_preview->request_state(TAdChrSelPlayerGC::STATE_LOAD + 1);
                if ((TAdSinglePlyChrSelectGC::check_flag(1) != 0) && (this->controllers_ready != 0)) {
                    this->show_flag_notice = 1;
                }
            }
            this->last_card_slot = player_plate->get_active_card_slot();
            this->last_cursor = player_plate->get_cursor();
        }
        if (player_plate->get_selection() != 0) {
            load_tables(card_index);
            if (player_plate->get_cursor() == 1) {
                if (!TAdSinglePlyChrSelectGC::is_slot_active(card_index)) {
                    play_sound_effect(0x52D01, 0, 0, 0);
                    player_plate->capture_card_index();
                    player_plate->capture_active_player();
                    player_plate->select_slot_at_cursor();
                    if (this->a_slot != NULL) {
                        this->a_slot->queue_destruction();
                        this->a_slot = NULL;
                    }
                    this->state = STATE_OPEN_SLOT_B_WINDOW;
                    return;
                }
                this->choice_menu = this->create_choice_menu();
                this->state = STATE_CHOICE_MENU;
                return;
            }
            if (TAdSinglePlyChrSelectGC::is_slot_active(card_index)) {
                if (this->a_slot->is_character_transferred(player_plate->get_active_card_slot()) != 0) {
                    this->fade_task = new TAdFadeGC(tl_fade, TAdFadeGC::MODE_WIPE);
                    this->yes_no_prompt =
                        this->a_slot->open_yes_no_window(&yes_no_prompt_position, get_clamped_cursor());
                    this->state = STATE_TRANSFERRED_PROMPT;
                    return;
                }
                play_sound_effect(0x52D01, 0, 0, 0);
                player_plate->start_selected_slot_anim();
                player_plate->select_slot_at_cursor();
                this->state = STATE_SLOT_CHOSEN;
                return;
            }
            this->create_character_prompt =
                this->a_slot->open_create_character_prompt(&create_character_prompt_position);
            this->state = STATE_CREATE_CHARACTER_PROMPT;
            return;
        }
        if (player_plate->is_confirm_pressed() && (count_selected_slots() > 1) &&
            is_multiplayer_character_slot_selected(0)) {
            this->next_state = STATE_EXIT;
            this->state = STATE_WAIT_PLATE_ANIMATION;
            this->exit_action = EXIT_CONFIRM;
            return;
        }
        if ((count_ready() == count_selected_slots()) && is_multiplayer_character_slot_selected(0) &&
            (count_selected_slots() > 1)) {
            this->next_state = STATE_EXIT;
            this->state = STATE_WAIT_PLATE_ANIMATION;
            this->exit_action = EXIT_CONFIRM;
        }
    }
}
