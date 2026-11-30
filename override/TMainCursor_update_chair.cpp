// sonar-override: psov3 .text:0x8013B524 portability
// The original hands the marker to begin_constant_color_draw_self as its color by casting the MarkerColor, whose color
// CodeWarrior lays out first and its virtual table's address after it. A host's compiler puts that address first, so
// the cast read it as the color's alpha and red, a different one each run. It hands the color itself. Retired by the
// decompilation passing &marker.color, if the function still matches.
void TMainCursor::update_chair() {
    save_model_draw_state(&marker);
    begin_constant_color_draw_self(&marker.color);
    draw_chunk_object(get_lock_on_cursor_model());
    restore_model_draw_state(&marker);
}
