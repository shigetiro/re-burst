// sonar-override: psov3 .text:0x80309944 portability
// Character class description text fade-in: exact original 4 glow rings on desktop, and a single 4-copy glow ring on
// Dreamcast so the 7-line description never overflows Dreamcast's 192 KiB frame mesh budget or drops to 3-5 fps.
void TChCrTagInformationStr::render() {
    if (0.0f != alpha) {
        TCameraCtrl::restore_full_screen_view();
        set_depth_buffer_settings_1();
        vec2f pos = {315.0f, 280.0f};
        f32 radius_step;
        f32 spread;
        f32 sq;
        f32 a;
        u32 color;
        u32 glow_color;
        a = alpha;
        sq = a * a;
        color = ((u32)(255.0f * sq) << 24) | 0xFFFFFF;
        spread = 1.0f - sq;
#if defined(__DREAMCAST__)
        const u32 glow_a = (u32)(48.0f * alpha * sin_table_lookup(32768.0f * a));
        glow_color = (glow_a << 24) | 0xFFFFFF;
        radius_step = 2.5f * spread;
#else
        glow_color = ((u32)(16.0f * alpha * sin_table_lookup(32768.0f * a)) << 24) | 0xFFFFFF;
        radius_step = 1.5f * spread;
#endif
        s32 line;
        for (line = 0; line < 7; line++) {
            const char *text = get_localized_text_entry(text_group, first_text_entry + line);
            draw_menu_text(pos.x, pos.y, text, color);
#if defined(__DREAMCAST__)
            if (spread > 0.0f && glow_a > 0u) {
                f32 radius = radius_step;
                s32 angle;
                for (angle = 0; angle < ANGLE_DEGREES(360); angle += ANGLE_DEGREES(90)) {
                    f32 dx = radius * sin_table_lookup(angle);
                    f32 dy = radius * cos_table_lookup(angle);
                    draw_menu_text(pos.x + dx, pos.y + dy, text, glow_color);
                }
            }
#else
            if (spread > 0.0f) {
                s32 ring;
                for (ring = 1; ring < 5; ring++) {
                    f32 radius = ring * radius_step;
                    s32 angle;
                    for (angle = 0; angle < ANGLE_DEGREES(360); angle += ANGLE_DEGREES(360) / (ring * 4)) {
                        f32 dx = radius * sin_table_lookup(angle);
                        f32 dy = radius * cos_table_lookup(angle);
                        draw_menu_text(pos.x + dx, pos.y + dy, text, glow_color);
                    }
                }
            }
#endif
            pos.y += 20.0f;
        }
        restore_saved_depth_alpha_state();
        TCameraCtrl::restore_saved_view();
    }
}
