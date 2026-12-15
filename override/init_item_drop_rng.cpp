// sonar-override: psov3 .text:0x8020A2AC change
// Online split-screen: keep Online world rules active by preserving the server-provided item_drop_server_seed
// instead of overwriting it with rand() when split-screen is active online.
#include "pso/system/GameModeQueries.h"

void init_item_drop_rng(void) {
    static const f32 seed_scale = 4294967296.0f;
    static const f32 rand_reciprocal = (1.0f / 32768.0f);
    if (is_split_screen_active() == 1 && !is_online()) {
        item_drop_server_seed = (u32)(seed_scale * (rand_reciprocal * (f32)rand()));
    }
    item_drop_rng = new SubtractiveRng(item_drop_server_seed);
    EventShuffleTable *table = static_cast<EventShuffleTable *>(::operator new(sizeof(EventShuffleTable)));
    if (table != NULL) {
        table = construct_event_shuffle_table(table, 32);
    }
    challenge_event_shuffle = table;
}
