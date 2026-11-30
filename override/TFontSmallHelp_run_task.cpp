// sonar-override: psov3 .text:0x800FC760 portability
// The player is read through HelpTextPlayerState, a view at the console's offsets: its position at 0x84C, the
// player's marker_position, and its identity at 0xDB0, guild_card_tag.guildcard_number. The host's TObjPlayer holds
// those members elsewhere (pointers are 8 bytes on a 64-bit host and the vtable pointer is first), so they are read
// as the TObjPlayer's members. Retired when the decomp reads the members of TObjPlayer instead of the view
// (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TFontSmallHelp::run_task() {
    TObjPlayer *player = get_player_by_client_id(player_id);
    if (player == NULL) {
        queue_destruction();
        return;
    }
    if (owner_identity != player->guild_card_tag.guildcard_number) {
        queue_destruction();
        return;
    }
    VecCopy(&position, &player->marker_position);
    age_ticks += 1;
    s32 lifetime = lifetime_ticks;
    if (lifetime > 0 && age_ticks >= lifetime) {
        disallow_rendering();
        queue_destruction();
    }
}
