// Project OSP's network (sonarlib's docs/kits-and-formats.md, "AVE-TCP"): the decompilation's network headers, as the
// game's sockets and its set-up include them, checked against the layouts of sonarlib's kits/avetcp, which stands in
// for ACCESS's AVE-TCP stack, by its layout_check.h. Every group is the game's. It only builds.
#include "pso/network/IPv6Send.h"
#include "pso/network/NetApi.h"
#include "pso/network/NetworkReceiveCallback.h"
#include "pso/network/NetworkTransport.h"
#include "pso/network/PppApi.h"
#include "pso/network/TTcpSocketTypes.h"
#include "pso/network/UdpRuntime.h"
#include <sonar/kit/avetcp/layout_check.h>
