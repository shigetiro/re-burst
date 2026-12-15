// SPDX-License-Identifier: GPL-3.0-or-later
// Local co-op Multi Mode seating bridge (preburst_seam.h): automatically splits shared Port 0 devices (e.g. Keyboard +
// Gamepad in default SL_INPUT_SEATING_SHARED) into P1 & P2 when entering Multi Mode, pops a toast + identification
// rumble, watches for hot-plugged devices while waiting for P2, and restores shared P1 seating when backing out
// immediately without playing or manually reassigning ports.
#include "preburst_seam.h"

#include <sonar/input.h>
#include <sonar/log.h>
#include <sonar/runtime.h>
#if defined(SONAR_WITH_UI)
#include <sonar/ui.h>
#endif

#include <atomic>
#include <cstdio>
#include <cstring>

namespace {

constexpr uint32_t max_snapshot_devices = 64;

enum LeaveRequest : int32_t {
    LEAVE_NONE = 0,
    LEAVE_COMMIT = 1,
    LEAVE_RESTORE = 2,
};

struct DeviceSeat {
    uint32_t id = 0;
    uint32_t port = SL_INPUT_PORT_NONE;
};

struct AutoSplitState {
    bool active = false;
    sl_input_device moved_device{0};
    sl_input_device_kind moved_kind = SL_INPUT_DEVICE_GAMEPAD;
    uint32_t target_port = SL_INPUT_PORT_NONE;
    uint32_t snapshot_count = 0;
    DeviceSeat snapshot[max_snapshot_devices]{};
};

std::atomic<int32_t> g_windowed{0};
std::atomic<int32_t> g_req_enter{0};
std::atomic<int32_t> g_req_poll_split{0};
std::atomic<int32_t> g_req_leave{LEAVE_NONE};
// Game-thread post-overlay debounce frames so closing the Players overlay never leaks B/A/Start into PSO.
std::atomic<int32_t> g_suppress_frames{0};

AutoSplitState g_split;

const char* device_label(const sl_input_device_info& info) {
    if (info.kind == SL_INPUT_DEVICE_KEYBOARD)
        return "Keyboard";
    if (info.kind == SL_INPUT_DEVICE_GAMEPAD)
        return info.name[0] ? info.name : "Controller";
    return "Device";
}

uint32_t count_connected_ports() {
    const uint32_t ports = sl_input_port_count();
    uint32_t connected = 0;
    for (uint32_t p = 0; p < ports; ++p)
        if (sl_input_port_device_count(p) > 0)
            ++connected;
    return connected;
}

void capture_snapshot(AutoSplitState& st) {
    sl_input_device list[max_snapshot_devices]{};
    const uint32_t n = sl_input_device_list(list, max_snapshot_devices);
    st.snapshot_count = n < max_snapshot_devices ? n : max_snapshot_devices;
    for (uint32_t i = 0; i < st.snapshot_count; ++i) {
        st.snapshot[i].id = list[i].id;
        st.snapshot[i].port = sl_input_device_get_port(list[i]);
    }
}

bool snapshot_matches(const AutoSplitState& st) {
    sl_input_device list[max_snapshot_devices]{};
    const uint32_t n = sl_input_device_list(list, max_snapshot_devices);
    if (n != st.snapshot_count)
        return false;
    for (uint32_t i = 0; i < n; ++i) {
        if (list[i].id != st.snapshot[i].id || sl_input_device_get_port(list[i]) != st.snapshot[i].port)
            return false;
    }
    return true;
}

void do_try_split() {
    if (!sl_input_is_initialized())
        return;
    if (sl_input_get_seating() != SL_INPUT_SEATING_SHARED)
        return;
    if (count_connected_ports() >= 2)
        return;

    const uint64_t now = sl_runtime_time_ns();
    sl_input_device moved{0};
    uint32_t target = SL_INPUT_PORT_NONE;
    if (sl_input_split_shared_port(0, now, &moved, &target) != SL_OK)
        return;

    sl_input_device_info moved_info{};
    moved_info.struct_size = sizeof moved_info;
    if (sl_input_device_get_info(moved, &moved_info) != SL_OK)
        return;

    // Identify P1 & P2 devices for a clear notification toast and buzz the gamepad so the controller player feels it.
    sl_input_device list[max_snapshot_devices]{};
    const uint32_t count = sl_input_device_list(list, max_snapshot_devices);
    const uint32_t listed = count < max_snapshot_devices ? count : max_snapshot_devices;
    bool p1_has_kb = false;
    bool p1_has_pad = false;
    sl_input_device pad_to_buzz{0};
    if (moved_info.kind == SL_INPUT_DEVICE_GAMEPAD)
        pad_to_buzz = moved;
    for (uint32_t i = 0; i < listed; ++i) {
        sl_input_device_info info{};
        info.struct_size = sizeof info;
        if (sl_input_device_get_info(list[i], &info) != SL_OK)
            continue;
        if (info.port == 0) {
            if (info.kind == SL_INPUT_DEVICE_KEYBOARD)
                p1_has_kb = true;
            else if (info.kind == SL_INPUT_DEVICE_GAMEPAD) {
                p1_has_pad = true;
                if (pad_to_buzz.id == 0)
                    pad_to_buzz = list[i];
            }
        }
    }
    if (pad_to_buzz.id != 0)
        (void)sl_input_device_pulse_rumble(pad_to_buzz, 0.55f, 160);

    char toast[160];
    if (moved_info.kind == SL_INPUT_DEVICE_KEYBOARD && p1_has_pad) {
        std::snprintf(toast, sizeof toast, "Multi Mode: Controller is Player 1, Keyboard is Player %u", target + 1);
    } else if (moved_info.kind == SL_INPUT_DEVICE_GAMEPAD && p1_has_kb) {
        std::snprintf(toast, sizeof toast, "Multi Mode: Keyboard is Player 1, Controller is Player %u", target + 1);
    } else {
        std::snprintf(toast, sizeof toast, "Multi Mode: %s moved to Player %u", device_label(moved_info), target + 1);
    }
    SL_INFO("preburst.coop", "%s", toast);
#if defined(SONAR_WITH_UI)
    if (sl_ui_is_initialized())
        (void)sl_ui_notify(toast, 0);
#endif

    g_split.active = true;
    g_split.moved_device = moved;
    g_split.moved_kind = moved_info.kind;
    g_split.target_port = target;
    capture_snapshot(g_split);
}

void do_leave(bool restore_shared) {
    if (!g_split.active)
        return;
    const AutoSplitState saved = g_split;
    g_split.active = false;
    if (!restore_shared || !sl_input_is_initialized())
        return;
    if (sl_input_get_seating() != SL_INPUT_SEATING_SHARED)
        return;
    if (!snapshot_matches(saved))
        return;

    const uint64_t now = sl_runtime_time_ns();
    if (saved.moved_kind != SL_INPUT_DEVICE_GAMEPAD) {
        // Move the keyboard and any paired mouse back to shared Port 0 together.
        sl_input_device list[max_snapshot_devices]{};
        const uint32_t count = sl_input_device_list(list, max_snapshot_devices);
        const uint32_t listed = count < max_snapshot_devices ? count : max_snapshot_devices;
        for (uint32_t i = 0; i < listed; ++i) {
            sl_input_device_info info{};
            info.struct_size = sizeof info;
            if (sl_input_device_get_info(list[i], &info) == SL_OK && info.port == saved.target_port &&
                info.kind != SL_INPUT_DEVICE_GAMEPAD) {
                (void)sl_input_device_set_port(list[i], 0, now);
            }
        }
    } else {
        (void)sl_input_device_set_port(saved.moved_device, 0, now);
    }
    SL_INFO("preburst.coop", "restored shared Player 1 seating");
}

} // namespace

