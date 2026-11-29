// sonar-override: psov3 .text:0x8007BA98 portability
// run_load_callback_table counts a table's entries as its size over sizeof(LoadFrameEntry) (TFontSmallTask.cpp:263),
// and this function gives it the session table's and the field table's sizes in the console's bytes, 0xE8 and 0x20
// (li r4, 0xe8 and li r4, 0x20), 29 and 4 entries of two 4-byte pointers. On the host an entry is two 8-byte
// pointers, so the 0xE8 bytes ran the first 14 of the session table's 29 loads: the capture texture's
// (reset_and_init_capture_texture, the 17th) was not created, and TCameraCapturePass::render crashed in
// capture_viewport_texture on Pioneer 2's first frame, on the entry the game mode select's release had left NULL. Here
// each table is given its own size, sizeof, as offline_game_scene_callbacks are (OfflineGameScene.cpp:599), which is
// 0xE8 and 0x20 on the console. Retired by the decompilation giving both sizes by sizeof, if the function still
// matches.
s32 TLobby::run_lobby_load_tables() {
    s32 second_result;
    s32 first_result;
    first_result = run_load_callback_table(session_resource_callbacks, sizeof(session_resource_callbacks));
    if (first_result == 0) {
        return first_result;
    }
    if ((get_current_floor_area() != AREA_PIONEER2_EP1) && (get_current_floor_area() != AREA_LOBBY) && (get_current_floor_area() != AREA_PIONEER2_EP2)) {
        second_result = run_load_callback_table(field_resource_callbacks, sizeof(field_resource_callbacks));
        if (second_result == 0) {
            return second_result;
        }
    }
    if (get_current_floor_area() == AREA_LOBBY) {
        load_obj_lobby_main();
        load_lobby_textures();
        load_player_tex_texture();
    }
    return 1;
}
