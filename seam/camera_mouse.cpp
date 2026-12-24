// SPDX-License-Identifier: GPL-3.0-or-later
// Optional modern camera & single main mouse toggle settings (seam/camera_mouse.cpp).
//
// - port.input.free_camera (default off): right-stick (C-Stick) free 360-degree yaw & clamped pitch camera with no
//   forced auto-recenter while walking or idle. Works in solo, online solo, and per-viewport in split-screen.
// - port.input.mouse_controls (default off): single main toggle enabling mouse camera (relative delta + wheel zoom),
//   cursor grab/release, and mouse menu actions (hover-to-select, left click = confirm A, right click = cancel B)
//   whenever only one local viewport is active (!is_split_screen() — offline solo AND online solo).
// - port.input.mouse_sensitivity (default 1.0): multiplier for mouse camera turning.
// - port.input.stick_sensitivity (default 1.0): multiplier for right-stick (C-Stick) camera turning.
// - port.input.camera_invert_y (default off): inverts vertical camera pitch for both mouse and right-stick.
#include "preburst_seam.h"

#include <sonar/settings.h>
#include <sonar/ui.h>
#include <sonar/window.h>

#include <atomic>
#include <cstdint>
#include <mutex>

#include "AngleUnits.h"
#include "pso/camera/TCameraCtrl.h"
#include "pso/object/base/TObjAction.h"
#include "pso/system/ControllerInputState.h"

namespace {

sl_setting free_camera_setting;
sl_setting mouse_controls_setting;
sl_setting mouse_sensitivity_setting;
sl_setting stick_sensitivity_setting;
sl_setting camera_invert_y_setting;

sl_window g_window = {0};
std::atomic<int32_t> g_mouse_initialized{0};
bool g_last_relative = false;

std::mutex g_mouse_mutex;
float g_mouse_dx = 0.0f;
float g_mouse_dy = 0.0f;
float g_mouse_x = 0.0f;
float g_mouse_y = 0.0f;
bool g_mouse_moved_for_menu = false;
float g_window_w = 1280.0f;
float g_window_h = 960.0f;
float g_wheel_zoom_accum = 0.0f;

// Per-viewport pitch angle in radians and zoom multiplier.
float g_cam_pitch[4] = {};
bool g_cam_pitch_init[4] = {};
float g_cam_zoom[4] = {1.0f, 1.0f, 1.0f, 1.0f};

constexpr float kPi = 3.14159265358979323846f;
// Base speed at sensitivity 1.0 (~3.0 deg/frame at full C-Stick deflection, ~0.18 deg/px for mouse).
constexpr float kStickYawSpeed = 3.0f;
constexpr float kStickPitchSpeed = 0.035f;
constexpr float kMouseYawDegPerPx = 0.18f;
constexpr float kMousePitchRadPerPx = 0.0032f;
constexpr float kWheelZoomStep = 0.10f;
constexpr float kMinZoom = 0.55f;
constexpr float kMaxZoom = 1.90f;
constexpr float kMinPitchRad = -0.35f;
constexpr float kMaxPitchRad = 1.05f;
constexpr float kStickNormScale = 1.0f / 128.0f;

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

bool overlay_visible() {
#if defined(SONAR_WITH_UI)
    return sl_ui_is_initialized() && sl_ui_is_visible();
#else
    return false;
#endif
}

bool mouse_active_single_view() {
    return preburst_mouse_controls_enabled() != 0 && is_split_screen() == 0 && !overlay_visible();
}

bool mouse_capture_wanted() {
    return mouse_active_single_view() && preburst_keyboard_is_in_game() != 0 &&
           preburst_windows_cursor_menu_open(0) == 0;
}

float get_float_setting(sl_setting setting, float fallback, float lo, float hi) {
    if (setting.id == 0)
        return fallback;
    return clampf(static_cast<float>(sl_settings_get_float(setting)), lo, hi);
}

float mouse_sensitivity() { return get_float_setting(mouse_sensitivity_setting, 1.0f, 0.1f, 4.0f); }

float stick_sensitivity() { return get_float_setting(stick_sensitivity_setting, 1.0f, 0.1f, 4.0f); }

float camera_invert_y_sign() {
    return (camera_invert_y_setting.id != 0 && sl_settings_get_bool(camera_invert_y_setting)) ? -1.0f : 1.0f;
}

#if defined(PREBURST_SONAR_MOUSE_API)
void on_pointer_event(void* user, float x, float y, float dx, float dy) {
    (void)user;
    std::lock_guard<std::mutex> lock(g_mouse_mutex);
    g_mouse_x = x;
    g_mouse_y = y;
    if (mouse_capture_wanted()) {
        g_mouse_dx += dx;
        g_mouse_dy += dy;
    } else if (dx != 0.0f || dy != 0.0f) {
        g_mouse_moved_for_menu = true;
    }
}

void on_wheel_event(void* user, float x, float y) {
    (void)user;
    (void)x;
    if (!mouse_active_single_view() || y == 0.0f)
        return;
    // Wheel only zooms the camera in open gameplay; it does not scroll menu selection.
    if (preburst_keyboard_is_in_game() != 0 && preburst_windows_cursor_menu_open(0) == 0) {
        std::lock_guard<std::mutex> lock(g_mouse_mutex);
        g_wheel_zoom_accum += y;
    }
}
#endif // PREBURST_SONAR_MOUSE_API

} // namespace

