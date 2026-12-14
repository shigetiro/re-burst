// sonar-override: psov3 .text:0x80131D9C seam
// Tracks active modal GC text-entry controls so the real keyboard SI seam (seam/keyboard.cpp) forwards host keystrokes
// to the GameCube keyboard and suppresses keyboard-to-pad emulation while typing.
#include "preburst_seam.h"

TKeyBoardControl::TKeyBoardControl(TObject *parent, u32 width, u32 lines, u8 mode, s32 client) : TObject(parent) {
    preburst_keyboard_control_enter();
    m_name = keyboard_control_class_name;
    flags = 0;
    client_index = client;
    m_base = new TWindowKeyBoardBase();
    m_base->init_keyboard_text_field(width, lines);
    m_base->set_flag62_bit8();
    m_hard = new TWindowKeyBoardHard(m_base);
    m_hard->reset_status_text();
    m_soft = new TWindowKeyBoardSoft(m_base, client);
    switch (mode) {
    case 0:
        flags |= 2;
        m_base->set_ascii_only();
        m_hard->set_ascii_only();
        m_soft->set_ascii_only();
        break;
    case 1:
        flags |= 2;
        flags |= 8;
        m_hard->set_uppercase_only();
        m_soft->set_uppercase_only();
        m_base->set_uppercase_only();
        break;
    case 2:
        flags |= 2;
        flags |= 0x10;
        m_hard->set_alnum_only();
        m_soft->set_alnum_only();
        m_base->set_alnum_only();
        break;
    case 3:
        flags |= 0x20;
        m_hard->set_digits_only();
        m_soft->set_digits_only();
        m_base->set_digits_only();
        break;
    }
}