extern "C" void preburst_coop_set_windowed(int32_t windowed) {
    g_windowed.store(windowed != 0 ? 1 : 0, std::memory_order_release);
}

extern "C" void preburst_coop_poll_main(void) {
    const int32_t leave = g_req_leave.exchange(LEAVE_NONE, std::memory_order_acq_rel);
    if (leave != LEAVE_NONE)
        do_leave(leave == LEAVE_RESTORE);
    const int32_t enter = g_req_enter.exchange(0, std::memory_order_acq_rel);
    const int32_t poll_split = g_req_poll_split.exchange(0, std::memory_order_acq_rel);
    if (enter != 0 || poll_split != 0)
        do_try_split();
}

extern "C" void preburst_coop_char_select_enter(void) {
    if (g_windowed.load(std::memory_order_acquire) != 0) {
        g_req_leave.store(LEAVE_NONE, std::memory_order_release);
        g_req_enter.store(1, std::memory_order_release);
    } else {
        do_try_split();
    }
}

extern "C" void preburst_coop_char_select_poll(int32_t ready_count) {
    if (preburst_ui_is_open() != 0) {
        g_suppress_frames.store(3, std::memory_order_release);
    } else {
        int32_t left = g_suppress_frames.load(std::memory_order_acquire);
        if (left > 0)
            g_suppress_frames.store(left - 1, std::memory_order_release);
    }
    if (ready_count < 2) {
        if (g_windowed.load(std::memory_order_acquire) != 0)
            g_req_poll_split.store(1, std::memory_order_release);
        else
            do_try_split();
    }
}

extern "C" void preburst_coop_char_select_leave(int32_t restore_shared) {
    if (g_windowed.load(std::memory_order_acquire) != 0) {
        g_req_enter.store(0, std::memory_order_release);
        g_req_poll_split.store(0, std::memory_order_release);
        g_req_leave.store(restore_shared != 0 ? LEAVE_RESTORE : LEAVE_COMMIT, std::memory_order_release);
    } else {
        do_leave(restore_shared != 0);
    }
}

extern "C" int32_t preburst_coop_ui_suppressed(void) {
    if (preburst_ui_is_open() != 0)
        return 1;
    return g_suppress_frames.load(std::memory_order_acquire) > 0 ? 1 : 0;
}
