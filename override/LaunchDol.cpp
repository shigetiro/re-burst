// sonar-override: psov3 .text:0x8042E8C4 seam
// The hand-over to another program of the disc. The game's one caller, launch_iwanaga_dol, hands over switcher.dol's
// image and names iwanaga.dol, the disc's web browser, as the program it is to start, with the page to open in the
// block the next program keeps (pso/system/SwitcherLaunch.cpp): the title's WEBSITE, the network setup it opens when no
// settings are saved, and the dialing menu's setup and license pages. The game's own body copies the image, resets the
// console and jumps into it, in assembly that no host can run; the browser's end booted the disc again, at the logos.
// The port is the one program it was built from, so the start goes to the Dolphin SDK kit's (seam/boot.cpp), which
// names the program in the log and boots the disc again. No pso-decomp change retires it: no host runs the console's
// jump.
#include "preburst_seam.h"

void LaunchDol(LaunchDolContext *context) { preburst_start_program(context->dol_name); }
