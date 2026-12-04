// pre:burst's network (sonarlib's docs/kits-and-formats.md, "AVE-TCP"): the decompilation's network headers, as the
// game's sockets and its set-up include them, checked against the layouts of sonarlib's kits/avetcp, which stands in
// for ACCESS's AVE-TCP stack, by its layout_check.h. Every group is the game's. It only builds.
#include "avetcp/IPv6Send.h"
#include "avetcp/NetApi.h"
#include "avetcp/NetworkReceiveCallback.h"
#include "avetcp/NetworkTransport.h"
#include "avetcp/PppApi.h"
#include "pso/network/TTcpSocketTypes.h"
#include "avetcp/UdpRuntime.h"
#include <sonar/kit/avetcp/layout_check.h>
