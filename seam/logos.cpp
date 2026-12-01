// SPDX-License-Identifier: GPL-3.0-or-later
// The boot's logos ended by a press (preburst_logo_skip), a port setting on by default. The logo phase's task, TLogo,
// shows every logo of the boot in turn, each a screen of its own: SEGA's (TAdSEGAlogo), Sonic Team's (TAdSoniclogo)
// and the middleware's, Sofdec, ADX and Dolby on one picture (TAdADXlogo). Each screen fades in from black for 32
// frames, holds for 61, counted in its own run_task, and fades out for 32, and TLogo moves on when the fade-out calls
// back; after the last it asks for the license agreement's phase. Nothing reads a button there on the console. With
// port.skip_logos on, TLogo's override (override/TLogo_run_task.cpp) asks here each frame, before the screen runs, and
// on a press of Start or A on any controller, or the game's keyboard's confirm key, it ends the screen at once: the
// screen fades out, by the console's fade-out, from the level it shows, whether it was fading in or holding, and the
// game moves on by its own steps. A press while a screen fades out is dropped, as the screen ends anyway.
#include "preburst_seam.h"

#include <sonar/settings.h>

#include "pso/system/AsyncFileRead.h"
#include "pso/system/ControllerInput.h"
#include "pso/system/ControllerInputState.h"

namespace {

// port.skip_logos, or none before preburst_logo_skip_register, as in the tests that run the game's units alone.
sl_setting skip_logos;

// A press kept while a file read the game queued is busy: the count of phases entered (preburst_phases) when it came,
// plus one, or 0 for none. A press is a phase's: a reset that leaves the logo phase before the press is taken drops it.
uint32_t pressed_in;

// Start (8) or A (4) pressed this frame on any of the game's four controllers, as the title reads its controller 1
// (TTitleMenu::update_title_prompt, handle_cursor_input), or the keyboard's confirm key, as the title reads it.
bool start_or_a_pressed() {
    for (int i = 0; i < 4; i++)
        if (test_pressed_buttons_packed(&controller_physical_port_bank.controllers[i], 8 | 4) != 0)
            return true;
    return test_controller_flag_4c_color(&controller_input_state.keyboard, 4) != 0;
}

} // namespace

extern "C" int32_t preburst_logo_skip_register(void) {
    sl_setting_desc desc = {SL_SIZE(sl_setting_desc)};
    desc.key = "port.skip_logos";
    desc.type = SL_SETTING_BOOL;
    desc.apply = SL_SETTING_APPLY_TICK; // it changes the game's frames, so a recording holds it
    desc.label = "Skip the boot's logos with Start or A";
    desc.help = "Start or A ends the logo showing at the boot and fades to the next. Off, each logo shows its full "
                "time, as on the console.";
    desc.default_int = 1;
    return (int32_t)sl_settings_register(&desc, &skip_logos);
}

extern "C" int32_t preburst_logo_skip(int32_t stage) {
    if (skip_logos.id == 0 || !sl_settings_get_bool(skip_logos) || stage < 0 || stage > 1) {
        pressed_in = 0;
        return 0;
    }
    const uint32_t phase = preburst_phases(nullptr, 0) + 1;
    if (start_or_a_pressed())
        pressed_in = phase;
    // The logo phase loads what its screens draw at its start, at once (TLogo::init_logo_scene), and each phase after
    // it loads its own as it starts, so a press ends no screen before what it draws is in. A file read the game queued
    // (process_async_file_reads) holds the press until it is done all the same, so the phase never ends before it.
    if (pressed_in != phase || is_async_file_read_busy() != 0)
        return 0;
    pressed_in = 0;
    return 1;
}
