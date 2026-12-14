// sonar-override: psov3 .text:0x80144910 change
// Installs the native Sofdec movie hooks (seam/movie.cpp) backed by sonarlib's formats/sfd decoder reading *.sfd
// directly from the imported package, and still probes movie.rel so package leave diagnostics remain unchanged.
#include "preburst_seam.h"

TMovie::TMovie(TObject *parent, const char *filename, void (*finish_callback)(TMovie *), s32 movie_mode,
               s32 is_normal_ending, s32)
    : TObject(parent) {
    m_name = class_name;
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
    preburst_movie_install_hooks();
    if (preburst_movie_is_auto_end()) {
        preburst_movie_probe_file(filename);
    } else {
        player = new MovieState(filename, this->movie_mode, (u8) !this->movie_mode, is_normal_ending);
    }
}
