// sonar-override: psov3 .text:0x801366AC portability
// The records are lobby_join_entries, the TPlyJoinLobbyEntry array the 67 and 68 packets fill, which the game hands
// here as LobbyPlayerEntry, the console's layout of the same 0x43C bytes. On the host LobbyPlayerEntry's client_id is
// a pointer-wide saddr, so its name and character lie at other offsets than the entries', and its character is the
// console's 0x41C bytes, not the host's TPlyCharData. The records are read as the entries they are. Retired when the
// decomp takes the records as TPlyJoinLobbyEntry (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void construct_lobby_players(LobbyPlayerEntry *records, s32 count, int self_id, s32 unused) {
    TPlyJoinLobbyEntry *entries = reinterpret_cast<TPlyJoinLobbyEntry *>(records);
    s32 j;
    s32 i;
    TObjPlayer *plr;
    TObject *room;

    for (i = 0; i < count; i++) {
        if (self_id == entries[i].client_id) {
            if (get_player_by_client_id(self_id) == NULL) {
                plr = create_player_object(self_id, 0, TAdSinglePlyChrSelectGC::get_char_index(0xFFFF));
                plr->guild_card_tag.copy_from(reinterpret_cast<PlayerGuildCardTag *>(&entries[i].tag));
                plr->reset_motion_fields();
                lobby_debug_printf_stub(lobby_debug_my_player_format, self_id);
                lobby_debug_printf_stub(lobby_list_savedata_format, sizeof(records->char_data));
            } else {
                lobby_debug_printf_stub(lobby_list_duplicate_my_player_format, i);
            }
        }
    }
    for (j = 0; j < count; j++) {
        if (self_id != entries[j].client_id) {
            if (get_player_by_client_id(entries[j].client_id) == NULL) {
                plr = create_player_object(entries[j].client_id, 4, &entries[j].char_data);
                plr->guild_card_tag.copy_from(reinterpret_cast<PlayerGuildCardTag *>(&entries[j].tag));
                plr->reset_motion_fields();
                lobby_debug_printf_stub(lobby_debug_create_player_format, entries[j].client_id);
            } else {
                lobby_debug_printf_stub(lobby_debug_duplicate_player_format, entries[j].client_id);
            }
        }
    }
    TLobby::protocol_instance->m_recv_handlers.handle_06_recv_chat = TWindowCtrl::handle_recv_chat;
    if (lobby_player_construction_window != NULL) {
        lobby_player_construction_window->queue_destruction();
        lobby_player_construction_window = NULL;
    }
    sprintf(lobby_room_title, lobby_list_block_range_format, lobby_ship_name, TLobby::block_number, TLobby::lobby_number + 1);
    room = new TWindowRoom(lobby_room_title);
    lobby_player_construction_window = room;
    TLobby::close_all_windows();
}
