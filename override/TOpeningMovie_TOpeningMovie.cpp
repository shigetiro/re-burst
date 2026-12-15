// sonar-override: psov3 .text:0x802A1324 change
// Online split-screen: skip the opening movie when creating a character from Multi Mode Character Select in Online
// Mode (get_data() == 0, get_mode_data() == 1), matching Offline Multi Mode character creation.
TOpeningMovie::TOpeningMovie() : TObject(tl_01) {
    update_menu_cursor();
    if ((TAdSelectGameModeGC::get_mode_data() == 1) &&
        ((TAdSinglePlyChrSelectGC::get_data() == 1) ||
         (opening_movie_purpose == OPENING_MOVIE_PURPOSE_NEW_CHARACTER))) {
        set_movie_finished_flag(NULL);
        return;
    }
    if (opening_movie_purpose == OPENING_MOVIE_PURPOSE_ATTRACT) {
        new TMovie(tl_00, opening_movie_path_table[current_language + (opening_movie_selector * 5)],
                   set_movie_finished_flag, 1, 1, 0);
        opening_movie_selector = 1 - opening_movie_selector;
    } else {
        new TMovie(tl_00, opening_movie_path_table[current_language], set_movie_finished_flag, 1, 1, 0);
    }
}
