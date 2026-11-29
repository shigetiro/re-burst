// sonar-override: psov3 .text:0x800A0210 portability
// The Canadine's fading line. Its color word is set whole (0xFFFF0033) and its alpha faded through the bytes' last,
// the console's low byte; on the host that byte is the top one, 0xFF, so the line lived 16 ticks, not the console's 4,
// and four times as many were alive. Here the alpha is read and written in the word's low byte by value. Everything else
// is the game's.
void TObjEneMe1Canadin_EffLineFade::run_task() {
    s32 alpha;

    alpha = colors[0].rgba & 0xFF;
    alpha -= 0x10;
    if (alpha < 0) {
        alpha = 0;
        queue_destruction();
    }
    colors[0].rgba = (colors[0].rgba & ~0xFFu) | (u8)alpha;
    colors[1].rgba = (colors[1].rgba & ~0xFFu) | (u8)alpha;
}
