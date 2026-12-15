// SPDX-License-Identifier: GPL-3.0-or-later
// Real PC keyboard -> GameCube ASCII Keyboard SI seam, plus smart input routing between the sonarlib overlay, the
// in-game chat bar, PSO's modal text entry (TKeyBoardControl), PSO's title screen cheat codes (TItemReverseTechCtrl),
// and PSO's original Y-button chat / F-key shortcuts.
//
// In windowed play (preburst_keyboard_init), attaches a GameCube US ASCII keyboard on SI channel 3 through
// sl_dolphin_sdk_set_keyboard and installs the port's sl_window_set_input_hook callback. Headless, recorded, and
// replay runs never call preburst_keyboard_init so determinism is untouched.
#include "preburst_seam.h"

#include <sonar/input.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/ui.h>
#include <sonar/window.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace {

constexpr int32_t keyboard_si_channel = 3;
constexpr size_t latch_capacity = 32;

// GameCube ASCII keyboard scan codes (verified from decomp keyboard_us_unshifted_map @ 0x8049E378 &
// ControllerInput.cpp).
uint8_t hid_to_gc_scancode(uint16_t hid) {
    if (hid >= SL_INPUT_KEY_A && hid <= SL_INPUT_KEY_Z)
        return static_cast<uint8_t>(0x10u + (hid - SL_INPUT_KEY_A));
    if (hid >= SL_INPUT_KEY_1 && hid <= SL_INPUT_KEY_9)
        return static_cast<uint8_t>(0x2Au + (hid - SL_INPUT_KEY_1));
    if (hid == SL_INPUT_KEY_0)
        return 0x33u;
    if (hid >= SL_INPUT_KEY_F1 && hid <= SL_INPUT_KEY_F12)
        return static_cast<uint8_t>(0x40u + (hid - SL_INPUT_KEY_F1));
    switch (hid) {
    case SL_INPUT_KEY_HOME: return 0x06u;
    case SL_INPUT_KEY_END: return 0x07u;
    case SL_INPUT_KEY_MINUS:
    case SL_INPUT_KEY_KP_MINUS: return 0x34u;
    case SL_INPUT_KEY_EQUALS: return 0x35u;
    case SL_INPUT_KEY_LEFTBRACKET: return 0x37u;
    case SL_INPUT_KEY_RIGHTBRACKET: return 0x38u;
    case SL_INPUT_KEY_SEMICOLON: return 0x39u;
    case SL_INPUT_KEY_APOSTROPHE: return 0x3Au;
    case SL_INPUT_KEY_COMMA: return 0x3Cu;
    case SL_INPUT_KEY_PERIOD:
    case SL_INPUT_KEY_KP_PERIOD: return 0x3Du;
    case SL_INPUT_KEY_SLASH:
    case SL_INPUT_KEY_KP_DIVIDE: return 0x3Eu;
    case SL_INPUT_KEY_ESCAPE: return 0x4Cu;
    case SL_INPUT_KEY_INSERT: return 0x4Du;
    case SL_INPUT_KEY_DELETE: return 0x4Eu;
    case SL_INPUT_KEY_GRAVE: return 0x4Fu;
    case SL_INPUT_KEY_BACKSPACE: return 0x50u;
    case SL_INPUT_KEY_TAB: return 0x51u;
    case SL_INPUT_KEY_BACKSLASH:
    case SL_INPUT_KEY_NONUSBACKSLASH: return 0x52u;
    case SL_INPUT_KEY_CAPSLOCK: return 0x53u;
    case SL_INPUT_KEY_LSHIFT: return 0x54u;
    case SL_INPUT_KEY_RSHIFT: return 0x55u;
    case SL_INPUT_KEY_LCTRL:
    case SL_INPUT_KEY_RCTRL: return 0x56u;
    case SL_INPUT_KEY_LALT:
    case SL_INPUT_KEY_RALT: return 0x57u;
    case SL_INPUT_KEY_SPACE: return 0x59u;
    case SL_INPUT_KEY_LEFT: return 0x5Cu;
    case SL_INPUT_KEY_DOWN: return 0x5Du;
    case SL_INPUT_KEY_UP: return 0x5Eu;
    case SL_INPUT_KEY_RIGHT: return 0x5Fu;
    case SL_INPUT_KEY_RETURN:
    case SL_INPUT_KEY_KP_ENTER: return 0x61u;
    case SL_INPUT_KEY_KP_1: return 0x2Au;
    case SL_INPUT_KEY_KP_2: return 0x2Bu;
    case SL_INPUT_KEY_KP_3: return 0x2Cu;
    case SL_INPUT_KEY_KP_4: return 0x2Du;
    case SL_INPUT_KEY_KP_5: return 0x2Eu;
    case SL_INPUT_KEY_KP_6: return 0x2Fu;
    case SL_INPUT_KEY_KP_7: return 0x30u;
    case SL_INPUT_KEY_KP_8: return 0x31u;
    case SL_INPUT_KEY_KP_9: return 0x32u;
    case SL_INPUT_KEY_KP_0: return 0x33u;
    default: return 0u;
    }
}

