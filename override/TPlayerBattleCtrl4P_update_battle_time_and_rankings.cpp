// sonar-override: psov3 .text:0x80311FA0 portability
// The console's boot left the bus clock at 0x800000F8, where the SDK's headers declare __OSBusClock. A host maps
// nothing there, so this reads the SDK's global, which the SDK kit defines and OSInit sets. Everything else is the
// game's.
extern "C" u32 __OSBusClock;

void TPlayerBattleCtrl4P::update_battle_time_and_rankings() {
    s32 secs;
    s32 r;
    secs = (OSGetTime() - battle_start_ticks) / (__OSBusClock / 4);
    r = battle_duration - secs;
    remaining_seconds = r > 0 ? r : 0;
    TWindowCtrl::set_timer_window_time(remaining_seconds);
    if (remaining_seconds == 0) {
        set_split_screen_battle_phase(3);
        return;
    }
    if (is_battle_decided() != 0) {
        if (--result_confirm_timer <= 0) {
            set_split_screen_battle_phase(3);
        }
    } else {
        result_confirm_timer = 300;
    }
    update_timed_events(secs);
    if (--player_refresh_timer <= 0) {
        update_player_alive_flags();
        player_refresh_timer = 0x5A;
    }
    calculate_rankings();
}
