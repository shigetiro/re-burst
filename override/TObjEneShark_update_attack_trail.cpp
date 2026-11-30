// sonar-override: psov3 .text:0x800ABB38 portability
// TObjEneShark's attack trail, as the game's own, with its two trail points in one array. The original transforms the
// sampled pair into a with matrix_mult_vec_array(NULL, e, &a, 2), which writes two Vecs from a's address, and passes b
// as the second point: the console's frame held a at 8(r1) and b at 20(r1), right after it, so the second write landed
// in b. A host compiler lays the locals out its own way: GCC's stack protector stopped the port at a Booma's claw trail
// in Forest 1 ("stack smashing detected"), the same write as here. Here the pair is one array, the console's layout
// made explicit. Retired by the decompilation declaring the two points as one Vec array, as TObjEneMoja's and
// TObjEneBm9Mericarol's trails already are, once that still matches.
void TObjEneShark::update_attack_trail() {
    Vec pts[2];
    Vec *e;
    s32 idx;
    TAttackTraceStrip *trail;
    if (!(frame < 12.0f)) {
        return;
    }
    switch (requested_action) {
    case 3:
        e = shark_attack_motion_3_trail->lookup(frame);
        idx = 0;
        break;
    case 4:
        e = shark_attack4_trail_buffer->lookup(frame);
        idx = 1;
        break;
    default:
        e = 0;
        break;
    }
    if (e == 0) {
        return;
    }
    push_matrix();
    set_matrix_identity(NULL);
    post_translate_matrix(&position.x);
    rotate_matrix_y(0, rotation.y);
    matrix_mult_vec_array(NULL, e, pts, 2);
    pop_matrix();
    trail = attack_trails[idx];
    if (trail != NULL) {
        trail->add_segment(&pts[0], &pts[1]);
    }
}
