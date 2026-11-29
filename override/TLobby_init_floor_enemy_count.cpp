// sonar-override: psov3 .text:0x8020B374 portability
// The decompilation writes the enemy set row's size as 72, the console's sizeof(EnemySetRecord); the host's row is
// 0x50, with its pointer (step 16b's E3, whose readers hand the host rows' bytes). The count is sizeof's. Everything
// else is the game's. Retired by the decompilation writing the size as sizeof(EnemySetRecord), if the function still
// matches.
s32 TLobby::init_floor_enemy_count(s32 floor, u8 *source, s32 size) {
    if (init_quest_floor_enemies(floor, (EnemySetRecord *)source, size) == 1) {
        floor_enemy_set_counts[floor] = size / sizeof(EnemySetRecord);
        return 1;
    }
    floor_enemy_set_counts[floor] = -1;
    return 0;
}
