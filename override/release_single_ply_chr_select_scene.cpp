// sonar-override: psov3 .text:0x8033B264 portability
// character_select_scene_resource_callbacks is released as 0x30 bytes, the console's size of its six pairs of 4-byte
// pointers; on the host that is three pairs of 16 bytes, so the last three releases were skipped. It is released as
// its sizeof, as override/init_single_player_char_select_scene.cpp loads it (step 16d). Retired when pso-decomp passes
// the table's sizeof (reports/pso-decomp-16d-e8000a1d.md). Everything else is the game's.
void release_single_ply_chr_select_scene(void) {
    main_task.delete_layer_children();
    stop_audio_streams();
    set_and_notify(0);
    call_funcs_reverse(&character_select_scene_resource_callbacks, sizeof(character_select_scene_resource_callbacks));
    render_tick();
}
