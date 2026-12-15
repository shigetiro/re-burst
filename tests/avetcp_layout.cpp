// pre:burst's network (sonarlib's Kits and formats guide, "AVE-TCP"): the decompilation's network headers, as the
// game's sockets and its set-up include them, checked against the layouts of sonarlib's kits/gc/avetcp, which stands in
// for ACCESS's AVE-TCP stack, by its layout_check.h. Every group is the game's. It only builds.
#include "avetcp/IPv6Send.h"
#include "avetcp/NetApi.h"
#include "avetcp/NetworkReceiveCallback.h"
#include "avetcp/NetworkTransport.h"
#include "avetcp/PppApi.h"
#include "pso/network/TTcpSocket.h"
#include "avetcp/UdpRuntime.h"
/* pso-decomp spells the TCP option and interface records as NetIp4Option, NetIpOption and IfAddrRecord. */
#define SL_AVETCP_CHECK_NO_TCP
#define SL_AVETCP_CHECK_NO_INTERFACE
#include <sonar/kit/avetcp/layout_check.h>

SL_AVETCP_SAME_SIZE(NetIp4Option, sl_avetcp_ip4_option);
SL_AVETCP_SAME_FIELD(NetIp4Option, sl_avetcp_ip4_option, ttl, ttl);
SL_AVETCP_SAME_FIELD(NetIp4Option, sl_avetcp_ip4_option, tos, svctype);
SL_AVETCP_SAME_FIELD(NetIp4Option, sl_avetcp_ip4_option, df_flag, df_flag);

SL_AVETCP_SAME_SIZE(NetIpOption, sl_avetcp_ip_option);
SL_AVETCP_SAME_FIELD(NetIpOption, sl_avetcp_ip_option, family, family);
SL_AVETCP_SAME_FIELD(NetIpOption, sl_avetcp_ip_option, opts.ip4, ip46.ip4);
SL_AVETCP_SAME_FIELD(NetIpOption, sl_avetcp_ip_option, opts.ip6, ip46.ip6);

SL_AVETCP_SAME_SIZE(IfAddrRecord, sl_avetcp_if_config);
SL_AVETCP_SAME_FIELD(IfAddrRecord, sl_avetcp_if_config, family, family);
SL_AVETCP_SAME_FIELD(IfAddrRecord, sl_avetcp_if_config, ipv4.addr, ipv4.addr);
SL_AVETCP_SAME_FIELD(IfAddrRecord, sl_avetcp_if_config, ipv4.mask, ipv4.mask);
SL_AVETCP_SAME_FIELD(IfAddrRecord, sl_avetcp_if_config, ipv4.broadcast, ipv4.broadcast);
SL_AVETCP_SAME_FIELD(IfAddrRecord, sl_avetcp_if_config, ipv6.addr, ipv6.addr);
SL_AVETCP_SAME_FIELD(IfAddrRecord, sl_avetcp_if_config, ipv6.prefix_len, ipv6.prefix_len);
SL_AVETCP_SAME_FIELD(IfAddrRecord, sl_avetcp_if_config, ipv6.flags, ipv6.flags);
SL_AVETCP_SAME_FIELD(IfAddrRecord, sl_avetcp_if_config, ipv6.callback, ipv6.callback);
