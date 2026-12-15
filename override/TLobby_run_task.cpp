// sonar-override: psov3 .text:0x80139690 change
// Online split-screen: tick companion TProtocol sessions every frame and atomically save/close all seats on P1
// disconnect.
#include "online_split.h"

void TLobby::run_task() {
    s32 r;
    switch ((u32)lobby_state) {
    case LOBBY_STATE_TEAM_SELECT:
        handle_team_select();
        break;
    case 2:
        handle_team_select();
        break;
    case LOBBY_STATE_WARP_MENU:
        handle_warp_menu_input();
        break;
    case LOBBY_STATE_TEAM_MENU:
        handle_team_menu();
        break;
    case LOBBY_STATE_GAME_LIST:
        update_game_list_menu();
        break;
    case LOBBY_STATE_KEYBOARD:
        handle_password_keyboard();
        break;
    case LOBBY_STATE_MAKE_TEAM_WINDOW:
        handle_create_game_window();
        break;
    case LOBBY_STATE_SHIP_BLOCK_MENU:
        handle_transport_menu();
        break;
    case LOBBY_STATE_SHIP_SELECT:
        update_ship_select_window();
        break;
    case LOBBY_STATE_BLOCK_SELECT:
        update_block_jump_list();
        break;
    case LOBBY_STATE_CONNECTION_LOST:
        queue_join_entry_exit_on_input(this);
        return;
    case LOBBY_STATE_MESSAGE:
        update();
        break;
    case LOBBY_STATE_CARD_LIST:
        update_card_list_window();
        break;
    case LOBBY_STATE_ERROR_MESSAGE:
        update_short_list();
        break;
    case LOBBY_STATE_LOBBY_TEXT:
        handle_short_list_input();
        break;
    case LOBBY_STATE_GAME_LIST_SELECT:
        handle_game_list_select();
        break;
    case LOBBY_STATE_MAKE_TEAM_MENU:
        update_make_team_menu();
        break;
    case LOBBY_STATE_SCROLL_TEXT:
        update_scroll_close();
        break;
    case LOBBY_STATE_ARROW_MENU:
        handle_marker_menu();
        break;
    case LOBBY_STATE_DEFERRED_SETUP:
        return;
    }
    online_split_tick();
    if (lobby_state == LOBBY_STATE_CONNECTION_LOST) {
        return;
    }
    if (quest_download_active != 0) {
        update_network_wait_icon();
    }
    r = query_task_active();
    if (protocol_instance->m_is_invalid_packet != 0 || get_link_status() == 0 || r < 0) {
        online_split_on_p1_disconnect();
        protocol_instance->m_is_invalid_packet = 0;
        close_windows_and_reset();
        if (r < 0) {
            update_state();
            return;
        }
        while (poll_memcard_result((s8)TAdSinglePlyChrSelectGC::get_chr_select_state()) == MEMCARD_RESULT_BUSY) {
        }
        update_state_with_location();
    }
}
