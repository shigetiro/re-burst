// sonar-override: psov3 .text:0x802575C0 portability
// The HUD's HP and TP text fades. The fade starts from the gauge's color word copied into four bytes whole
// (TWindowStatusGauge::color into ColorBytes), which on the console gives its top three bytes and on the host its low
// three reversed, so the fade began from another color. Here the three bytes are taken from the word by value, the
// console's. Everything else is the game's.
void TWindowStatusGaugeFeedback::start_text_color_transition(u32 rgb, f32 time) {
    ColorBytes c;
    if (goal_color != rgb) {
        goal_color = rgb;
        c.r = rgb >> 16;
        c.g = rgb >> 8;
        c.b = rgb;
        fade_target.r = c.r;
        fade_target.g = c.g;
        fade_target.b = c.b;
        c.r = color >> 24;
        c.g = color >> 16;
        c.b = color >> 8;
        c.a = color;
        time = 1.0f / time;
        fade_current.r = c.r;
        fade_current.g = c.g;
        fade_current.b = c.b;
        fade_step.r = time * (fade_target.r - fade_current.r);
        fade_step.g = time * (fade_target.g - fade_current.g);
        fade_step.b = time * (fade_target.b - fade_current.b);
        flags |= 0x40;
    }
}
