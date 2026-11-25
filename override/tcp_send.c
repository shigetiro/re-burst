// sonar-override: psov3 .text:0x80422448 portability
// The original calls tcp_start_send through a view of its own with a whole handle, where NetTcpState.h declares it
// with a short one: a C host rejects the two types of one function. The definition keeps the handle's low half, as it
// did from the whole word.
s16 tcp_send(s32 nh, TcpCompletion notify, char bufnum, struct send_buffs *sb) {
    TcpTcb *s;
    NetPacket *entry;
    struct send_buffs *p;
    u8 *cur;
    s16 r;
    s16 n;
    s16 ret;
    if (bufnum > 3) {
        return -2;
    }
    if (nh & SOCKET_TAG_MASK) {
        return -4;
    }
    nh = nh & ~SOCKET_TAG_MASK;
    lock_mutex(network_dispatch_state.lock_handle);
    if (validate_tcp_handle(nh) < 0) {
        unlock_mutex(network_dispatch_state.lock_handle);
        return -4;
    }
    r = tcp_get_socket_handle(nh);
    if (r == -1 || r == 1) {
        unlock_mutex(network_dispatch_state.lock_handle);
        return -9;
    }
    s = tcp_protocol_state.tcbs;
    s += (s16)nh;
    if ((s->waits[2].flags & 3) || s->waits[1].count != 0) {
        unlock_mutex(network_dispatch_state.lock_handle);
        return -9;
    }
    entry = alloc_free_entry();
    if (entry == NULL) {
        unlock_mutex(network_dispatch_state.lock_handle);
        return -0x101;
    }
    entry->fragment_count = (u16)bufnum;
    n = bufnum;
    p = sb + (u16)n;
    /* Each pass advances the packet base by one fragment. */
    cur = (u8 *)entry + (entry->total_bytes = 0) * sizeof(NetPacketFragment);
    while ((u16)n != 0) {
        p--;
        n--;
        if (p->len < 0) {
            release_entry(entry);
            unlock_mutex(network_dispatch_state.lock_handle);
            return -2;
        }
        init_packet_header(&((NetPacketFragment *)(cur + offsetof(NetPacket, fragments)))->buffer, p->buff);
        ((NetPacketFragment *)(cur + offsetof(NetPacket, fragments)))->length = p->len;
        entry->total_bytes += ((NetPacketFragment *)(cur + offsetof(NetPacket, fragments)))->length;
        cur += sizeof(NetPacketFragment);
    }
    if (entry->total_bytes == 0) {
        release_entry(entry);
        unlock_mutex(network_dispatch_state.lock_handle);
        return -2;
    }
    NetMemset(&s->waits[2].flags, 0, 8);
    s->waits[2].flags |= 1;
    if (s->flags & 0x40) {
        s->waits[2].flags |= 8;
        ret = tcp_start_send(nh, entry, notify, 0);
        s->waits[2].flags &= ~8;
    } else {
        ret = tcp_start_send(nh, entry, notify, 0);
    }
    release_entry(entry);
    if (ret < 0) {
        s->waits[2].flags &= ~1;
        unlock_mutex(network_dispatch_state.lock_handle);
        return ret;
    }
    if (notify != NULL && (!(s->flags & 0x40) || !(s->waits[2].flags & 4))) {
        unlock_mutex(network_dispatch_state.lock_handle);
        return -1;
    }
    if (s->waits[2].flags & 4) {
        r = s->waits[2].status;
        unlock_mutex(network_dispatch_state.lock_handle);
        return r;
    }
    NetStoreCurrentThread(&s->waits[2].thread);
    s->waits[2].flags |= 2;
    unlock_mutex(network_dispatch_state.lock_handle);
    NetSuspendCurrentThread();
    lock_mutex(network_dispatch_state.lock_handle);
    s->waits[2].flags &= ~2;
    r = s->waits[2].status;
    s->waits[2].flags &= ~1;
    unlock_mutex(network_dispatch_state.lock_handle);
    return r;
}
