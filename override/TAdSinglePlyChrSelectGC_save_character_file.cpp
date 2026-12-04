// sonar-override: psov3 .text:0x80200A44 portability
// The character file's descriptor, as the game's own, with the episode's and the character's card records named, for
// the reason build_save_file's override gives.
void TAdSinglePlyChrSelectGC::save_character_file(int use_primary) {
    CardSaveDescriptor f;
    memset(&f, 0, sizeof(f));
    strcpy(f.filename, episode_i_and_ii_card_filename.game_name);
    strcpy(f.title, pso_character_card_filename.comment);
    memcpy(f.key, pso_character_card_filename.icon, sizeof(f.key));
    set_card_banner_and_icon(&f, 2);
    f.pad_4c = 1;
    f.pad_4e = 1;
    f.pad_50 = 0;
    f.omit_title_space = 0;
    if (use_primary != 0) {
        f.data = (u8 *)card_character_save_buffer;
    } else {
        f.data = (u8 *)secondary_card_character_save_buffer;
    }
    f.size = 0x1156C;
    TAdPlayerLoadGC::build_save_file_image(character_save_file_buffer, &f);
    release_card_banner_and_icon(&f);
    if (use_primary != 0) {
        TAdSinglePlyChrSelectGC::decrypt_char_data(card_character_save_buffer);
    } else {
        TAdSinglePlyChrSelectGC::decrypt_char_data(secondary_card_character_save_buffer);
    }
}
