// sonar-override: psov3 .text:0x8024C308 change
// Online split-screen (12-slot-safe): keep TWindowChat active (owned by Seat 0) during online split-screen and create
// TWindowCtrlPlayer instances ONLY for local server client_ids so remote players in slots 0..3 never receive HUDs or
// bind to local pads.
#include "online_split.h"
#include "pso/system/GameModeQueries.h"

TWindowCtrl::TWindowCtrl(TObject *parent) : TObject(parent) {
    s32 i;
    m_name = class_name;
    if (instance != NULL) {
        instance->queue_destruction();
    }
    instance = this;
    flags = 0;
    tick = 0;
    open_step = 0;
    submit_cooldown = 0;
    pulse_color = 0;
    window_id = 0xFFFF;
    break_in = NULL;
    timer_window = NULL;
    area_window = NULL;
    chat_window = NULL;
    com_card_window = NULL;
    trade_request = NULL;
    message_log = NULL;
    for (i = 0; i < CLIENT_SLOT_COUNT; i++) {
        players[i] = NULL;
    }
    for (i = 0; i < ARRAY_COUNT(simple_status); i++) {
        simple_status[i] = NULL;
    }
    for (i = 0; i < ARRAY_COUNT(balloons); i++) {
        balloons[i] = NULL;
    }
    break_in = new TWindowBreakIn();
    if (!is_split_screen() || is_online()) {
        chat_window = new TWindowChat(tl_00, &submission);
        chat_window->set_flag1e_bit40();
    }
    if (is_split_screen()) {
        if (online_split_is_in_game()) {
            const int count = online_split_seat_count();
            for (int s = 0; s < count; ++s) {
                const int cid = online_split_seat_to_client(s);
                if (cid >= 0 && cid < CLIENT_SLOT_COUNT) {
                    players[cid] = new TWindowCtrlPlayer(this, cid);
                    players[cid]->suspend_update();
                }
            }
        } else {
            for (i = 0; i < 4; i++) {
                players[i] = new TWindowCtrlPlayer(this, i);
                players[i]->suspend_update();
            }
        }
    } else {
        players[local_client_id] = new TWindowCtrlPlayer(this, local_client_id);
        for (i = 0; i < ARRAY_COUNT(simple_status); i++) {
            if (get_current_floor_area() != AREA_LOBBY && !is_split_screen()) {
                simple_status[i] = create_party_status_window(i);
                simple_status[i]->suspend_update();
            }
        }
    }
    if (TObjPlayer::get_player_count() == 1) {
        open_battle_area_window();
    }
}
