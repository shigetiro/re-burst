// sonar-override: psov3 .text:0x8023EAC4 change
// The Hunter's License from the chosen server's entry (seam/online.cpp, preburst_online_license; docs/architecture.md,
// Online play). On the console this opens the serial number and access key's screen (state 15), and then the
// password's, which take the character's own license or ask the player for one. When the server the player chose has
// a license of its own, made for it on its first connect or written in its entry's license file, the serial, the
// access key and the password are filled here as those screens fill them from the character (initialize_serial_input,
// set_access_key and TAdEnterPasswordGC::set_password), and the online phase is asked for as the password's screen asks
// for it then: the screens are not shown. With none (no server chosen, or an entry that takes the character's own
// license), the game's screens open as on the console. No pso-decomp change retires it: it is the port's change of
// behavior, its online play on any server.
#include "preburst_seam.h"
#include "pso/ui/keyboard/SystemBootInit.h"
#include "pso/system/MainPhase.h"

void TAdMultiChgGameModeGC::open_enter_serial_access_scene() {
    preburst_license license;
    if (preburst_online_license(&license) != 0) {
        TAdEnterSerialAccessGC::initialize_serial_input(license.serial);
        TAdEnterSerialAccessGC::set_access_key(license.access_key);
        TAdEnterPasswordGC::set_password(license.password);
        memset(&license, 0, sizeof(license));
        request_main_phase(MAIN_PHASE_ONLINE);
        return;
    }
    TAdMultiChgGameModeGC::sync_mode_state();
    multi_chg_game_mode_state = 15;
    game_mode_scene_change_state = 1;
}
