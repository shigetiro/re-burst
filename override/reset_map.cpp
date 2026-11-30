// sonar-override: psov3 .text:0x801036CC portability
// Each player's object is a TObjPlayer, which the decompilation reads through TLobbyPlayer, a pad of 0x10 bytes and
// an owner pointer: on the console owner is the player's TObject::m_up, its parent in the task tree, at 0x10; on the
// host TObject's vtable pointer and widened pointers put m_flags and m_id there, so the compare with tl_05 read two
// ints as a pointer and no player's map objects were let go. The player is read as the TObjPlayer it is: its parent,
// and its destruction through TObject (layout pass, pso-decomp-layout2-e8000a1d.md). Its collision bodies' flags are
// read as the game does, by TObjEneBeastBase::test_elt_flag, which reads only TObjCollidable::bodies (tests/puns.toml).
// Retired when the decomp reads the player as a TObjPlayer and its parent as m_up. Everything else is the game's.
void reset_map(void) {
    s32 i;
    TObjPlayer *p;
    for (i = 0; i != TLobby::get_lobby_flag(); i++) {
        p = TObjPlayer::get_player_data(i);
        if (p != NULL && ((TObjEneBeastBase *)p)->test_elt_flag(0, 0x20000) && p->m_up == tl_05) {
            p->queue_destruction();
        }
    }
    reset_floor_items();
}
