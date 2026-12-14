// sonar-override: psov3 .text:0x8000FAE4 seam
// The game's systems set up at boot: the game's lines, the render mode the SDK's GXNtsc480IntDf as the video seam gives
// it (seam/video.c), without GXSetPixelFmt, which turns the EFB to 6 bits a channel with alpha for what follows. The
// port's frame is drawn into sonarlib's render targets, whose formats are the host's, 8 bits a channel: the frame's
// colors are not taken to 6 bits, a look the port does not reproduce. The three tables' sizes are their records'
// counts by the host's records, as the port's layout pass writes the game's own byte counts (it leaves this text).
#include "preburst_seam.h"

void init_game_systems(void) {
    VideoSystemConfig cfg;
    void *lo;
    u8 *hi;
    u32 size;
    u8 *start;

    PADSetSpec(5);
    OSInit();
    DVDInit();
    VIInit();
    PADInit();
    reset_projection_state();
    lo = OSGetArenaLo();
    hi = (u8 *)OSGetArenaHi();
    cfg.render_mode = NULL;
    cfg.render_mode = (GXRenderModeObj *)preburst_render_mode(PREBURST_RENDER_MODE_NTSC_480_INT_DF);
    cfg.present_interval = 2;
#if defined(__DREAMCAST__)
    // Dreamcast renders via sonarlib FixedSink + KOS PvrDriver (dedicated 8 MB VRAM); GameCube XFB/FIFO buffers are unused.
    // Reclaim the 1.48 MB XFB/FIFO reservation and unify texture buffers onto sys_heap_handle (override/alloc_buffer_from_heap.cpp)
    // so 99.9% of the Dreamcast main arena is one contiguous heap.
    {
        static u8 dc_xfb_a[64] __attribute__((aligned(32)));
        static u8 dc_xfb_b[64] __attribute__((aligned(32)));
        static u8 dc_fifo[64] __attribute__((aligned(32)));
        (void)size;
        cfg.display_framebuffer = dc_xfb_a;
        cfg.draw_framebuffer = dc_xfb_b;
        cfg.fifo_buffer = dc_fifo;
        cfg.fifo_size = sizeof(dc_fifo);
        cfg.heap = (u8 *)OSInitAlloc((void *)OSRoundUp32B(lo), hi, 2);
        cfg.heap_size = 0x100u;
        start = cfg.heap + cfg.heap_size;
    }
#else
    size = calc_framebuffer_size_bytes(NULL);
    cfg.display_framebuffer = (u8 *)OSRoundUp32B(lo);
    cfg.fifo_size = 0x40000;
    cfg.draw_framebuffer = cfg.display_framebuffer + size;
    cfg.fifo_buffer = cfg.draw_framebuffer + size;
    cfg.heap = (u8 *)OSInitAlloc(cfg.fifo_buffer + 0x40000, hi, 2);
    cfg.heap_size = 0x518000;
    start = cfg.heap + 0x518000;
#endif
    init_system_heap_and_global_allocator(start, hi - start);
    init_video_and_gx(&cfg);
    OSSetArenaLo(hi);
    texture_state_buffer = (GinjaTextureState *)xmalloc(740 * sizeof(GinjaTextureState));
    texture_surface_buffer = (GinjaSurfaceState *)xmalloc(740 * sizeof(GinjaSurfaceState));
    init_texture_tables(texture_state_buffer, 740, texture_surface_buffer, 740);
    init_light_globals(0, 0);
    set_model_render_flags(0x100000);
#if defined(__DREAMCAST__)
    // ChunkModelDraw's vertex cache uses 64 B/vertex; 2,048 vertices (128 KiB) comfortably covers PSO's chunk models
    // while reclaiming 384 KiB of Dreamcast's constrained sys_heap_handle.
    resource_decompress_buffer = (u8 *)xmalloc(0x20000);
    motion_blend_buffer = xmalloc(MOTION_BLEND_BUFFER_SIZE);
    anim_model_matrix_array = (Mtx34 *)xmalloc(110 * sizeof(Mtx34));
    init_chunk_draw((ChunkCachedVertex *)resource_decompress_buffer, 0x800);
#else
    resource_decompress_buffer = (u8 *)xmalloc(RESOURCE_DECOMPRESS_BUFFER_SIZE);
    motion_blend_buffer = xmalloc(MOTION_BLEND_BUFFER_SIZE);
    anim_model_matrix_array = (Mtx34 *)xmalloc(110 * sizeof(Mtx34));
    init_chunk_draw((ChunkCachedVertex *)resource_decompress_buffer, 0x2000);
#endif
    set_frame_update_callback(poll_input_devices_frame);
    player_matrix_stack_buffer = xmalloc(32 * sizeof(Mtx34));
    init_matrix_stack(player_matrix_stack_buffer, 32);
    set_matrix_identity(0);
    init_pad_slots_and_read(0, 0, 0);
    enable_display_copy_filter();
    init_pad_rumble();
    init_pad_state();
    set_shape_vertex_buffer((u32 *)motion_blend_buffer);
    keyboard_input_buffer = (DebugTextRecord *)xmalloc(128 * sizeof(DebugTextRecord) + 2048);
    init_debug_text_buffer(keyboard_input_buffer, 128, 2048);
    set_debug_text_color(-1);
    set_debug_text_scale(12);
    init_gx_lighting_defaults();
    install_depth_alpha_state();
#if !defined(__DREAMCAST__)
    // sonarlib's card kit ignores Dolphin SDK's 80 KiB CARDMountAsync work area; skip allocating it on Dreamcast.
    alloc_buffer();
#endif
    reset_main_phase_state();
    hardware_keyboard_state.reset_input();
    init_buffers();
    main_task.init_main_task();
    init_quest_vm_stub();
    init_adx_audio_system();
    init_download_state();
    load_menu_font();
    load_now_loading_texture();
    chara_making_init_stub();
    TAdSinglePlyChrSelectGC::init_char_select_globals();
    reset_sound_request_state();
    wait_for_sound_init();
    load_info_icon();
    alloc_item_drop_memory_pool();
    alloc_player_motion_aram();
    TAdWarningBaseGC::init_heap();
    load_ask_dictionary();
    request_chara_making_archives();
    load_effect_resources();
    init_particle_sprite_atlas();
    init_particle_buffer();
    init_disc_error_messages();
    init_keyboard_buffer();
    TAdPlayerLoadGC::load_banner_files();
    load_player_data();
    init_account_entries();
    load_ha_u032_kage();
    system_init_stub();
    reset_story_select();
    gba_init();
    load_ply_level_tbl();
    verify_game_file_integrity();
    handle_flag2_request();
}
