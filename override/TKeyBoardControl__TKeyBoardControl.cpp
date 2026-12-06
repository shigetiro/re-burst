// sonar-override: psov3 .text:0x80131D10 seam
// Releases modal real-keyboard routing when a TKeyBoardControl closes (seam/keyboard.cpp).
#include "preburst_seam.h"

TKeyBoardControl::~TKeyBoardControl() {
    preburst_keyboard_control_leave();
    if (m_soft != NULL) {
        m_soft->close();
    }
    if (m_hard != NULL) {
        m_hard->close();
    }
    if (m_base != NULL) {
        m_base->close();
    }
}
