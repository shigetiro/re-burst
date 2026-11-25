// sonar-override: psov3 .text:0x8040F8A4 portability
// The original calls NetIPv4AddRoute through a view of its own with promoted parameters, where the unit declares and
// defines it with narrow ones: a C host rejects the two types of one function. The call goes through the unit's; the
// definition keeps only the low half of the flags, as it did from the whole word.
s32 route4_redirect(u32 dst, u32 new_gateway, u32 mask, u32 flags, u32 old_gateway)
{
  Ipv4RoutingState *tbl = &ipv4_address_routing_state;
  u32 route_dst;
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
    if (e->gateway != old_gateway)
    {
      continue;
    }
    route_dst = e->dst;
    if (route_dst == 0)
    {
      flags |= 2;
      found = 1;
      continue;
    }
    f = (u16) flags;
    if (flags & 4)
    {
      if (((!e->flags) & 4) || (route_dst != dst))
      {
        continue;
      }
      e->flags = f | 0x20;
      e->gateway = new_gateway;
      return 0;
    }
    if (e->flags & 4)
    {
      continue;
    }
    if ((dst & e->mask) != (route_dst & mask))
    {
      continue;
    }
    e->flags = f | 0x10;
    e->gateway = new_gateway;
    return 0;
  }

  if (found != 0)
  {
    if (NetIPv4AddRoute(dst, mask, new_gateway, 1, 2, flags) != 0)
    {
      return -1;
    }
  }
  return 0;
}
