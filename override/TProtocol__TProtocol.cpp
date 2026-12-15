// sonar-override: psov3 .text:0x801DEB1C change
// Online split-screen: release per-TProtocol* isolated redirect state when a TProtocol is destroyed.
#include "online_split.h"

TProtocol::~TProtocol() {
    online_split_proto_clear(this);
}
