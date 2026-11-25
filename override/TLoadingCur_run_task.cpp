// sonar-override: psov3 .text:0x8001CD90 portability
// The original copies the cursor position from the address of the Vec calc_loading_cursor_pos returns, which
// CodeWarrior allows and a host compiler rejects as the address of a temporary. It copies it from a named one.
void TLoadingCur::run_task() {
    f32 x;
    f32 y;
    u32 flags;
    ControllerInputContext *p;
    f32 z;
    x = 0.0f;
    y = x;
    x += 0.0078125f * (f32)controller_input_state.controllers[0].stick_x;
    y -= 0.0078125f * (f32)controller_input_state.controllers[0].stick_y;
    x += 0.0078125f * (f32)controller_input_state.controllers[0].cstick_x;
    y -= 0.0078125f * (f32)controller_input_state.controllers[0].cstick_y;
    flags = controller_input_state.controllers[0].buttons;
    if (flags & 0x10) {
        y += 1.0f;
    }
    if (flags & 0x20) {
        y -= 1.0f;
    }
    if (flags & 0x80) {
        x += 1.0f;
    }
    if (flags & 0x40) {
        x -= 1.0f;
    }
    p = &controller_input_state.keyboard;
    if (test_previous_buttons_color(p, 0x10) != 0) {
        y += 1.0f;
    }
    if (test_previous_buttons_color(p, 0x20) != 0) {
        y -= 1.0f;
    }
    if (test_previous_buttons_color(p, 0x80) != 0) {
        x += 1.0f;
    }
    if (test_previous_buttons_color(p, 0x40) != 0) {
        x -= 1.0f;
    }
    velocity.x += 0.51f * x;
    velocity.y += 0.51f * y;
    velocity.z += (z = 0.0f);
    offset.x += velocity.x;
    offset.y += velocity.y;
    offset.z += velocity.z;
    velocity.x *= 0.9f;
    velocity.y *= 0.9f;
    velocity.z *= 0.9f;
    {
        Vec cursor = calc_loading_cursor_pos(this);
        VecCopy(&anchor, &cursor);
    }
    update_camera_facing_offset();
    if (0.0f != x || 0.0f != y) {
        if (is_split_screen() != 0) {
            play_persistent_sound(0x53C10, this, &pos, 0, 1);
        } else {
            play_persistent_sound(0x53C10, this, &pos, 0, 0);
        }
    }
}
