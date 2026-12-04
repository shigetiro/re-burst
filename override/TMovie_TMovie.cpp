// sonar-override: psov3 .text:0x80144910 change
// The movie's constructor, until step 19 plays movies. movie.rel, the player's code, is PowerPC code that the package
// leaves out (importer/rules.cpp), so load_rel_module finds no file and links nothing, and the player's constructor
// would call the hooks the module's prolog sets, every one null. With no module image it makes no player: run_task
// then ends the movie before its first frame, the game's own path for a player that failed.
TMovie::TMovie(TObject *parent, const char *filename, void (*finish_callback)(TMovie *), s32 movie_mode, s32 is_normal_ending, s32) : TObject(parent) {
    m_name = TMovie::class_name;
    this->finish_callback = finish_callback;
    module = NULL;
    this->movie_mode = movie_mode;
    player = NULL;
    strncpy(this->filename, filename, sizeof(this->filename));
    RelModuleBuffer *loaded = new RelModuleBuffer;
    if (loaded != NULL) {
        loaded = load_rel_module(loaded, "movie.rel");
    }
    module = loaded;
    if (loaded != NULL && get_rel_module_image(loaded) != NULL) {
        player = new MovieState(filename, this->movie_mode, (u8)!this->movie_mode, is_normal_ending);
    }
}
