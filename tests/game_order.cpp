// The game's expressions whose order C leaves open, a variable changed and read in one expression, against the order
// the console's code gives: each quest opcode below reads its three registers as reg[a] + reg[a + 1] / reg[a + 2]
// (qst_op_ba_meseta_score at 0x801ECA88, for one), where the decompilation writes reg[b] / reg[++b]. GCC and Clang
// may read either side first; this checks the order the host's build took. sonarlib's docs/porting.md, Types and
// compiler rules.
#include "types.h"
#include "pso/player/TPlayerBattleCtrl.h"
#include "pso/quest/QuestOpcodeTables.h"
#include "pso/quest/QuestVm.h"

#include <cstdio>
#include <cstring>

// TOMine.cpp's, which no header of the decompilation declares.
extern f32 mine_trap_attack_power;

namespace {

int failures = 0;

void check(bool ok, const char *what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_order.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

QuestValue registers[256];

// Registers a, a + 1 and a + 2 as 3, 10 and 4, each index wrapped to the 8 bits the game casts it to: 3 + 10 / 4. Read
// the other way, the division is of one register by itself, 3 + 1.
f32 three_registers(s32 a) {
    std::memset(registers, 0, sizeof(registers));
    registers[(u8)a].i = 3;
    registers[(u8)(a + 1)].i = 10;
    registers[(u8)(a + 2)].i = 4;
    return 5.5f;
}

void scores(s32 a) {
    struct Opcode {
        void (*run)(s32);
        f32 *score;
    };
    const Opcode opcodes[] = {
        {qst_op_ba_meseta_score, &battle_meseta_score},
        {qst_op_ba_enemy_death_score, &battle_enemy_death_score},
        {qst_op_ba_enemy_kill_score, &battle_enemy_kill_score},
        {qst_op_ba_player_death_score, &battle_player_death_score},
        {qst_op_ba_player_kill_score, &battle_player_kill_score},
        {qst_op_ba_enemy_take_damage_score, &battle_enemy_take_damage_score},
        {qst_op_ba_enemy_give_damage_score, &battle_enemy_give_damage_score},
        {qst_op_ba_player_take_damage_score, &battle_player_take_damage_score},
        {qst_op_ba_player_give_damage_score, &battle_player_give_damage_score},
    };
    for (const Opcode &opcode : opcodes) {
        f32 want = three_registers(a);
        *opcode.score = 0.0f;
        opcode.run(a);
        CHECK(*opcode.score == want);
    }
}

void trap_damage(s32 a) {
    f32 want = three_registers(a);
    f32 kept = mine_trap_attack_power;
    qst_op_set_trap_damage(a);
    CHECK(mine_trap_attack_power == want);
    mine_trap_attack_power = kept;
}

} // namespace

int osp_check_order() {
    QuestValue *kept = qst_registers;
    qst_registers = registers;
    scores(20);
    scores(254);
    trap_damage(20);
    trap_damage(255);
    qst_registers = kept;
    if (failures != 0)
        std::printf("osp_order: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
