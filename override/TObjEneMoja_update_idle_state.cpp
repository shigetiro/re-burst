// sonar-override: psov3 .text:0x800AEBB8 portability
// The Moja's idle state, as the game's own, with the movement helpers it calls given their Vec by value. The unit
// declares select_enemy_destination, copy_position_if_valid and enemy_pursue_point with the Vec as a pointer
// (TObjEneMoja.cpp, its declarations at the top), and the definitions take it by value (TObjChara.cpp). On the console
// CodeWarrior passed a Vec by value as the address of a copy, so the pointer the unit passed was read as the Vec; on
// the host a Vec by value goes in the vector registers, and the callee reads whatever they hold. Each call goes through
// the definition's own type, with the Vec the unit pointed at: a copy the unit never reads again, so the callee's
// changes to its Vec go nowhere as on the console. Found by GCC's LTO link (-Wlto-type-mismatch,
// tests/declarations.toml); retired when TObjEneMoja.cpp declares the three as TObjChara.cpp defines them.
void TObjEneMoja::update_idle_state() {
    switch (phase) {
    case 0:
    default: {
        Vec dest = home_position;
        if (reinterpret_cast<s32 (*)(TObjChara *, Vec, s32)>(select_enemy_destination)(this, dest, 7) != 0) {
            Vec cur = body_center;
            reinterpret_cast<s32 (*)(TObjChara *, Vec)>(copy_position_if_valid)(this, cur);
        }
        switch (appearance) {
        case 0:
            phase = 1;
            break;
        }
        break;
    }
    case 1:
        advance_animation();
        enemy_wander_home(movementParameters->move_speed, 100.0f, 100.0f,
            movementParameters->turn_speed);
        break;
    }
    refresh_collision_body_centers();
    clear_actor_flags(0x200000);
}
