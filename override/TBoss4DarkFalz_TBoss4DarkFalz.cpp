// sonar-override: psov3 .text:0x8004BD58 portability
// Dark Falz's technique levels and its hit power are battle movement parameter 0x36's integer words 0, 1 and 2,
// read through TBoss4Type2Params, which types the two levels saddr: eight bytes each on the host, so the view's
// levels and power lie at other words of the record than the console's (a level would take two of its words as
// one). They are read as the record's own integer words, values.integers[0] to [2]. Retired when the decomp types
// the levels s32 (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
TBoss4DarkFalz::TBoss4DarkFalz(TObject *parent, EnemyPlacement *set_data) : TObjEnemy(parent) {
    m_name = TBoss4DarkFalz::name;
    reset_child_ids();
    if (set_data->child_count != 0x200) {
        return;
    }
    dark_falz_controller_instance = this;
    apply_set_data(set_data);
    copy_set_entry(&dark_falz_set_entry, set_data);
    dark_falz_set_entry.child_count = 0;
    clear_lobby_object_state();
    VecCopy(&prev_position, VecCopy(&home_position, VecCopy(&center, &position)));
    VecCopy(&body_center, &position);
    velocity.x = velocity.y = velocity.z = 0.0f;
    target = 0;
    if (game_difficulty_selection == 0) {
        bind_enemy_combat_stats(register_boss(0x37), dispatch_shared_handler_b(0x37), register_object(0x37));
    } else {
        bind_enemy_combat_stats(register_boss(0x38), dispatch_shared_handler_b(0x38), register_object(0x38));
    }
    register_entity_by_id(this);
    actorFlags |= 0x02000000;
    update_visible_flag();
    active_player_count = count_active_players();
    TBoss4DarkFalz::type1_instance = 0;
    TBoss4DarkFalz::type2_instance = 0;
    TBoss4DarkFalz::type3_instance = 0;
    intro_tower = NULL;
    fade = create_boss4_fade();
    minions_spawned = 0;
    minions_lost = 0;
    create_boss4_zako_draw(this);
    init_music_sequencer(4);
    dark_falz_form_index = 0;
    roar_timer = 0;
    boss4_type2_rafoie_level = dispatch_shared_handler_a(0x36)->values.integers[0];
    if (boss4_type2_rafoie_level < 0 || boss4_type2_rafoie_level > 0xE) {
        boss4_type2_rafoie_level = 0;
    }
    boss4_type2_rabarta_level = dispatch_shared_handler_a(0x36)->values.integers[1];
    if (boss4_type2_rabarta_level < 0 || boss4_type2_rabarta_level > 0xE) {
        boss4_type2_rabarta_level = 0;
    }
    push_players_out_of_zone(0);
    state_index = -1;
    change_state(1);
}
