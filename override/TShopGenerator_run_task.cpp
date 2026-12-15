// sonar-override: psov3 .text:0x8021DDB8 change
// Online split-screen: iterate only local seats (via OnlineSplitSeatMap) when polling Pioneer 2 shops/counters so
// remote players in slots 0..3 never open local shop UIs or read local pads.
#include "online_split.h"

void TShopGenerator::run_task() {
    ShopService *service;
    s32 i;
    TObjPlayer *p;
    int (*get_slot_flag)(int);
    service = &service_dispatch_table[this->set_params[0]];
    if (this->service_check_delay > 0) {
        this->service_check_delay--;
        return;
    }
    if (TLobby::connection_lost != 0) {
        return;
    }
    if (poll_memcard_result((s8)TAdSinglePlyChrSelectGC::get_chr_select_state()) != 0) {
        return;
    }
    if (get_card_load_sequence_state() != CARD_LOAD_SEQUENCE_IDLE) {
        return;
    }
    if (is_split_screen_active() == 1) {
        const s32 count = online_split_is_in_game() ? online_split_seat_count() : 4;
        for (i = 0; i < count; i++) {
            const s32 cid = online_split_is_in_game() ? online_split_seat_to_client(i) : i;
            if (cid < 0) {
                continue;
            }
            p = get_player_by_client_id(cid);
            if (p == 0 || p->is_remotely_controlled())
                continue;
            if (!is_player_in_service_range(p, 20.0f))
                continue;
            if (is_slot_active(p->get_entity_id()) == 1)
                continue;
            if (TMedicalCenterMes::get_slot_flag(p->get_entity_id()) == 1)
                continue;
            if (p->is_action_input_disabled() == 1)
                continue;
            if (p->is_controls_locked() == 1)
                continue;
            get_slot_flag = service->get_slot_flag;
            if (get_slot_flag(get_client_split_screen_slot(p->get_entity_id())) == 1)
                continue;
            if (!test_pressed_buttons_packed(&controller_input_state.controllers[p->get_controller_port()], BUTTON_A))
                continue;
            ActiveClientScope scope(cid);
            service->create(p);
        }
    } else {
        TObjPlayer *q;
        int (*get_slot_flag2)(int);
        q = get_player_by_client_id(local_client_id);
        if (q == 0)
            return;
        if (is_slot_active(q->get_entity_id()) == 1)
            return;
        if (TMedicalCenterMes::get_slot_flag(q->get_entity_id()) == 1)
            return;
        if (q->is_action_input_disabled() == 1)
            return;
        if (q->is_controls_locked() == 1)
            return;
        if (!is_no_service_active(q))
            return;
        get_slot_flag2 = service->get_slot_flag;
        if (get_slot_flag2(get_client_split_screen_slot(q->get_entity_id())) == 1)
            return;
        if (!is_player_in_service_range(q, 20.0f))
            return;
        if (!test_pressed_buttons_packed(&controller_input_state.controllers[q->get_controller_port()], BUTTON_A))
            return;
        service->create(q);
    }
}
