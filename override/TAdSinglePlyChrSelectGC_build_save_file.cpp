// sonar-override: psov3 .text:0x802008E8 portability
// The guild card file's descriptor, as the game's own, with each card record named. The decompilation reaches the
// episode's and the guild card's records from pso_character_card_filename through CardSaveMetadataBlock, a record of
// the unit's card records in the order the console's linker placed them, as CodeWarrior's code reaches them from that
// one base (its data pooling). On the host the records are not neighbors, and the record's offsets read past
// pso_character_card_filename. Retired, with build_default_save_file's and save_character_file's overrides, when the
// decompilation names each record where it reads it, if CodeWarrior still pools them from that base. Found by
// ./preburst sanitize as reads past pso_character_card_filename.
void TAdSinglePlyChrSelectGC::build_save_file() {
    CardSaveDescriptor f;
    memset(&f, 0, sizeof(f));
    strcpy(f.filename, episode_i_and_ii_card_filename.game_name);
    strcpy(f.title, pso_guildcard_card_filename.comment);
    memcpy(f.key, episode_i_and_ii_card_filename.icon, sizeof(f.key));
    set_card_banner_and_icon(&f, 1);
    f.pad_4c = 1;
    f.pad_4e = 1;
    f.pad_50 = 0;
    f.omit_title_space = 0;
    f.data = (u8 *)guild_card_save_payload;
    f.size = 0xE28C;
    TAdPlayerLoadGC::build_save_file_image(guild_card_save_file_buffer, &f);
    release_card_banner_and_icon(&f);
}
