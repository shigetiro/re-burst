// sonar-override: psov3 .text:0x8013B56C portability
// The decompilation declares the marker's offset an s32 and hands its address on as a Vec, which
// offset_point_toward_camera fills with 12 bytes and translate_matrix_vec3 reads: the console's frame had room past
// it, the host's does not. The offset is declared a Vec here. Retired by the decompilation declaring it a Vec, if the
// function still matches.
void render_marker(TMainCursor *main_cursor) {
    Vec offset;
    f32 y;

    begin_effect_render();
    y = main_cursor->height;
    push_matrix();
    offset_point_toward_camera(&main_cursor->position, &offset, main_cursor->size);
    translate_matrix_vec3((u8 *)(0), (u8 *)&offset);
    rotate_matrix_y(0, camera_ctrl_instance->yaw);
    push_matrix();
    rotate_matrix_z(0, 0x2AAA);
    translate_matrix(0, cursor_float_zero, y, cursor_float_zero);
    main_cursor->update_photon_chair();
    main_cursor->update_chair();
    pop_matrix();
    push_matrix();
    rotate_matrix_z(0, 0x7FFF);
    translate_matrix(0, cursor_float_zero, y, cursor_float_zero);
    main_cursor->update_photon_chair();
    main_cursor->update_chair();
    pop_matrix();
    push_matrix();
    rotate_matrix_z(0, 0xD554);
    translate_matrix(0, cursor_float_zero, y, cursor_float_zero);
    main_cursor->update_photon_chair();
    main_cursor->update_chair();
    pop_matrix();
    pop_matrix();
    end_effect_render();
}
