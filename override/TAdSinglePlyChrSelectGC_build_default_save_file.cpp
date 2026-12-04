// sonar-override: psov3 .text:0x80200998 portability
// The system file's descriptor, as the game's own, with the episode's card record named, for the reason
// build_save_file's override gives.
void TAdSinglePlyChrSelectGC::build_default_save_file() {
    CardSaveDescriptor f;
    memset(&f, 0, sizeof(f));
    strcpy(f.filename, episode_i_and_ii_card_filename.game_name);
    strcpy(f.title, episode_i_and_ii_card_filename.comment);
    memcpy(f.key, episode_i_and_ii_card_filename.icon, sizeof(f.key));
    set_card_banner_and_icon(&f, 0);
    f.pad_4c = 1;
    f.pad_4e = 1;
    f.pad_50 = 0;
    f.omit_title_space = 0;
    f.data = (u8 *)system_save_payload;
    f.size = 284;
    TAdPlayerLoadGC::build_save_file_image(system_save_file_buffer, &f);
    release_card_banner_and_icon(&f);
}
