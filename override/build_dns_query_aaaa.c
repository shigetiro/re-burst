// sonar-override: psov3 .text:0x8040B6E4 portability
// The original calls TLobby__sub_8040B838 through a view of its own with a short length, where the unit declares
// and defines it with a whole one: a C host rejects the two types of one function. The short length widens to the
// whole parameter by its sign, as the view's extsh did.
s32 build_dns_query_aaaa(DnsQuery *q, char *name, s16 len) {
    DnsQueryHeader *h;
    u8 *body;
    s32 n;
    s16 total;
    DnsQuestion qt;
    h = (DnsQueryHeader *)q->msg->data;
    h->id = q->id;
    body = (u8 *)h + DNS_HEADER_SIZE;
    h->flags_high = 1;
    h->flags_low = 0;
    h->qd = 1;
    h->an = 0;
    h->ns = 0;
    h->ar = 0;
    n = TLobby__sub_8040B838(body, name, len);
    qt.type = DNS_TYPE_AAAA;
    body += (s16)n;
    qt.cls = DNS_CLASS_IN;
    total = n + DNS_HEADER_SIZE;
    NetMemcpy(body, &qt, DNS_QUESTION_FIXED_SIZE);
    q->msg->len = total + DNS_QUESTION_FIXED_SIZE;
    return 0;
}
