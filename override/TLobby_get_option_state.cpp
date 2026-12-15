// sonar-override: psov3 .text:0x80134CC8 change
// Online split-screen: force TCP relay (disable_udp = 1) so multiple local virtual clients never collide on UDP
// port 4000.
#include "online_split.h"

s32 TLobby::get_option_state() {
    if (online_split_is_active()) {
        return 1;
    }
    switch (TWindowOptionCtrl::get_udp_option()) {
    case 0:
        return net_session_mode;
    case 1:
        return 0;
    case 2:
        return 1;
    default:
        return 0;
    }
}
