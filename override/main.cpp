// sonar-override: psov3 .text:0x8000FD54 seam
// The game's main, which records each phase it enters for the port's end line and the boot test
// (seam/boot.cpp), and after each update lets a test's start floor be asked for (seam/floor.cpp), which does nothing
// unless the test asked for one. Otherwise the game's lines.
#include "preburst_seam.h"

void main(void) {
    MainPhaseCallback fn;
    MainPhaseCallback update;

    init_game_systems();
    while (main_phase_state.cur != MAIN_PHASE_RESET) {
        main_phase_state.result = MAIN_PHASE_RESULT_RUNNING;
        preburst_phase_enter(main_phase_state.cur);
        fn = main_phase_table[main_phase_state.cur].init;
        if (fn != NULL) {
            fn();
        }
        update = main_phase_table[main_phase_state.cur].update;
        while (main_phase_state.result == MAIN_PHASE_RESULT_RUNNING && update != NULL) {
            update();
            actor_frame_tick++;
            preburst_floor_poll();
        }
        fn = main_phase_table[main_phase_state.cur].exit;
        if (fn != NULL) {
            fn();
        }
        switch (main_phase_state.result) {
        case MAIN_PHASE_RESULT_REQUESTED:
        case MAIN_PHASE_RESULT_QUEUED:
        case MAIN_PHASE_RESULT_FALLBACK:
            main_phase_state.prev = main_phase_state.cur;
            main_phase_state.cur = main_phase_state.next;
            break;
        }
    }
    shutdown_and_reset_system();
}
