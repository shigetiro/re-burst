// sonar-override: psov3 .text:0x8001CD90 portability
// The original copies the cursor position from the address of the Vec calc_loading_cursor_pos returns, which
// CodeWarrior allows and a host compiler rejects as the address of a temporary. It copies it from a named one.
void TLoadingCur::run_task() {
    Self_8001CD90 *self = (Self_8001CD90 *)this;
    f32 x;
    f32 y;
    u32 flags;
    void *p;
    f32 z;
    x = 0.0f;
    y = x;
    x += 0.0078125f * (f32)controller_input_state.s34;
    y -= 0.0078125f * (f32)controller_input_state.s36;
    x += 0.0078125f * (f32)controller_input_state.s38;
    y -= 0.0078125f * (f32)controller_input_state.s3A;
    flags = controller_input_state.f20;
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
    p = controller_input_state.f160;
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
    self->f38 += 0.51f * x;
    this->m_3c += 0.51f * y;
    self->f40 += (z = 0.0f);
    this->m_20 += self->f38;
    self->f24 += this->m_3c;
    self->f28 += self->f40;
    self->f38 *= 0.9f;
    this->m_3c *= 0.9f;
    self->f40 *= 0.9f;
    {
        Vec pos = calc_loading_cursor_pos((Obj_8001CBC4 *)this);
        VecCopy((Vec *)self->f44, &pos);
    }
    update_camera_facing_offset();
    if (0.0f != x || 0.0f != y) {
        if (is_split_screen() != 0) {
            play_persistent_sound(0x53C10, this, (u8 *)this + 0x2C, 0, 1);
        } else {
            play_persistent_sound(0x53C10, this, (u8 *)this + 0x2C, 0, 0);
        }
    }
}
