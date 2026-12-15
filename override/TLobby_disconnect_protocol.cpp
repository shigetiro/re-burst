// sonar-override: psov3 .text:0x80134D74 change
// Online split-screen: fan out 0x05 logout across all companion seats when disconnecting.
#include "online_split.h"

void TLobby::disconnect_protocol() {
    TProtocol *protocol;
    protocol = protocol_instance;
    if (protocol != NULL) {
        protocol->send_logout();
    }
    online_split_send_logout_all();
}
