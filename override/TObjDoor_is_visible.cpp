// sonar-override: psov3 .text:0x8018EA2C portability
// Whether a door is near enough, or on screen, to draw. project_world_to_screen writes the point's x and y, two
// floats (MatrixVector.cpp:89-90), and the game's local is one float, so on the console its y went to the next word
// of the stack frame. The host's compiler guards its frames, and the first door Forest 1 draws aborted with "stack
// smashing detected" in TObjDoor::render (measured, 16c-opens6.log). The local is the two floats here; the test is
// the game's, on x alone. Retired when pso-decomp gives is_visible a local of two floats (TObjDoor.cpp:224).
s32 TObjDoor::is_visible(f32 far_dist, f32 near_dist) {
    f32 screen[2];
    f32 dist = xyz_distance_squared(&this->position, &camera_ctrl_instance->pos);
    if (dist > far_dist * far_dist) {
        return 0;
    }
    if (dist < near_dist * near_dist) {
        return 1;
    }
    project_world_to_screen(NULL, &this->position, screen);
    if (-near_dist <= screen[0] && screen[0] <= 640.0f + near_dist) {
        return 1;
    }
    return 0;
}
