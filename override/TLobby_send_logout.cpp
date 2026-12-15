// sonar-override: psov3 .text:0x8013998C change
// Online split-screen: fan out 0x05 logout across all companion seats alongside Seat 0.
#include "online_split.h"

void TLobby::send_logout() {
    if (protocol_instance != NULL) {
        protocol_instance->send_logout();
    }
    online_split_send_logout_all();
}
