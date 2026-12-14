// sonar-override: psov3 .text:0x8013634C portability
// The joining player's record is copied by copy_join_lobby_entry, which writes a TPlyJoinLobbyEntry, into a
// LobbyPlayerEntry, the console's layout of the same 0x43C bytes. On the host LobbyPlayerEntry's character is the
// console's 0x41C bytes, smaller than the host's TPlyCharData the copy writes (its client_id, a pointer-wide saddr
// before pso-decomp 8369a016f5, is an s32 there). The record is kept in storage of its own
// type instead, constructed by the copy and destroyed as the game does. Retired when the decomp keeps the record as a
// TPlyJoinLobbyEntry (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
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
    designated_client_id = leader_id;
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
    if (local_client_id == designated_client_id) {
        send_6x6D_item_state(e.client_id);
        send_cmd_6B(e.client_id);
        send_compressed_packet_6c(e.client_id);
        send_6x6E_sync_game_state(e.client_id);
        send_6x6F_quest_flags(e.client_id);
        send_6x71_to_player(e.client_id);
    }
    if (get_player_by_client_id(local_client_id) != NULL) {
        send_6x70_player_data(e.client_id);
        if (get_player_by_client_id(e.client_id) == NULL) {
            plr = create_player_object(e.client_id, PLAYER_CONTROL_ROLE_REMOTE, &e.char_data);
            plr->guild_card_tag.copy_from(reinterpret_cast<PlayerGuildCardTag *>(&e.tag));
            plr->reset_motion_fields();
            open_udp_socket_for_player(e.client_id);
            lobby_debug_printf_stub(lobby_debug_burst_player_format, e.client_id);
        }
    } else {
        game_join_pending_clients[e.client_id] = 1;
        lobby_join_entries[e.client_id] = e;
    }
    if (local_client_id == designated_client_id) {
        init_6x72_resume_packet(&pkt);
        send_packet_60(&pkt);
    }
    e.~TPlyJoinLobbyEntry();
}
