// sonar-override: psov3 .text:0x80247AB0 seam
// Advances the pso-rewritten keyboard chat bar (seam/chat_bar.cpp) on each gameplay tick and tracks whether the
// original controller/soft-keyboard TWindowChat is open so real keyboard input routes cleanly without conflict.
#include "preburst_seam.h"

void TWindowChat::run_task() {
    preburst_chat_tick(this->is_chat_in_use() != 0 ? 1 : 0);
    if (!this->is_open() && !this->is_mode_bit4() && !this->is_visible()) {
        this->handle_chat_input();
        this->handle_input();
        if (composer->has_text()) {
            flags = (u16) (flags | 4);
            return;
        }
        flags = (u16) (flags & 0xFFFFFFFB);
    }
}
