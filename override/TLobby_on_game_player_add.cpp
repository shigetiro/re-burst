// sonar-override: psov3 .text:0x8013634C portability
// The joining player's record is copied by copy_join_lobby_entry, which writes a TPlyJoinLobbyEntry, into a
// LobbyPlayerEntry, the console's layout of the same 0x43C bytes. On the host LobbyPlayerEntry's client_id is a
// pointer-wide saddr, so its name and character lie at other offsets than the entry's, and its character is the
// console's 0x41C bytes, smaller than the host's TPlyCharData the copy writes. The record is kept in storage of its own
// type instead, constructed by the copy and destroyed as the game does. Retired when the decomp keeps the record as a
// TPlyJoinLobbyEntry (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TLobby::on_game_player_add(TPlyJoinLobbyEntry *entries, int leader_id, int disable_udp) {
    alignas(TPlyJoinLobbyEntry) u8 record[sizeof(TPlyJoinLobbyEntry)];
    TPlyJoinLobbyEntry &e = *reinterpret_cast<TPlyJoinLobbyEntry *>(record);
    G_DoneLoadingIntoGame_6x72 pkt;
    TObjPlayer *p;
    TPacket *n;
    TObjPlayer *plr;
    if (lobby_state != 0xE && lobby_state != 0xF) {
        return;
    }
    copy_join_lobby_entry((u8 *)&e, (u8 *)entries);
    if (e.client_id == local_client_id) {
        e.~TPlyJoinLobbyEntry();
        return;
    }
    __as__16TPlyGuildCardTagFRC16TPlyGuildCardTag(&game_join_player_records[e.client_id].tag, &e.tag);
    game_join_player_records[e.client_id].ip_addr = e.ip_addr;
    game_join_player_records[e.client_id].client_id = e.client_id;
    strncpy(game_join_player_records[e.client_id].name, e.name, 0x10);
    join_state_flag = disable_udp;
    sprintf(player_joined_message, (const char *)TLobby::get_seq_phase(0x10), e.name);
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
                lobby_debug_printf_stub(lobby_debug_udp_close_player_format, e.client_id, n->m_dst_addr.addr_bytes[0], n->m_dst_addr.addr_bytes[1], n->m_dst_addr.addr_bytes[2], n->m_dst_addr.addr_bytes[3]);
                delete n;
                break;
            }
        }
        delete p;
        lobby_debug_printf_stub(lobby_debug_delete_player_format, e.client_id);
    }
    if (local_client_id == designated_client_id) {
        TLobby::send_6x6D_item_state(e.client_id);
        TLobby::send_cmd_6B(e.client_id);
        TLobby::send_compressed_packet_6c(e.client_id);
        TLobby::send_6x6E_sync_game_state(e.client_id);
        send_6x6F_quest_flags(e.client_id);
        TLobby::send_6x71_to_player(e.client_id);
    }
    if (get_player_by_client_id(local_client_id) != NULL) {
        TLobby::send_6x70_player_data(e.client_id);
        if (get_player_by_client_id(e.client_id) == NULL) {
            plr = create_player_object(e.client_id, 4, &e.char_data);
            plr->guild_card_tag.copy_from(reinterpret_cast<PlayerGuildCardTag *>(&e.tag));
            plr->reset_motion_fields();
            TLobby::open_udp_socket_for_player(e.client_id);
            lobby_debug_printf_stub(lobby_debug_burst_player_format, e.client_id);
        }
    } else {
        game_join_pending_clients[e.client_id] = 1;
        TLobby::copy_member_record(&lobby_join_entries[e.client_id], &e);
    }
    if (local_client_id == designated_client_id) {
        init_6x72_resume_packet(&pkt);
        TLobby::send_packet_60(&pkt);
    }
    e.~TPlyJoinLobbyEntry();
}