bool is_modifier_gc(uint8_t gc) { return gc == 0x54u || gc == 0x55u || gc == 0x56u || gc == 0x57u; }

bool is_function_key_hid(uint16_t hid) { return hid >= SL_INPUT_KEY_F2 && hid <= SL_INPUT_KEY_F12; }

struct State {
    std::mutex mutex;
    // Currently held GC scan codes (bitmask over 0..127) routed to the SI keyboard.
    uint64_t held_lo = 0;
    uint64_t held_hi = 0;
    // Brief taps latched until at least one SI poll observes them so fast typing never drops a keystroke.
    // A 0 entry separates two consecutive presses of the same key across polls.
    uint8_t latched[latch_capacity] = {};
    uint8_t latched_mods[latch_capacity] = {}; // bit 0 = shift, bit 1 = ctrl, bit 2 = alt
    uint32_t latch_head = 0;
    uint32_t latch_count = 0;
    // Last non-modifier key delivered via latch so we emit one release frame before re-pressing the same key.
    uint8_t last_latched = 0;
    bool need_gap = false;

    void set_held(uint8_t gc, bool down) {
        if (gc == 0 || gc >= 128)
            return;
        if (gc < 64) {
            const uint64_t bit = uint64_t{1} << gc;
            held_lo = down ? (held_lo | bit) : (held_lo & ~bit);
        } else {
            const uint64_t bit = uint64_t{1} << (gc - 64);
            held_hi = down ? (held_hi | bit) : (held_hi & ~bit);
        }
    }

    bool is_held(uint8_t gc) const {
        if (gc == 0 || gc >= 128)
            return false;
        return gc < 64 ? ((held_lo >> gc) & 1u) != 0 : ((held_hi >> (gc - 64)) & 1u) != 0;
    }

    void push_latch(uint8_t gc, uint32_t mods) {
        if (gc == 0 || is_modifier_gc(gc))
            return;
        if (latch_count >= latch_capacity)
            return;
        const uint32_t idx = (latch_head + latch_count) % latch_capacity;
        latched[idx] = gc;
        latched_mods[idx] =
            static_cast<uint8_t>((mods & SL_WINDOW_MOD_SHIFT ? 1u : 0u) | (mods & SL_WINDOW_MOD_CTRL ? 2u : 0u) |
                                 (mods & SL_WINDOW_MOD_ALT ? 4u : 0u));
        ++latch_count;
    }

    void clear_all() {
        held_lo = 0;
        held_hi = 0;
        latch_head = 0;
        latch_count = 0;
        last_latched = 0;
        need_gap = false;
    }
};

State g_state;
std::atomic<int32_t> g_kb_control_depth{0};
std::atomic<int32_t> g_title_cheats_active{0};
std::atomic<int32_t> g_game_chat_active{0};
std::atomic<int32_t> g_in_game{0};
std::atomic<int32_t> g_initialized{0};

