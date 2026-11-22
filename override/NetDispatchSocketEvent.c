// sonar-override: psov3 .text:0x80422E30 portability
// The original calls validate_tcp_handle through a view of its own with a short handle, where the unit declares it
// with an int: a C host rejects the two types of one function. The short handle widens by its sign, as before.
void NetDispatchSocketEvent(s16 v, NetSocketEventCallback cb, s32 type, s16 code) {
    TcpTcb *s;
    switch ((s16)type) {
    case 1:
        v |= 0x800;
        break;
    case 6:
        v |= 0xC00;
        break;
    case 2:
        v |= UDP_SOCKET_TAG;
        break;
    case 3:
        if (validate_tcp_handle(v) < 0) {
            return;
        }
        s = tcp_protocol_state.tcbs;
        s += (s16)v;
        if ((u16)(code - 10) <= 1 || code == 4) {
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
    if (cb != NULL) {
        cb(v, code);
    }
}