extern "C" int32_t preburst_controls_register(void) {
    sl_setting_desc free_cam = {SL_SIZE(sl_setting_desc)};
    free_cam.key = "port.input.free_camera";
    free_cam.type = SL_SETTING_BOOL;
    free_cam.apply = SL_SETTING_APPLY_TICK;
    free_cam.label = "Modern right-stick camera";
    free_cam.help = "Turns the right stick (C-Stick) into a free 360-degree camera with vertical pitch and disables "
                    "automatic recentering. Works in solo, online solo, and per viewport in split-screen. L still "
                    "recenters behind the player.";
    free_cam.default_int = 0;
    sl_result r = sl_settings_register(&free_cam, &free_camera_setting);
    if (r != SL_OK)
        return (int32_t)r;

#if defined(PREBURST_SONAR_MOUSE_API)
    sl_setting_desc mouse_ctrl = {SL_SIZE(sl_setting_desc)};
    mouse_ctrl.key = "port.input.mouse_controls";
    mouse_ctrl.type = SL_SETTING_BOOL;
    mouse_ctrl.apply = SL_SETTING_APPLY_NOW;
    mouse_ctrl.label = "Mouse controls";
    mouse_ctrl.help = "Enables mouse camera (look + zoom) in gameplay and mouse menus (hover, left click confirm, "
                      "right click back) when playing with a single local viewport (offline solo or online solo).";
    mouse_ctrl.default_int = 0;
    r = sl_settings_register(&mouse_ctrl, &mouse_controls_setting);
    if (r != SL_OK)
        return (int32_t)r;

    sl_setting_desc stick_sens = {SL_SIZE(sl_setting_desc)};
    stick_sens.key = "port.input.stick_sensitivity";
    stick_sens.type = SL_SETTING_FLOAT;
    stick_sens.apply = SL_SETTING_APPLY_NOW;
    stick_sens.label = "Right-stick sensitivity";
    stick_sens.help = "Turning speed multiplier for the right stick (C-Stick) camera.";
    stick_sens.default_float = 1.0;
    stick_sens.min_float = 0.1;
    stick_sens.max_float = 4.0;
    r = sl_settings_register(&stick_sens, &stick_sensitivity_setting);
    if (r != SL_OK)
        return (int32_t)r;

    sl_setting_desc mouse_sens = {SL_SIZE(sl_setting_desc)};
    mouse_sens.key = "port.input.mouse_sensitivity";
    mouse_sens.type = SL_SETTING_FLOAT;
    mouse_sens.apply = SL_SETTING_APPLY_NOW;
    mouse_sens.label = "Mouse sensitivity";
    mouse_sens.help = "Turning speed multiplier for mouse camera look.";
    mouse_sens.default_float = 1.0;
    mouse_sens.min_float = 0.1;
    mouse_sens.max_float = 4.0;
    r = sl_settings_register(&mouse_sens, &mouse_sensitivity_setting);
    if (r != SL_OK)
        return (int32_t)r;
#endif // PREBURST_SONAR_MOUSE_API

    sl_setting_desc invert_y = {SL_SIZE(sl_setting_desc)};
    invert_y.key = "port.input.camera_invert_y";
    invert_y.type = SL_SETTING_BOOL;
    invert_y.apply = SL_SETTING_APPLY_NOW;
    invert_y.label = "Invert camera Y";
    invert_y.help = "Inverts vertical pitch for both mouse look and the right stick (C-Stick) camera.";
    invert_y.default_int = 0;
    return (int32_t)sl_settings_register(&invert_y, &camera_invert_y_setting);
}