int read_gc_keyboard_keys(void* user, uint8_t out[3]) {
    (void)user;
    out[0] = out[1] = out[2] = 0;
    std::lock_guard<std::mutex> lock(g_state.mutex);
    if (g_state.need_gap) {
        // Emit one empty/modifier-only poll so KBDXfer sees a key-up transition before repeating the same key.
        g_state.need_gap = false;
        int n = 0;
        if (g_state.is_held(0x54u) && n < 3)
            out[n++] = 0x54u;
        else if (g_state.is_held(0x55u) && n < 3)
            out[n++] = 0x55u;
        return 1;
    }
    int n = 0;
    if (g_state.latch_count > 0) {
        const uint8_t gc = g_state.latched[g_state.latch_head];
        const uint8_t mods = g_state.latched_mods[g_state.latch_head];
        if (gc == g_state.last_latched) {
            // Ensure a release poll precedes re-pressing the same scan code.
            g_state.last_latched = 0;
            return 1;
        }
        g_state.latch_head = (g_state.latch_head + 1) % latch_capacity;
        --g_state.latch_count;
        if ((mods & 1u) && n < 3)
            out[n++] = 0x54u;
        if ((mods & 2u) && n < 3)
            out[n++] = 0x56u;
        if ((mods & 4u) && n < 3)
            out[n++] = 0x57u;
        if (n < 3)
            out[n++] = gc;
        g_state.last_latched = gc;
        if (g_state.latch_count > 0 && g_state.latched[g_state.latch_head] == gc)
            g_state.need_gap = true;
        return 1;
    }
    g_state.last_latched = 0;
    // Report currently held keys (modifiers first so Shift/Ctrl/Alt are never crowded out).
    static constexpr uint8_t mod_codes[4] = {0x54u, 0x55u, 0x56u, 0x57u};
    for (uint8_t m : mod_codes) {
        if (g_state.is_held(m) && n < 3)
            out[n++] = m;
    }
    for (uint8_t code = 1; code < 128 && n < 3; ++code) {
        if (is_modifier_gc(code))
            continue;
        if (g_state.is_held(code))
            out[n++] = code;
    }
    return 1;
}

