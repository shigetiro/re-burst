// sonar-override: psov3 .text:0x80144324 portability
// Native movie playback runs through seam/movie.cpp + sonarlib's formats/sfd rather than CRI Sofdec's PowerPC
// movie.rel. On Dreamcast, skip the unused 4.125 MiB CRI Sofdec work buffer and 1.23 MiB 640x480 RGBA8 capture
// texture so the native MPEG-1 decoder has ~4.2 MiB of contiguous Main RAM available during movie playback.

void MovieState::init(const char *filename) {
#if !defined(__DREAMCAST__)
    reset_movie_state();
#endif
    handle = NULL;
    memset(&init_params, 0, sizeof(init_params));
    memset(pad_18, 0, sizeof(pad_18));
    memset(&create_params, 0, sizeof(create_params));
    pad_48 = 0;
    memset(pad_4C, 0, sizeof(pad_4C));
    status = 0;
    memset(&frame, 0, sizeof(frame));
    buffer = NULL;
    work = NULL;
    memset(this->filename, 0, sizeof(this->filename));
    pad_C4 = 0;
    pad_C8 = 0;
#if defined(__DREAMCAST__)
    buffer = xmalloc(64);
#else
    buffer = xmalloc(0x420000);
#endif
    handle = NULL;
    pad_C8 = 1;
    pad_C4 = 0;
    strcpy(this->filename, filename);
    init_params.vsync_hz = 59.94f;
    init_params.display_cycle = 1;
    init_params.display_latency = 2;
    init_params.decode_server = 0;
    mwPlyInitSfdFx_hook(&init_params);
}
