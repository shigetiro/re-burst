// sonar-override: psov3 .text:0x801DCB40 change
// Online split-screen: read redirect IP/port from this TProtocol instance's isolated redirect state.
#include "online_split.h"

int TProtocol::send_login3() {
    int ret;
    u32 ip = new_ip_addr;
    u16 port = new_port;
    online_split_proto_get_redirect(this, &ip, &port);
    set_ip_address(ip);
    set_port(port);

    if (open() >= 0) {
        ret = 0;
    } else {
        return 1;
    }
    return ret;
}