int keyboard_input_hook(void* user, const sl_window_input_record* record) {
    (void)user;
    if (record == nullptr || record->kind != SL_INPUT_DEVICE_KEYBOARD || record->event.type != SL_INPUT_EVENT_KEY)
        return 0;

#if defined(SONAR_WITH_UI)
    // Never interfere with the sonarlib RmlUi overlay when it is open.
    if (sl_ui_is_initialized() && sl_ui_is_visible()) {
        if (record->event.value == 0) {
            std::lock_guard<std::mutex> lock(g_state.mutex);
            g_state.set_held(hid_to_gc_scancode(record->event.code), false);
        }
        return 0;
    }
#endif

    const uint16_t hid = record->event.code;
    const bool down = record->event.value != 0;
    const uint32_t mods = record->modifiers;

    // Always let F1 (sonarlib overlay toggle), F11, and Alt+Enter (fullscreen toggle) pass through untouched.
    if (hid == SL_INPUT_KEY_F1 || hid == SL_INPUT_KEY_F11 ||
        ((mods & SL_WINDOW_MOD_ALT) && (hid == SL_INPUT_KEY_RETURN || hid == SL_INPUT_KEY_KP_ENTER)))
        return 0;

    // When the keyboard is unseated, let Enter/Return pass through to sonarlib so the keyboard player can claim a seat.
    if (down && (hid == SL_INPUT_KEY_RETURN || hid == SL_INPUT_KEY_KP_ENTER) && record->device.id != 0 &&
        sl_input_device_get_port(record->device) == SL_INPUT_PORT_NONE)
        return 0;

    // 1. In-game pso-rewritten chat bar: handles Enter/'/' to open, typing while open, Esc to close, PgUp/PgDn scroll.
    if (g_kb_control_depth.load(std::memory_order_acquire) == 0 &&
        g_game_chat_active.load(std::memory_order_acquire) == 0) {
        if (preburst_chat_handle_key(hid, mods, down ? 1 : 0) != 0)
            return down ? 1 : 0;
    }

    const uint8_t gc = hid_to_gc_scancode(hid);
    if (gc == 0)
        return 0;

    // 2. Active GC text-entry control (TKeyBoardControl: character name, team name, password, mail, guild card, etc.)
    //    or active Y-button TWindowChat soft keyboard: route full real keyboard to SI and suppress keyboard-to-pad,
    //    only while SI channel 3 is free for the virtual GC ASCII keyboard (not occupied by Player 4 in 4P co-op).
    const bool si_kb_ready = sl_input_port_device_count(static_cast<uint32_t>(keyboard_si_channel)) == 0;
    const bool modal_kb = si_kb_ready && (g_kb_control_depth.load(std::memory_order_acquire) > 0 ||
                                          g_game_chat_active.load(std::memory_order_acquire) > 0);
    if (modal_kb) {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        g_state.set_held(gc, down);
        if (down)
            g_state.push_latch(gc, mods);
        return down ? 1 : 0;
    }

    // 3. Title screen cheat codes (TItemReverseTechCtrl: uraending, gyakukaiten, kousokukaiten):
    //    forward letter keys a..z to the GC SI keyboard without blocking keyboard-pad navigation keys.
    if (g_title_cheats_active.load(std::memory_order_acquire) != 0 && hid >= SL_INPUT_KEY_A && hid <= SL_INPUT_KEY_Z) {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        g_state.set_held(gc, down);
        if (down)
            g_state.push_latch(gc, mods);
        return 0;
    }

    // 4. In-game F2-F12 shortcuts and modifier combos (lobby actions / shortcut chat) pass to SI keyboard.
    if (g_in_game.load(std::memory_order_acquire) != 0 && (is_function_key_hid(hid) || is_modifier_gc(gc))) {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        g_state.set_held(gc, down);
        if (down && !is_modifier_gc(gc))
            g_state.push_latch(gc, mods);
        return 0;
    }

    // Ensure key releases clear any held bit so keys never stick across state transitions.
    if (!down) {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        g_state.set_held(gc, false);
    }
    return 0;
}

} // namespace

extern "C" void preburst_keyboard_init(void) {
    if (g_initialized.exchange(1, std::memory_order_acq_rel) != 0)
        return;
    sl_dolphin_sdk_keyboard kb = {SL_SIZE(sl_dolphin_sdk_keyboard)};
    kb.layout = 1; // US ASCII layout
    kb.read_keys = read_gc_keyboard_keys;
    (void)sl_dolphin_sdk_set_keyboard(keyboard_si_channel, &kb);
    (void)sl_window_set_input_hook(keyboard_input_hook, nullptr);
}

extern "C" void preburst_keyboard_control_enter(void) { g_kb_control_depth.fetch_add(1, std::memory_order_acq_rel); }

extern "C" void preburst_keyboard_control_leave(void) {
    const int32_t prev = g_kb_control_depth.fetch_sub(1, std::memory_order_acq_rel);
    if (prev <= 1) {
        g_kb_control_depth.store(0, std::memory_order_release);
        std::lock_guard<std::mutex> lock(g_state.mutex);
        g_state.clear_all();
    }
}

extern "C" void preburst_title_cheats_set(int32_t active) {
    g_title_cheats_active.store(active != 0 ? 1 : 0, std::memory_order_release);
    if (!active) {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        g_state.clear_all();
    }
}

extern "C" void preburst_keyboard_chat_active_set(int32_t active) {
    g_game_chat_active.store(active != 0 ? 1 : 0, std::memory_order_release);
}

extern "C" void preburst_keyboard_in_game_set(int32_t active) {
    g_in_game.store(active != 0 ? 1 : 0, std::memory_order_release);
}
