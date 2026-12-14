// sonar-override: psov3 .text:0x8023EAC4 change
// The server list (seam/online_scenes.cpp; docs/architecture.md, Online play). On the console this opens the serial
// number and access key's screen (state 15), and then the password's, which take the character's own license or ask
// the player for one. Here it opens the list of servers to connect to (create_mode_scene's override, state 30), where
// the player picks one or adds one by its address. The server picked connects with its own Hunter's License, made for
// it on its first connect or written in its entry's license file, filled as the console's screens fill the
// character's (preburst_online_license), and the screens are not shown; an entry that takes the character's own
// license opens them as on the console. No pso-decomp change retires it: it is the port's change of behavior, its
// online play on any server.
#include "online_scenes.h"

void TAdMultiChgGameModeGC::open_enter_serial_access_scene() {
    save_previous_scene();
    current_game_mode_scene = static_cast<game_mode_scene_id>(preburst_server_list_state);
    game_mode_scene_change_state = GAME_MODE_SCENE_CHANGE_DESTROY_CURRENT;
}
