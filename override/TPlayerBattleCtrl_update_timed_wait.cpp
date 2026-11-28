// sonar-override: psov3 .text:0x801C484C portability
// The console's boot left the bus clock at 0x800000F8, where the SDK's headers declare __OSBusClock. A host maps
// nothing there, so this reads the SDK's global, which the SDK kit defines and OSInit sets. Everything else is the
// game's.
extern "C" u32 __OSBusClock;

void TPlayerBattleCtrl::update_timed_wait() {
    s32 secs;
    s32 rem;
    switch (state_20) {
    case 0:
        start_duel_battle();
        state_20 = 1;
    case 1:
        if (check_team_balance(1) != 0) {
            send_battle_mode_params(5, 0, 0);
            return;
        }
        secs = (OSGetTime() - start_time) / (__OSBusClock / 4);
        rem = time_limit - secs;
        time_left = rem > 0 ? rem : 0;
        TWindowCtrl::set_timer_window_time(time_left);
        if (time_left == 0) {
            state_24 = 3;
            send_battle_mode_params(3, 0, 0);
            return;
        }
        if (check_battle_end() != 0) {
            if (--end_wait <= 0) {
                state_24 = 3;
                send_battle_mode_params(3, 0, 0);
            }
        } else {
            end_wait = 300;
        }
        update_battle_sync(secs);
        if (--state_send_wait <= 0) {
            send_battle_mode_state();
            state_send_wait = 90;
        }
        calc_player_rankings();
        break;
    case -1:
        break;
    }
}
