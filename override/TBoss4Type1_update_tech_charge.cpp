// sonar-override: psov3 .text:0x8005294C portability
// Dark Falz's technique levels and its hit power are battle movement parameter 0x36's integer words 0, 1 and 2,
// read through TBoss4Type2Params, which types the two levels saddr: eight bytes each on the host, so the view's
// levels and power lie at other words of the record than the console's (a level would take two of its words as
// one). They are read as the record's own integer words, values.integers[0] to [2]. Retired when the decomp types
// the levels s32 (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TBoss4Type1::update_tech_charge() {
    s32 idx;
    Vec *ent;
    TParticleCtrl *particle;
    idx = state - 8;
    ent = &core_positions[idx];
    if (anim_frame > 17.0f) {
        if (parts[8] != 0) {
            TParticleCtrl::release(parts[8]);
            parts[8] = 0;
        }
    } else if (anim_frame >= 8.0f && parts[8] == 0) {
        if ((parts[8] = create_particle_emitter(ent, 0xF7)) != 0) {
            parts[8]->set_flags(0x40);
        }
    }
    if (anim_frame >= 8.0f && anim_frame <= 17.0f) {
        play_persistent_sound(0x4003B512, this, &position, 0, 1);
    }
    if (state_timer == 0x26) {
        if ((particle = spawn_particle_effect(ent, 0xFD)) != 0) {
            particle->set_flags(0x40);
        }
        play_sound_effect(0x4003A813, &position, 0, 1);
        if (idx == 0) {
            BattleMovementParams *params = dispatch_shared_handler_a(0x36);
            TTecRaBarta::create(this, &grid_target, &grid_target, params->values.integers[1]);
        } else {
            BattleMovementParams *params = dispatch_shared_handler_a(0x36);
            TTecRaFoie::create(this, &grid_target, &grid_target, params->values.integers[0]);
        }
        start_pad_rumble_all(0xC0, 0xF);
    }
    if (--state_timer < 0) {
        set_state(1);
    }
}
