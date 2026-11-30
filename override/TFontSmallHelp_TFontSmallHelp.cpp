// sonar-override: psov3 .text:0x800FC858 portability
// The player is read through HelpTextPlayerState, a view at the console's offsets: its position at 0x84C, the
// player's marker_position, and its identity at 0xDB0, guild_card_tag.guildcard_number. The host's TObjPlayer holds
// those members elsewhere (pointers are 8 bytes on a 64-bit host and the vtable pointer is first), so they are read
// as the TObjPlayer's members. Retired when the decomp reads the members of TObjPlayer instead of the view
// (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
TFontSmallHelp::TFontSmallHelp(u32 player, u32 text_color, s32 lifetime, const char *text)
    : TObject((TObject *)TWindowCtrlMain::get_instance()) {
    m_name = font_small_help_class_name;
    TObjPlayer *owner = get_player_by_client_id(player);
    if (owner == NULL) {
        disallow_rendering();
        queue_destruction();
        return;
    }
    player_id = player;
    VecCopy(&position, &owner->marker_position);
    owner_identity = owner->guild_card_tag.guildcard_number;
    set_color(text_color);
    age_ticks = 0;
    lifetime_ticks = lifetime;
    set_help_text(text);
}
