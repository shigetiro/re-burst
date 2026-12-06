// sonar-override: psov3 .text:0x80247B40 seam
// Closes and disables the in-game keyboard chat bar when leaving a play session (seam/chat_bar.cpp).
#include "preburst_seam.h"

TWindowChat::~TWindowChat() {
    preburst_chat_leave_game();
    TObjPlayer *player;
    player = get_player_by_client_id(local_client_id);
    if (player != NULL) {
        if (!(this->flags & 2)) {
            if (this->is_mode_bit6()) {
                player->init_parts();
                TWindowCtrl::end_client_keyboard_hold(local_client_id);
            }
        }
    }
    if (symbolChatWindow != NULL) {
        this->symbolChatWindow->queue_destruction();
        symbolChatWindow = NULL;
    }
    if (wordSelectWindow != NULL) {
        this->wordSelectWindow->queue_destruction();
        wordSelectWindow = NULL;
    }
    if (auxiliaryWindow != NULL) {
        this->auxiliaryWindow->close();
        auxiliaryWindow = NULL;
    }
    if (softKeyboard != NULL) {
        this->softKeyboard->close();
        softKeyboard = NULL;
    }
    if (hardKeyboard != NULL) {
        this->hardKeyboard->close();
        hardKeyboard = NULL;
    }
    if (composer != NULL) {
        this->composer->close();
        composer = NULL;
    }
}
