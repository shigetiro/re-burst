// sonar-override: psov3 .text:0x8011A728 seam
// Disables title screen cheat keyboard forwarding when leaving the title screen (seam/keyboard.cpp).
#include "preburst_seam.h"

TItemReverseTechCtrl::~TItemReverseTechCtrl() { preburst_title_cheats_set(0); }
