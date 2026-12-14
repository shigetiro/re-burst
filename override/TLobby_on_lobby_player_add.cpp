// sonar-override: psov3 .text:0x80136080 portability
// The joining player's record is copied by copy_join_lobby_entry, which writes a TPlyJoinLobbyEntry, into a
// LobbyPlayerEntry, the console's layout of the same 0x43C bytes. On the host LobbyPlayerEntry's character is the
// console's 0x41C bytes, smaller than the host's TPlyCharData the copy writes (its client_id, a pointer-wide saddr
// before pso-decomp 8369a016f5, is an s32 there). The record is kept in storage of its own
// type instead, constructed by the copy and destroyed as the game does. Retired when the decomp keeps the record as a
// TPlyJoinLobbyEntry (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TLobby::on_lobby_player_add(TPlyJoinLobbyEntry *entries, int leader_id) {
    alignas(TPlyJoinLobbyEntry) u8 record[sizeof(TPlyJoinLobbyEntry)];
    TPlyJoinLobbyEntry &e = *reinterpret_cast<TPlyJoinLobbyEntry *>(record);
    TObjPlayer *p;
    TObjPlayer *plr;
    copy_join_lobby_entry((TPlyJoinLobbyEntry *)&e, entries);
    designated_client_id = leader_id;
    if (e.client_id == local_client_id) {
        lobby_debug_printf_stub(lobby_debug_burst_overwrite_format, e.client_id);
        e.~TPlyJoinLobbyEntry();
        return;
    }
    p = get_player_by_client_id(e.client_id);
    if (p != NULL) {
        delete p;
        lobby_debug_printf_stub(lobby_debug_delete_player_format, e.client_id);
    }
    strncpy(lobby_player_names[e.client_id], e.name, sizeof(lobby_player_names[0]));
    plr = create_player_object(e.client_id, PLAYER_CONTROL_ROLE_REMOTE, &e.char_data);
    plr->guild_card_tag.copy_from(reinterpret_cast<PlayerGuildCardTag *>(&e.tag));
    plr->reset_motion_fields();
    lobby_debug_printf_stub(lobby_debug_burst_player_format, e.client_id);
    e.~TPlyJoinLobbyEntry();
}
