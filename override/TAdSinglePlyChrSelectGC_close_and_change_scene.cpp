// sonar-override: psov3 .text:0x802D3D5C change
// Online split-screen: pressing B in 1P character select returns to Game Mode Select (1P vs Split-Screen) in online
// mode as well as offline mode.
void TAdSinglePlyChrSelectGC::close_and_change_scene() {
    s32 frames;
    TWindowMenu *menu = this->chr_menu;
    TWindowMessageYesNo *prompt;
    if (menu != NULL) {
        menu->close();
        this->chr_menu = NULL;
    }
    prompt = this->create_character_prompt;
    if (prompt != NULL) {
        prompt->close();
        this->create_character_prompt = NULL;
    }
    frames = this->state_timer + 1;
    this->state_timer = frames;
    if ((f32)frames > 4.5f) {
        TAdMultiChgGameModeGC::open_select_game_mode_scene();
    }
}