extern "C" void preburst_mouse_init(uint64_t window_id) {
    g_window.id = window_id;
    if (g_mouse_initialized.exchange(1, std::memory_order_acq_rel) != 0)
        return;
#if defined(PREBURST_SONAR_MOUSE_API)
    (void)sl_window_set_pointer_hook(on_pointer_event, nullptr);
    (void)sl_window_set_wheel_hook(on_wheel_event, nullptr);
#endif
}

extern "C" void preburst_mouse_update_window(void) {
    if (g_window.id == 0 || g_mouse_initialized.load(std::memory_order_relaxed) == 0)
        return;
    sl_window_info info = {SL_SIZE(sl_window_info)};
    if (sl_window_get_info(g_window, &info) == SL_OK && info.width > 0 && info.height > 0) {
        std::lock_guard<std::mutex> lock(g_mouse_mutex);
        g_window_w = static_cast<float>(info.width);
        g_window_h = static_cast<float>(info.height);
    }
    const bool want_relative = mouse_capture_wanted();
    if (want_relative != g_last_relative) {
        g_last_relative = want_relative;
#if defined(PREBURST_SONAR_MOUSE_API)
        (void)sl_window_set_relative_mouse(g_window, want_relative ? 1 : 0);
#endif
        std::lock_guard<std::mutex> lock(g_mouse_mutex);
        g_mouse_dx = 0.0f;
        g_mouse_dy = 0.0f;
        if (!want_relative)
            g_mouse_moved_for_menu = false;
    }
}

extern "C" void preburst_mouse_get_position(float* x_out, float* y_out) {
    std::lock_guard<std::mutex> lock(g_mouse_mutex);
    if (x_out)
        *x_out = g_mouse_x;
    if (y_out)
        *y_out = g_mouse_y;
}

extern "C" int32_t preburst_mouse_take_hover_move(float* x_out, float* y_out) {
    if (!mouse_active_single_view())
        return 0;
    std::lock_guard<std::mutex> lock(g_mouse_mutex);
    if (!g_mouse_moved_for_menu)
        return 0;
    g_mouse_moved_for_menu = false;
    if (x_out)
        *x_out = g_mouse_x;
    if (y_out)
        *y_out = g_mouse_y;
    return 1;
}

extern "C" void preburst_mouse_window_size(float* w_out, float* h_out) {
    std::lock_guard<std::mutex> lock(g_mouse_mutex);
    if (w_out)
        *w_out = g_window_w > 0.0f ? g_window_w : 1280.0f;
    if (h_out)
        *h_out = g_window_h > 0.0f ? g_window_h : 960.0f;
}

extern "C" int32_t preburst_free_camera_enabled(void) {
    return (free_camera_setting.id != 0 && sl_settings_get_bool(free_camera_setting)) ? 1 : 0;
}

extern "C" int32_t preburst_mouse_controls_enabled(void) {
#if defined(PREBURST_SONAR_MOUSE_API)
    return (mouse_controls_setting.id != 0 && sl_settings_get_bool(mouse_controls_setting)) ? 1 : 0;
#else
    return 0;
#endif
}

