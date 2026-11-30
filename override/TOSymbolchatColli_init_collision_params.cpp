// sonar-override: psov3 .text:0x8017873C portability
// Each state's switch id and preset are written through SymbolChatIdPair, a view of the object at the console's
// offsets with switch_ids at 0x378 and preset_ids at 0x37E; on the host the members before them hold pointers
// of eight bytes, so the view would write other members. They are written as switch_ids[i] and preset_ids[i].
// Retired when the decomp writes the members (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TOSymbolchatColli::init_collision_params() {
  s32 i;
  radius_sq = scale.x * scale.x;
  memset(&collision_stats, 0, sizeof(collision_stats));
  collision_stats.proportions = position.y / 0.92f;
  set_motion_params(&collision_stats);
  for (i = 0; i < 3; i++)
  {
    u32 v = set_params[i];
    u32 hi;
    u32 lo;
    hi = v >> 16;
    lo = (u16) v;
    if (symbolchat_colli_param_table[i] == 0)
    {
      hi = v >> 16;
      if (lo < 0x18)
      {
        balloon_chats[i] = (u8 *)&symbol_chat_colli_entries[lo].payload;
      }
      else
      {
        balloon_chats[i] = 0;
      }
    }
    else
    {
      balloon_chats[i] = symbolchat_colli_param_table[i];
    }
    {
      if (hi < 0x100)
      {
        switch_ids[i] = (u16) hi;
      }
      else
      {
        switch_ids[i] = 0xFFFF;
      }
      preset_ids[i] = (u16) lo;
    }
  }
}
