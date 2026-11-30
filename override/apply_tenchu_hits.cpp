// sonar-override: psov3 .text:0x80054DA8 portability
// Dark Falz's technique levels and its hit power are battle movement parameter 0x36's integer words 0, 1 and 2,
// read through TBoss4Type2Params, which types the two levels saddr: eight bytes each on the host, so the view's
// levels and power lie at other words of the record than the console's (a level would take two of its words as
// one). They are read as the record's own integer words, values.integers[0] to [2]. Retired when the decomp types
// the levels s32 (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void apply_tenchu_hits(TObject *source) {
    Vec *spot;
    s32 i;
    s32 n;
    TObjPlayer *player;
    s32 hit;
    s32 count;
    Vec *target;
    s32 j;
    f32 power;
    Vec pos;

    power = (f32)dispatch_shared_handler_a(0x36)->values.integers[2];
    spot = TBoss4Type2::tenchu_furu_array;
    for (i = 0; i < 0x40; i++) {
        TParticleCtrl *effect = spawn_particle_effect(spot, boss4_type1_tenchu_hit_effect_ids[i & 1]);
        if (effect != NULL) {
            effect->set_flags(0x40);
        }
        spot++;
    }
    count = TLobby::get_game_mode();
    for (n = 0; n < count; n++) {
        player = TObjPlayer::get_player_data(n);
        hit = 0;
        if (player == NULL) {
            continue;
        }
        if (is_player_in_boss_area(player->get_entity_id()) == 0) {
            continue;
        }
        target = TBoss4Type2::tenchu_furu_array;
        VecCopy(&pos, player->get_position_ptr());
        pos.y = 0.0f;
        for (j = 0; j < 0x40; j++) {
            if (xyz_distance(&pos, target) < 25.0f) {
                hit = 1;
                break;
            }
            target++;
        }
        if (hit != 0) {
            DirectAttackPayload h;
            h.kind = 0;
            h.power = power;
            player->receive_direct_attack((TObjBase *)source, h, 0, -1, -1);
        }
    }
    play_sound_effect(0x4003A818, 0, 0, 0);
    start_pad_rumble_all(0xC0, 0xF);
}
