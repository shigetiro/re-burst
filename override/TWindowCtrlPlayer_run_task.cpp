// sonar-override: psov3 .text:0x8024E188 change
// Online split-screen: bind ActiveClientScope during TWindowCtrlPlayer::run_task so per-player HUD/menu actions
// route outbound commands through the owning seat.
#include "online_split.h"

void TWindowCtrlPlayer::run_task() {
    ActiveClientScope scope(client_id);
    update_open_sequence();
    run_all_updates();
}
