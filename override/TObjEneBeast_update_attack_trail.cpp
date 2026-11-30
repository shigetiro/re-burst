// sonar-override: psov3 .text:0x80091EA4 portability
// The claw trail's update, as the game's own, with its two trail points in one array. The original transforms the
// sampled pair into pos with matrix_mult_vec_array(..., &pos, 2), which writes two Vecs from pos's address, and passes
// dir as the second point: the console's frame held pos at 8(r1) and dir at 20(r1), right after it, so the second write
// landed in dir. A host compiler lays the locals out its own way: GCC's stack protector stopped the port at a Booma's
// attack in Forest 1 ("stack smashing detected"), and the pair may land anywhere else. Here pos and dir are pts[0] and
// pts[1], the console's layout made explicit. Retired by the decompilation declaring the two points as one Vec array,
// as TObjEneMoja's and TObjEneBm9Mericarol's trails already are, once that still matches.
void TObjEneBeast::update_attack_trail() {
    Vec pts[2];
    Vec *entry;
    s32 idx;
    TAttackTraceStrip *eff;
    if (this->frame < 12.0f) {
        switch (this->requested_action) {
        case 3:
            entry = beast_claw_trail_instance->lookup(this->frame);
            idx = 0;
            break;
        case 4:
            entry = boss4_type3_instance->lookup(this->frame);
            idx = 1;
            break;
        default:
            entry = 0;
            break;
        }
        if (entry != 0) {
            push_matrix();
            set_matrix_identity(0);
            post_translate_matrix(&position.x);
            rotate_matrix_y(0, this->rotation.y);
            matrix_mult_vec_array(NULL, entry, pts, 2);
            pop_matrix();
            eff = attack_trails[idx];
            if (eff != NULL) {
                eff->add_segment(&pts[0], &pts[1]);
            }
        }
    }
}
