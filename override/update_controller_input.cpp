// sonar-override: psov3 .text:0x801A5F1C change
// Online split-screen (12-slot-safe): map controller port i to its viewport index when reading view_yaw so camera-
// relative stick angles match each local player's viewport regardless of server client_id or pad assignment.
#include "online_split.h"
#include "preburst_seam.h"

extern "C" void preburst_mouse_hover_tick(void);

void update_controller_input(void) {
    s32 i;
    PadSlot **sources;
    ControllerInputState *state;
    ControllerInputContext *pad;
    u32 previous;
    s32 bank;
    s32 j;
    PadSlot *slot;
    s32 stick_angle;
    s32 cstick_angle;
    f32 stick_x;
    f32 stick_y;
    f32 cstick_x;
    f32 cstick_y;
    f32 magnitude;
    static u16 prev_kb_extra[2][4];
    if (controller_polling_enabled != 0) {
        bind_controller_devices();
        for (bank = 0; bank < 2; bank++) {
            if (bank == 0) {
                pad = controller_input_state.controllers;
                sources = controller_input_state.sources;
                state = &controller_input_state;
            } else {
                pad = controller_physical_port_bank.controllers;
                sources = controller_physical_port_bank.sources;
                state = &controller_physical_port_bank;
            }
            for (i = 0; i < ARRAY_COUNT(state->source_status); pad++, i++) {
                slot = *sources++;
                if (state->source_status[i] == 1) {
                    s32 phys_port = -1;
                    u16 kb_extra = 0;
                    for (j = 0; j < 4; j++) {
                        if (slot == controller_physical_port_bank.sources[j]) {
                            phys_port = j;
                            break;
                        }
                    }
                    if (phys_port >= 0) {
                        uint32_t raw_extra = preburst_keyboard_pad_extra_buttons(phys_port, bank == 1 ? 1 : 0);
                        if (raw_extra & PREBURST_KB_EXTRA_UP)
                            kb_extra |= BUTTON_UP;
                        if (raw_extra & PREBURST_KB_EXTRA_DOWN)
                            kb_extra |= BUTTON_DOWN;
                        if (raw_extra & PREBURST_KB_EXTRA_LEFT)
                            kb_extra |= BUTTON_LEFT;
                        if (raw_extra & PREBURST_KB_EXTRA_RIGHT)
                            kb_extra |= BUTTON_RIGHT;
                        if (raw_extra & PREBURST_KB_EXTRA_B)
                            kb_extra |= BUTTON_B;
                        if (raw_extra & PREBURST_KB_EXTRA_A)
                            kb_extra |= BUTTON_A;
                    }
                    previous = pad->buttons;
                    if (kb_extra == 0 && prev_kb_extra[bank][i] == 0) {
                        pad->buttons = slot->held;
                        pad->not_held = slot->notHeld;
                        pad->pressed_buttons = slot->pressed;
                        pad->released = slot->released;
                    } else {
                        u16 ex_pressed = kb_extra & ~prev_kb_extra[bank][i];
                        u16 ex_released = prev_kb_extra[bank][i] & ~kb_extra;
                        pad->buttons = slot->held | kb_extra;
                        pad->not_held = slot->notHeld & ~kb_extra;
                        pad->pressed_buttons = slot->pressed | (ex_pressed & ~(u16)previous);
                        pad->released = (slot->released & ~kb_extra) | (ex_released & ~slot->held);
                        prev_kb_extra[bank][i] = kb_extra;
                    }
                    pad->trigger_l = slot->trigL;
                    pad->trigger_r = slot->trigR;
                    stick_x = slot->stickX;
                    pad->stick_x = stick_x;
                    stick_y = slot->stickY;
                    pad->stick_y = stick_y;
                    cstick_x = slot->substickX;
                    pad->cstick_x = cstick_x;
                    cstick_y = -slot->substickY;
                    pad->cstick_y = cstick_y;
                    if (-31.0f < stick_x && stick_x <= 31.0f) {
                        stick_x = 0.0f;
                        pad->stick_x = 0;
                    }
                    if (-31.0f < stick_y && stick_y <= 31.0f) {
                        stick_y = 0.0f;
                        pad->stick_y = 0;
                    }
                    if (-31.0f < cstick_x && cstick_x <= 31.0f) {
                        cstick_x = 0.0f;
                        pad->cstick_x = 0;
                    }
                    if (-31.0f < cstick_y && cstick_y <= 31.0f) {
                        cstick_y = 0.0f;
                        pad->cstick_y = 0;
                    }
                    magnitude = newton_sqrtf(__fmadds(stick_x, stick_x, stick_y * stick_y));
                    if (magnitude != 0.0f) {
                        magnitude *= 0.0078125f;
                    }
                    if (magnitude > 1.0f) {
                        magnitude = 1.0f;
                    }
                    pad->stick_magnitude = magnitude;
                    magnitude = newton_sqrtf(__fmadds(cstick_x, cstick_x, cstick_y * cstick_y));
                    if (magnitude != 0.0f) {
                        magnitude *= 0.0078125f;
                    }
                    if (magnitude > 1.0f) {
                        magnitude = 1.0f;
                    }
                    pad->cstick_magnitude = magnitude;
                    pad->buttons &= ~(BUTTON_R | BUTTON_L);
                    pad->not_held &= ~(BUTTON_R | BUTTON_L);
                    pad->pressed_buttons &= ~(BUTTON_R | BUTTON_L);
                    pad->released &= ~(BUTTON_R | BUTTON_L);
                    if (pad->trigger_r > 0x70) {
                        pad->buttons |= BUTTON_R;
                        if (!(previous & BUTTON_R)) {
                            pad->pressed_buttons |= BUTTON_R;
                        }
                    } else {
                        pad->not_held |= BUTTON_R;
                        if (previous & BUTTON_R) {
                            pad->released |= BUTTON_R;
                        }
                    }
                    if (pad->trigger_l > 0x70) {
                        pad->buttons |= BUTTON_L;
                        if (!(previous & BUTTON_L)) {
                            pad->pressed_buttons |= BUTTON_L;
                        }
                    } else {
                        pad->not_held |= BUTTON_L;
                        if (previous & BUTTON_L) {
                            pad->released |= BUTTON_L;
                        }
                    }
                    previous = pad->held_with_sticks;
                    pad->held_with_sticks = pad->buttons &= ~(BUTTON_STICK_MASK | BUTTON_CSTICK_MASK);
                    pad->pressed_with_sticks = pad->pressed_buttons &= ~(BUTTON_STICK_MASK | BUTTON_CSTICK_MASK);
                    map_main_stick_to_buttons(pad, pad->stick_x, pad->stick_y, previous);
                    map_c_stick_to_buttons(pad, pad->cstick_x, pad->cstick_y, previous);
                    if (camera_ctrl_instance != NULL) {
                        if (is_split_screen()) {
                            s32 view = online_split_is_in_game() ? online_split_pad_to_view(i)
                                                                 : TCameraCtrl::get_split_screen_view_index(i);
                            if (view < 0 || view >= ARRAY_COUNT(camera_ctrl_instance->view_yaw)) {
                                view = 0;
                            }
                            if (bank == 0 && phys_port >= 0) {
                                preburst_windows_set_port_view(phys_port, view);
                            }
                            stick_angle = camera_ctrl_instance->view_yaw[view] +
                                          (s32)(RADIANS_TO_ANGLE * atan2_float(stick_x, stick_y));
                            cstick_angle = camera_ctrl_instance->view_yaw[view] +
                                           (s32)(RADIANS_TO_ANGLE * atan2_float(cstick_x, cstick_y));
                        } else {
                            stick_angle = camera_ctrl_instance->view_yaw[0] +
                                          (s32)(RADIANS_TO_ANGLE * atan2_float(stick_x, stick_y));
                            cstick_angle = camera_ctrl_instance->view_yaw[0] +
                                           (s32)(RADIANS_TO_ANGLE * atan2_float(cstick_x, cstick_y));
                        }
                    } else {
                        stick_angle = (s32)(RADIANS_TO_ANGLE * atan2_float(stick_x, stick_y));
                        cstick_angle = (s32)(RADIANS_TO_ANGLE * atan2_float(cstick_x, cstick_y));
                    }
                    pad->stick_angle = (u16)stick_angle;
                    pad->cstick_angle = (u16)cstick_angle;
                    update_button_hold_counters(pad);
                } else {
                    prev_kb_extra[bank][i] = 0;
                    pad->buttons = controller_default_pad_state.held;
                    pad->not_held = controller_default_pad_state.notHeld;
                    pad->pressed_buttons = controller_default_pad_state.pressed;
                    pad->released = controller_default_pad_state.released;
                    pad->trigger_l = controller_default_pad_state.trigL;
                    pad->trigger_r = controller_default_pad_state.trigR;
                    pad->stick_x = controller_default_pad_state.stickX;
                    pad->stick_y = controller_default_pad_state.stickY;
                    pad->cstick_x = controller_default_pad_state.substickX;
                    pad->cstick_y = controller_default_pad_state.substickY;
                    pad->stick_angle = 0;
                    pad->stick_magnitude = 0.0f;
                    for (j = 0; j < ARRAY_COUNT(pad->hold_frames); j++) {
                        pad->hold_frames[j] = 0;
                    }
                    pad->held_with_sticks = 0;
                    pad->pressed_with_sticks = 0;
                }
            }
        }
        update_pad_recalibration();
    }
    preburst_mouse_hover_tick();
}
