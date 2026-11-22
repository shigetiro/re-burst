// sonar-override: psov3 .text:0x80286CC4 portability
// The original calls add_gray_text_entry through a view of its own, with a short id, where TWindowSubComCard.h
// declares it with a whole one: a C++ host rejects the two declarations of one C function. The call goes through the
// header's, with the id cut to a short as the view did.
void TWindowSubTechnique::draw_technique_row(s32 id, s32 arg1, s32 list) {
    s32 technique_name;

    technique_name = get_technique_name(id);
    if (TWindowSubTechnique::lookup_technique(id, arg1) == 0) {
        add_gray_text_entry((TWindowSubTradeMain *)(saddr)list, (const char *)(saddr)technique_name, 6, (s16)id);
        return;
    }
    if (TWindowSubTechnique::is_technique_available(id, arg1) == 0) {
        add_text_entry__19TWindowSubTradeMainFllll(list, technique_name, 0x16, id, 0xFFFD3901);
        return;
    }
    forward_trade_action_default__16TObjCityMainWarpFPviii(list, technique_name, 6, id);
}
