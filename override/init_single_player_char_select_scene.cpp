// sonar-override: psov3 .text:0x8033B39C portability
// The six load and release pairs of character_select_scene_resource_callbacks are run as 0x30 bytes, the console's size
// of the table, two 4-byte pointers a pair; on the host a pair is 16 bytes, so 0x30 ran the first three and left the
// back text's texture, the main window control's reset and the soft keyboard's menu undone (step 16d, found with
// Barba Ray's table, override/TBoss7DeRolLeC_load_resources.cpp). The table is run as its sizeof, as
// override/release_single_ply_chr_select_scene.cpp releases it. Retired when pso-decomp passes the table's sizeof
// (reports/pso-decomp-16d-e8000a1d.md). Everything else is the game's.
void init_single_player_char_select_scene(void) {
    set_copy_clear_color_argb(0, 0, 0);
    reset_controller_input_state();
    run_load_callback_table(&character_select_scene_resource_callbacks,
                            sizeof(character_select_scene_resource_callbacks));
    init_menu_scene_lights(&default_scene_light_config, 4);
    new TCameraCtrl(tl_camera);
    Vec a = char_select_camera_position;
    Vec b = char_select_camera_target;
    TCameraCtrl::select_active_controller(9);
    set_active_camera_pose(&a, &b);
    new TWindowCtrlMain();
    new TCharSaveSequence();
    set_fallback_main_phase(MAIN_PHASE_TITLE);
    char_save_message_flags = 0;
    play_area_music("title.adx");
    set_and_notify(-900);
    lobby_rule_settings.reset_settings_to_default();
    render_tick();
}
