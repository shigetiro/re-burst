// SPDX-License-Identifier: GPL-3.0-or-later
// The block of the console's memory that one program leaves the next, at 0x80003100, which the modem's driver gives as
// get_launch_dol_context (mdm.c) and which holds the game's shared memory (ntUtl.cpp's init_shared_memory). The driver
// is left out with the rest of the network's stack (port.toml, [units] leave_out), and a host keeps no memory from one
// program to the next, so the block is the port's own. It starts zeroed: the game finds no 'SEGA' mark in it and sets
// it up, as on a console's first boot.
#include "pso/network/ModemRuntime.h"
#include "pso/system/SharedMemory.h"

namespace {
LaunchDolContext launch_dol_memory;
}

struct LaunchDolContext* get_launch_dol_context(void) { return &launch_dol_memory; }
