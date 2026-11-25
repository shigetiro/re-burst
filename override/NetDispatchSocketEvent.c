// sonar-override: psov3 .text:0x80422E30 portability
// The original calls validate_tcp_handle through a view of its own with a short handle, where the unit declares it
// with an int: a C host rejects the two types of one function. The short handle widens by its sign, as before.
void NetDispatchSocketEvent(s16 handle, NetSocketEventCallback callback, s32 protocol, s16 event) {
    TcpTcb *s;
    switch ((s16)protocol) {
    case 1:
        handle |= 0x800;
        break;
    case 6:
        handle |= 0xC00;
        break;
    case 2:
        handle |= UDP_SOCKET_TAG;
        break;
    case 3:
        if (validate_tcp_handle(handle) < 0) {
            return;
        }
        s = tcp_protocol_state.tcbs;
        s += handle;
        if ((u16)(event - 10) <= 1 || event == 4) {
            if (s->waits[2].flags & 2) {
                s->waits[2].status = -5;
                s->waits[2].flags &= ~1;
                resume_thread(s->waits[2].thread);
            }
            if (s->waits[0].flags & 2) {
                s->waits[0].status = -5;
                s->waits[0].flags &= ~1;
                resume_thread(s->waits[0].thread);
            }
        }
        break;
    default:
        return;
    }
    if (callback != NULL) {
        callback(handle, event);
    }
}
