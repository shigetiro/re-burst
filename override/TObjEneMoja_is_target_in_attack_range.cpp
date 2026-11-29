// sonar-override: psov3 .text:0x800ADEDC portability
// The Moja's check of its target's range, as the game's own, with the movement helpers it calls given their Vec by
// value. The unit declares select_enemy_destination, copy_position_if_valid and enemy_pursue_point with the Vec as a
// pointer (TObjEneMoja.cpp, its declarations at the top), and the definitions take it by value (TObjChara.cpp). On the
// console CodeWarrior passed a Vec by value as the address of a copy, so the pointer the unit passed was read as the
// Vec; on the host a Vec by value goes in the vector registers, and the callee reads whatever they hold. Each call goes
// through the definition's own type, with the Vec the unit pointed at: a copy the unit never reads again, so the
// callee's changes to its Vec go nowhere as on the console. Found by GCC's LTO link (-Wlto-type-mismatch,
// tests/declarations.toml); retired when TObjEneMoja.cpp declares the three as TObjChara.cpp defines them.
s32 TObjEneMoja::is_target_in_attack_range() {
    s32 angd;
    s32 lim;
    s32 i;
    f32 sq;
    f32 dist;
    f32 radius;
    TObjChara *t;
    CollisionBody *c;
    Vec d;
    if (this->mode > 1 && (t = this->target) != NULL &&
        this->attack_params != NULL && !(t->actorFlags & 0x02000800)) {
        dist = calc_xz_distance_sq(this, t, &d);
        angd = angle_difference_abs(this->rotation.y,
                                    (s32)(10430.38043493439 * atan2_float(d.x, d.z)));
        c = this->target->bodies;
        if (c != NULL) {
            radius = c->radius;
        } else {
            radius = 10.0f;
        }
        for (i = 0; i < 3; i++) {
            this->attack_params = moja_attack_params[i + (this->variant) * 3];
            sq = (radius + this->attack_params->get_attack_range()) *
                 (radius + this->attack_params->get_attack_range());
            lim = this->attack_params->get_attack_angle();
            if (dist <= sq && angd <= lim) {
                this->attack = i;
                switch (this->attack) {
                case 0:
                    if (this->attackSequence == -1) {
                        this->attackSequence = 0;
                    }
                    return 1;
                case 1:
                    if (this->attackSequence != -1 && !(this->techniqueChance < 0.00001f)) {
                        if (random_ratio() < this->techniqueChance) {
                            return 1;
                        }
                        this->attackSequence = -1;
                        {
                            Vec v = body_center;
                            reinterpret_cast<s32 (*)(TObjChara *, Vec, s32)>(select_enemy_destination)(this, v, 1);
                        }
                        {
                            Vec v2 = body_center;
                            reinterpret_cast<s32 (*)(TObjChara *, Vec)>(copy_position_if_valid)(this, v2);
                        }
                    }
                    break;
                case 2:
                    if (this->attackSequence != -1) {
                        if (22500.0f < dist && random_ratio() < this->jumpChance) {
                            return 1;
                        }
                        this->attackSequence = -1;
                        {
                            Vec v = body_center;
                            reinterpret_cast<s32 (*)(TObjChara *, Vec, s32)>(select_enemy_destination)(this, v, 1);
                        }
                        {
                            Vec v2 = body_center;
                            reinterpret_cast<s32 (*)(TObjChara *, Vec)>(copy_position_if_valid)(this, v2);
                        }
                    }
                    break;
                }
            }
        }
    }
    return 0;
}
