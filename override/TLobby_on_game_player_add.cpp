// sonar-override: psov3 .text:0x8013634C change
// Preserves the portability fix (storing the joining TPlyJoinLobbyEntry in properly sized aligned storage) and
// generalizes game join bursts for online split-screen: local companions are identified by guildcard tag (binding
// seat <-> client_id without spawning remote duplicates or blocking popups), leader syncs use
// online_split_is_local_client(designated_client_id), and remote joiners receive 6x70 from every local seat.
#include "online_split.h"

void TLobby::on_game_player_add(TPlyJoinLobbyEntry *entries, int leader_id, int disable_udp) {
    alignas(TPlyJoinLobbyEntry) u8 record[sizeof(TPlyJoinLobbyEntry)];
    TPlyJoinLobbyEntry &e = *reinterpret_cast<TPlyJoinLobbyEntry *>(record);
    G_ResumeGame_6x72 pkt;
    TObjPlayer *p;
    TPacket *n;
    TObjPlayer *plr;
    if (lobby_state != LOBBY_STATE_UI_DESTROYED && lobby_state != LOBBY_STATE_BURST_DONE) {
        return;
    }
    copy_join_lobby_entry((TPlyJoinLobbyEntry *)&e, entries);
    if (e.client_id == local_client_id) {
        e.~TPlyJoinLobbyEntry();
        return;
    }
    game_join_player_records[e.client_id].tag = e.tag;
    game_join_player_records[e.client_id].ip_addr = e.ip_addr;
    game_join_player_records[e.client_id].client_id = e.client_id;
    strncpy(game_join_player_records[e.client_id].name, e.name, sizeof(game_join_player_records[e.client_id].name));
    join_state_flag = disable_udp;
    designated_client_id = leader_id;

    // Check if the joining player is one of our own local split-screen companions.
    const int local_companion_seat = online_split_on_game_player_add_entry(&e);
    if (local_companion_seat > 0) {
        const int local_leader = online_split_find_local_leader_seat();
        if (local_leader >= 0) {
            ActiveSeatScope leader_scope(local_leader);
            send_6x6D_item_state(e.client_id);
            send_cmd_6B(e.client_id);
            send_compressed_packet_6c(e.client_id);
            send_6x6E_sync_game_state(e.client_id);
            send_6x6F_quest_flags(e.client_id);
            send_6x71_to_player(e.client_id);
            init_6x72_resume_packet(&pkt);
            send_packet_60(&pkt);
        }
        e.~TPlyJoinLobbyEntry();
        return;
    }

    sprintf(player_joined_message, get_online_message(TEXT_ONLINE_MESSAGES_PLAYER_JOINING), e.name);
    show_dialog_value_line(player_joined_message);
    current_dialog_window->complete_reveal();
    current_dialog_window->reparent_to_main_ctrl();
    main_task.begin_frame();
    main_task.run_tl_camera_tasks();
    main_task.render();
    main_task.render_screen_overlay();
    render_tick();
    main_task.begin_frame();
    main_task.run_tl_camera_tasks();
    main_task.render();
    main_task.render_screen_overlay();
    render_tick();
    main_task.begin_frame();
    main_task.run_tl_camera_tasks();
    main_task.render();
    main_task.render_screen_overlay();
    render_tick();
    main_task.toggle_pause_layers();
    p = get_player_by_client_id(e.client_id);
    if (p != NULL) {
        for (n = (TPacket *)game_protocol_instance->m_down; n != NULL; n = (TPacket *)n->m_next) {
            if (n->m_id == e.client_id) {
                lobby_debug_printf_stub(lobby_debug_udp_close_player_format, e.client_id, n->m_dst_addr.addr_bytes[0],
                                        n->m_dst_addr.addr_bytes[1], n->m_dst_addr.addr_bytes[2],
                                        n->m_dst_addr.addr_bytes[3]);
                delete n;
                break;
            }
        }
        delete p;
        lobby_debug_printf_stub(lobby_debug_delete_player_format, e.client_id);
    }
    const int local_leader = online_split_find_local_leader_seat();
    if (local_leader >= 0) {
        ActiveSeatScope leader_scope(local_leader);
        send_6x6D_item_state(e.client_id);
        send_cmd_6B(e.client_id);
        send_compressed_packet_6c(e.client_id);
        send_6x6E_sync_game_state(e.client_id);
        send_6x6F_quest_flags(e.client_id);
        send_6x71_to_player(e.client_id);
    }
    if (get_player_by_client_id(local_client_id) != NULL) {
        if (online_split_is_in_game()) {
            const int seats = online_split_seat_count();
            for (int s = 0; s < seats; ++s) {
                const int cid = online_split_seat_to_client(s);
                if (cid >= 0 && get_player_by_client_id(cid) != NULL) {
                    ActiveSeatScope seat_scope(s);
                    send_6x70_player_data(e.client_id);
                }
            }
        } else {
            send_6x70_player_data(e.client_id);
        }
        if (get_player_by_client_id(e.client_id) == NULL) {
            plr = create_player_object(e.client_id, PLAYER_CONTROL_ROLE_REMOTE, &e.char_data);
            plr->guild_card_tag.copy_from(reinterpret_cast<PlayerGuildCardTag *>(&e.tag));
            plr->reset_motion_fields();
            if (!online_split_is_active()) {
                open_udp_socket_for_player(e.client_id);
            }
            lobby_debug_printf_stub(lobby_debug_burst_player_format, e.client_id);
        }
    } else {
        game_join_pending_clients[e.client_id] = 1;
        lobby_join_entries[e.client_id] = e;
    }
    if (local_leader >= 0) {
        ActiveSeatScope leader_scope(local_leader);
        init_6x72_resume_packet(&pkt);
        send_packet_60(&pkt);
    }
    e.~TPlyJoinLobbyEntry();
}
