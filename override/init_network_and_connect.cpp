// sonar-override: psov3 .text:0x80146908 change
// Online split-screen: size AVE-TCP for up to 4 concurrent TCP sockets (Seat 0 + up to 3 companions), computing
// avetcp_work_area's size AFTER AT_SetInitParam updates the transport parameters so AT_SetWorkArea always fits.
connect_result init_network_and_connect() {
    NetTransportParams params;
    s32 size;
    NetSetDefaultThreadPriority(16);
    AT_GetInitParam(&params);
    params.tcp_socket_count = 4;
    params.tcp_buffer_size = 0x1000;
    params.thread_stack_size = 0x3000;
    size = AT_SetInitParam(&params);
    avetcp_work_area = (u8 *)xmalloc(size);
    if (avetcp_work_area != NULL) {
        AT_SetWorkArea(avetcp_work_area, size);
    }
    avetcp_init();
    connect_pending_flags |= CONNECT_PENDING_AVETCP;
    lobby_connect_active_flag = 0;
    dns_initialized = 0;
    if (net_session_mode != NET_SESSION_MODEM) {
        return run_connect_sequence();
    }
    return connect_with_any_phone_number(ppp_init());
}
