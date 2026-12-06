// sonar-override: psov3 .text:0x8011A684 seam
// Enables real-keyboard letter forwarding on the title screen so the original GC title cheat codes (uraending,
// gyakukaiten, kousokukaiten) work from a PC keyboard (seam/keyboard.cpp).
#include "preburst_seam.h"

TItemReverseTechCtrl::TItemReverseTechCtrl(TObject *parent) : TObject(parent) {
    preburst_title_cheats_set(1);
    m_name = TItemReverseTechCtrl_name;
    disallow_rendering();
    key_progress[0] = 0;
    key_progress[1] = 0;
    key_progress[2] = 0;
}