extern "C" int32_t preburst_camera_free_step(int32_t view, int32_t port, int32_t close_up, int32_t* yaw_io,
                                             float* eye_y_io, float* eye_z_io) {
    if (close_up != 0 || yaw_io == nullptr || eye_y_io == nullptr || eye_z_io == nullptr)
        return 0;
    if (view < 0 || view >= 4 || port < 0 || port >= 4)
        return 0;

    const bool stick_cam = preburst_free_camera_enabled() != 0;
    const bool mouse_cam = preburst_mouse_controls_enabled() != 0 && is_split_screen() == 0;
    if (!stick_cam && !mouse_cam)
        return 0;

    const float stick_sens = stick_sensitivity();
    const float mouse_sens = mouse_sensitivity();
    const float inv_y = camera_invert_y_sign();

    float sx = 0.0f;
    float sy = 0.0f;
    if (stick_cam) {
        const ControllerInputContext* pad = &controller_input_state.controllers[port];
        sx = static_cast<float>(pad->cstick_x) * kStickNormScale;
        sy = static_cast<float>(pad->cstick_y) * kStickNormScale;
    }

    float mdx = 0.0f;
    float mdy = 0.0f;
    float wheel = 0.0f;
    if (mouse_cam) {
        std::lock_guard<std::mutex> lock(g_mouse_mutex);
        mdx = g_mouse_dx;
        mdy = g_mouse_dy;
        wheel = g_wheel_zoom_accum;
        g_mouse_dx = 0.0f;
        g_mouse_dy = 0.0f;
        g_wheel_zoom_accum = 0.0f;
    }

    const float base_y = *eye_y_io;
    const float base_z = *eye_z_io;
    const float base_radius = __builtin_sqrtf(base_y * base_y + base_z * base_z);
    if (!g_cam_pitch_init[view]) {
        g_cam_pitch[view] =
            base_radius > 0.001f ? static_cast<float>(atan2(static_cast<double>(base_y), static_cast<double>(base_z)))
                                 : 0.5f;
        g_cam_pitch_init[view] = true;
    }

    float yaw_deg = 0.0f;
    if (sx != 0.0f)
        yaw_deg += -sx * kStickYawSpeed * stick_sens;
    if (mdx != 0.0f)
        yaw_deg += -mdx * kMouseYawDegPerPx * mouse_sens;
    if (yaw_deg != 0.0f)
        *yaw_io = (int32_t)((uint16_t)(*yaw_io + (int32_t)(DEGREES_TO_ANGLE * yaw_deg)));

    float pitch_delta = 0.0f;
    if (sy != 0.0f)
        pitch_delta += sy * kStickPitchSpeed * stick_sens * inv_y;
    if (mdy != 0.0f)
        pitch_delta += mdy * kMousePitchRadPerPx * mouse_sens * inv_y;
    if (pitch_delta != 0.0f)
        g_cam_pitch[view] = clampf(g_cam_pitch[view] + pitch_delta, kMinPitchRad, kMaxPitchRad);

    if (wheel != 0.0f)
        g_cam_zoom[view] = clampf(g_cam_zoom[view] - wheel * kWheelZoomStep, kMinZoom, kMaxZoom);

    if (base_radius > 0.001f) {
        const float radius = base_radius * (mouse_cam ? g_cam_zoom[view] : 1.0f);
        const float pitch = clampf(g_cam_pitch[view], -kPi * 0.45f, kPi * 0.45f);
        *eye_y_io = radius * static_cast<float>(sin(static_cast<double>(pitch)));
        *eye_z_io = radius * static_cast<float>(cos(static_cast<double>(pitch)));
    }
    return 1;
}

extern "C" int32_t preburst_mouse_handle_button(uint32_t button_code, int32_t down, int32_t raw_port) {
#if !defined(PREBURST_SONAR_MOUSE_API)
    (void)button_code;
    (void)down;
    (void)raw_port;
    return 0;
#endif
    if (!mouse_active_single_view())
        return 0;
    const int32_t port = (raw_port >= 0 && raw_port < 4) ? raw_port : 0;
    if (!down)
        return 0;
    if (preburst_keyboard_is_in_game() != 0 && preburst_windows_cursor_menu_open(port) == 0)
        return 0;

    uint32_t extra = 0u;
    if (button_code == 1u)
        extra = PREBURST_KB_EXTRA_A;
    else if (button_code == 3u)
        extra = PREBURST_KB_EXTRA_B;
    else
        return 0;

    // Always use a one-shot tap so right-click (B) is never stripped by !standalone_open in the Start main menu.
    preburst_keyboard_extra_tap(port, extra);
    return 1;
}
