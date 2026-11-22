// sonar-override: psov3 .text:0x8040F8A4 portability
// The original calls NetIPv4AddRoute through a view of its own with promoted parameters, where the unit declares and
// defines it with narrow ones: a C host rejects the two types of one function. The call goes through the unit's; the
// definition keeps only the low half of the flags, as it did from the whole word.
s32 TLobby__sub_8040F8A4(u32 a1, u32 a2, u32 a3, u32 a4, u32 a5)
{
  Ipv4RoutingState *tbl = &ipv4_address_routing_state;
  u32 new_var;
  u16 f;
  s16 i;
  s16 found = 0;
  Ipv4Route *e;
  for (i = 0, e = tbl->routes; i < tbl->nroutes; i++, e++)
  {
    if (!(e->flags & 1))
    {
      continue;
    }
    if (e->gateway != a5)
    {
      continue;
    }
    new_var = e->dst;
    if (new_var == 0)
    {
      a4 |= 2;
      found = 1;
      continue;
    }
    f = (u16) a4;
    if (a4 & 4)
    {
      if (((!e->flags) & 4) || (new_var != a1))
      {
        continue;
      }
      e->flags = f | 0x20;
      e->gateway = a2;
      return 0;
    }
    if (e->flags & 4)
    {
      continue;
    }
    if ((a1 & e->mask) != (new_var & a3))
    {
      continue;
    }
    e->flags = f | 0x10;
    e->gateway = a2;
    return 0;
  }

  if (found != 0)
  {
    if (NetIPv4AddRoute(a1, a3, a2, 1, 2, a4) != 0)
    {
      return -1;
    }
  }
  return 0;
}
