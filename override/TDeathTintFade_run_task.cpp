// sonar-override: psov3 .text:0x800F8534 portability
// The tint's word built from its bytes by value, red in its top byte, as TScreenFade::render's
// (TScreenFade_render.cpp). Everything else is the game's.
void TDeathTintFade::run_task() {
    alpha += 2.0f;
    if (alpha >= 128.0f) {
        alpha = 128.0f;
        if (callback != NULL) {
            callback(this);
        }
        suspend_update();
    }
    color[3] = (s8)alpha;
    const u32 rgba = ((u32)color[0] << 24) | ((u32)color[1] << 16) | ((u32)color[2] << 8) | color[3];
    TWindowCtrlMain::set_fill_color(viewport_index, (s32)rgba);
}
