// SPDX-License-Identifier: GPL-3.0-or-later
// High-resolution native in-game keyboard chat bar & smooth fading message panel built directly on PSO's original
// decomp chat pipeline and rendered via sonarlib's native RmlUi HUD layer (#port-hud):
// - Keeps 100% of original GameCube controller chat (Y button -> Soft Keyboard / Word Select / Symbol Chat).
// - Press Space (in PSO PC default layout) or '/' in gameplay to open the dynamically scaled lower-left composer bar;
//   type with a real PC keyboard (66-byte PSO capacity, Left/Right/Home/End cursor editing, Backspace/Delete,
//   Ctrl+Backspace word delete, Ctrl+C/Ctrl+V clipboard support, Up/Down sent-history recall).
// - Press Enter to submit straight through PSO's original chat_accept_submission -> submit_chat_text pipeline
//   (with \tE / \tJ language tag), firing original TProtocol::send_chat online, TWindowFukidasi speech balloon + sound
//   offline, TWindowMessageLog history, and quest chat sensors.
// - Mirrors every line added to PSO's chat log (local + online received + controller chats) into a 200-line scrollback
//   panel rendered at full native window DPI with exact single-curve fadeouts driven by real frame delta_seconds.
// - Inactive when headless / without RmlUi overlay so deterministic tests are untouched.
#include "preburst_seam.h"

#if defined(SONAR_WITH_UI)

#include <sonar/input.h>
#include <sonar/ui.h>
#include <sonar/window.h>

#include "pso/ui/Language.h"
#include "pso/ui/chat/ChatShortcuts.h"
#include "pso/ui/window/TWindowCtrl.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace {

constexpr size_t chat_capacity = 66;    // Original TWindowChat keyboard text field capacity
constexpr size_t log_max_lines = 200;   // Scrollback capacity (matching pso-rewritten)
constexpr size_t history_max = 32;      // Sent message recall ring
constexpr float recent_hold_sec = 8.0f; // Seconds a message stays fully opaque before fading
constexpr float recent_fade_sec = 1.5f; // Smooth cubic fade-out duration
constexpr size_t recent_visible_rows = 6;
constexpr size_t expanded_visible_rows = 12;

struct LogEntry {
    char text[256];
    float age_sec;
};

struct ChatState {
    std::mutex mutex;
    bool in_game = false;
    bool composer_open = false;
    bool log_expanded = false;

    // Smooth visual animation state (driven on main thread by real delta_seconds).
    float composer_anim = 0.0f; // 0 = hidden, 1 = fully visible
    float panel_anim = 0.0f;    // 0 = hidden, 1 = fully visible
    float blink_sec = 0.0f;
    bool hud_active = false;

    // Composer text buffer and cursor byte index.
    char draft[chat_capacity + 1] = "";
    size_t draft_len = 0;
    size_t cursor = 0;

    // Snapshot kept during composer fade-out so closing does not flash an empty "0/66" strip.
    char closing_draft[chat_capacity + 1] = "";
    size_t closing_len = 0;

    // Sent message recall history (newest at (hist_head - 1)).
    char history[history_max][chat_capacity + 1] = {};
    size_t hist_count = 0;
    size_t hist_head = 0;
    int hist_browse = -1;

    // Queued submission waiting for game thread / PSO submit cooldown.
    bool has_pending_submit = false;
    char pending_submit[chat_capacity + 1] = "";

    // Scrollback log ring.
    LogEntry log[log_max_lines] = {};
    size_t log_head = 0;
    size_t log_count = 0;
    size_t scroll_offset = 0;

    void reset_draft() {
        draft[0] = '\0';
        draft_len = 0;
        cursor = 0;
        hist_browse = -1;
        blink_sec = 0.0f;
    }

    void close_composer() {
        std::memcpy(closing_draft, draft, draft_len + 1);
        closing_len = draft_len;
        composer_open = false;
        reset_draft();
    }

    void set_draft(const char* src) {
        size_t len = std::strlen(src);
        if (len > chat_capacity)
            len = chat_capacity;
        std::memcpy(draft, src, len);
        draft[len] = '\0';
        draft_len = len;
        cursor = len;
        blink_sec = 0.0f;
    }

    void insert_char(char c) {
        if (draft_len >= chat_capacity || c < 0x20 || c > 0x7E)
            return;
        std::memmove(draft + cursor + 1, draft + cursor, draft_len - cursor + 1);
        draft[cursor] = c;
        ++draft_len;
        ++cursor;
        hist_browse = -1;
        blink_sec = 0.0f;
    }

    void insert_text(const char* src) {
        if (src == nullptr)
            return;
        for (const char* p = src; *p != '\0' && draft_len < chat_capacity; ++p) {
            if (*p >= 0x20 && *p <= 0x7E)
                insert_char(*p);
        }
    }

    void backspace() {
        if (cursor == 0)
            return;
        std::memmove(draft + cursor - 1, draft + cursor, draft_len - cursor + 1);
        --draft_len;
        --cursor;
        hist_browse = -1;
        blink_sec = 0.0f;
    }

    void backspace_word() {
        if (cursor == 0)
            return;
        size_t start = cursor;
        while (start > 0 && draft[start - 1] == ' ')
            --start;
        while (start > 0 && draft[start - 1] != ' ')
            --start;
        const size_t removed = cursor - start;
        std::memmove(draft + start, draft + cursor, draft_len - cursor + 1);
        draft_len -= removed;
        cursor = start;
        hist_browse = -1;
        blink_sec = 0.0f;
    }

    void del_char() {
        if (cursor >= draft_len)
            return;
        std::memmove(draft + cursor, draft + cursor + 1, draft_len - cursor);
        --draft_len;
        hist_browse = -1;
        blink_sec = 0.0f;
    }

    void push_history(const char* line) {
        if (line[0] == '\0')
            return;
        if (hist_count > 0) {
            const size_t prev = (hist_head + history_max - 1) % history_max;
            if (std::strcmp(history[prev], line) == 0)
                return;
        }
        std::snprintf(history[hist_head], sizeof history[hist_head], "%s", line);
        hist_head = (hist_head + 1) % history_max;
        if (hist_count < history_max)
            ++hist_count;
    }

    void push_log(const char* raw) {
        if (raw == nullptr || raw[0] == '\0')
            return;
        // Strip PSO control sequences (\tX language/color tags) and control chars into clean display text.
        char clean[256];
        size_t out = 0;
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(raw); *p != 0 && out + 1 < sizeof clean;
             ++p) {
            if (*p == '\t' && p[1] != 0) {
                ++p;
                continue;
            }
            if (*p == '\n' || *p == '\r') {
                clean[out++] = ' ';
                continue;
            }
            if (*p >= 0x20)
                clean[out++] = static_cast<char>(*p);
        }
        while (out > 0 && clean[out - 1] == ' ')
            --out;
        clean[out] = '\0';
        if (out == 0)
            return;

        size_t slot;
        if (log_count < log_max_lines) {
            slot = (log_head + log_count) % log_max_lines;
            ++log_count;
        } else {
            slot = log_head;
            log_head = (log_head + 1) % log_max_lines;
        }
        std::memcpy(log[slot].text, clean, out + 1);
        log[slot].age_sec = 0.0f;
        if (scroll_offset > 0)
            ++scroll_offset;
    }
};

ChatState g_chat;

// Maps USB HID usage + shift modifier to printable US ASCII, or 0 if non-printable.
char hid_to_ascii(uint16_t hid, bool shift) {
    if (hid >= SL_INPUT_KEY_A && hid <= SL_INPUT_KEY_Z)
        return static_cast<char>((shift ? 'A' : 'a') + (hid - SL_INPUT_KEY_A));
    if (hid >= SL_INPUT_KEY_1 && hid <= SL_INPUT_KEY_9) {
        static constexpr char shifted[] = "!@#$%^&*(";
        return shift ? shifted[hid - SL_INPUT_KEY_1] : static_cast<char>('1' + (hid - SL_INPUT_KEY_1));
    }
    switch (hid) {
    case SL_INPUT_KEY_0: return shift ? ')' : '0';
    case SL_INPUT_KEY_SPACE: return ' ';
    case SL_INPUT_KEY_MINUS: return shift ? '_' : '-';
    case SL_INPUT_KEY_EQUALS: return shift ? '+' : '=';
    case SL_INPUT_KEY_LEFTBRACKET: return shift ? '{' : '[';
    case SL_INPUT_KEY_RIGHTBRACKET: return shift ? '}' : ']';
    case SL_INPUT_KEY_BACKSLASH:
    case SL_INPUT_KEY_NONUSBACKSLASH: return shift ? '|' : '\\';
    case SL_INPUT_KEY_SEMICOLON: return shift ? ':' : ';';
    case SL_INPUT_KEY_APOSTROPHE: return shift ? '"' : '\'';
    case SL_INPUT_KEY_GRAVE: return shift ? '~' : '`';
    case SL_INPUT_KEY_COMMA: return shift ? '<' : ',';
    case SL_INPUT_KEY_PERIOD: return shift ? '>' : '.';
    case SL_INPUT_KEY_SLASH: return shift ? '?' : '/';
    case SL_INPUT_KEY_KP_DIVIDE: return '/';
    case SL_INPUT_KEY_KP_MULTIPLY: return '*';
    case SL_INPUT_KEY_KP_MINUS: return '-';
    case SL_INPUT_KEY_KP_PLUS: return '+';
    case SL_INPUT_KEY_KP_PERIOD: return '.';
    case SL_INPUT_KEY_KP_1: return '1';
    case SL_INPUT_KEY_KP_2: return '2';
    case SL_INPUT_KEY_KP_3: return '3';
    case SL_INPUT_KEY_KP_4: return '4';
    case SL_INPUT_KEY_KP_5: return '5';
    case SL_INPUT_KEY_KP_6: return '6';
    case SL_INPUT_KEY_KP_7: return '7';
    case SL_INPUT_KEY_KP_8: return '8';
    case SL_INPUT_KEY_KP_9: return '9';
    case SL_INPUT_KEY_KP_0: return '0';
    default: return 0;
    }
}

float smoothstep(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float line_alpha(float age_sec, bool pinned) {
    if (pinned)
        return 1.0f;
    if (age_sec <= recent_hold_sec)
        return 1.0f;
    if (age_sec >= recent_hold_sec + recent_fade_sec)
        return 0.0f;
    const float t = 1.0f - (age_sec - recent_hold_sec) / recent_fade_sec;
    return smoothstep(t);
}

struct RmlBuf {
    char* data;
    size_t cap;
    size_t len;

    void raw(const char* s) {
        if (!s || len >= cap)
            return;
        const size_t n = std::strlen(s);
        const size_t take = std::min(n, cap - 1 - len);
        std::memcpy(data + len, s, take);
        len += take;
        data[len] = '\0';
    }

    void escaped(const char* s, size_t max_bytes = SIZE_MAX) {
        if (!s)
            return;
        for (size_t i = 0; s[i] != '\0' && i < max_bytes && len + 8 < cap; ++i) {
            switch (s[i]) {
            case '&': raw("&amp;"); break;
            case '<': raw("&lt;"); break;
            case '>': raw("&gt;"); break;
            case '"': raw("&quot;"); break;
            default:
                data[len++] = s[i];
                data[len] = '\0';
                break;
            }
        }
    }

    void fmt(const char* format, ...) {
        if (len + 1 >= cap)
            return;
        va_list args;
        va_start(args, format);
        const int n = std::vsnprintf(data + len, cap - len, format, args);
        va_end(args);
        if (n > 0)
            len = std::min(cap - 1, len + static_cast<size_t>(n));
    }
};

} // namespace

extern "C" int32_t preburst_chat_handle_key(uint16_t hid, uint32_t modifiers, int32_t down, int32_t cursor_menu_open,
                                            int32_t allow_space_open) {
    if (preburst_ui_available() == 0)
        return 0;

    std::lock_guard<std::mutex> lock(g_chat.mutex);
    if (!g_chat.in_game)
        return 0;

    // When closed, listen for Space (when unbound in PSO PC mode) or '/' outside cursor menus to open the composer,
    // and PgUp/PgDn to scroll the chat log.
    if (!g_chat.composer_open) {
        if (!down)
            return 0;
        if (cursor_menu_open == 0 && allow_space_open != 0 && hid == SL_INPUT_KEY_SPACE &&
            !(modifiers & (SL_WINDOW_MOD_ALT | SL_WINDOW_MOD_CTRL | SL_WINDOW_MOD_SHIFT | SL_WINDOW_MOD_GUI))) {
            g_chat.composer_open = true;
            g_chat.reset_draft();
            return 1;
        }
        if (cursor_menu_open == 0 && hid == SL_INPUT_KEY_SLASH &&
            !(modifiers & (SL_WINDOW_MOD_ALT | SL_WINDOW_MOD_CTRL | SL_WINDOW_MOD_SHIFT | SL_WINDOW_MOD_GUI))) {
            g_chat.composer_open = true;
            g_chat.reset_draft();
            g_chat.insert_char('/');
            return 1;
        }
        if (hid == SL_INPUT_KEY_PAGEUP) {
            g_chat.scroll_offset += 3;
            return 1;
        }
        if (hid == SL_INPUT_KEY_PAGEDOWN) {
            g_chat.scroll_offset = g_chat.scroll_offset > 3 ? g_chat.scroll_offset - 3 : 0;
            return 1;
        }
        return 0;
    }

    // Composer is open: consume all keyboard presses so WASD/Space/Shift/E/Q/R never leak to gameplay.
    if (!down)
        return 0;

    const bool ctrl = (modifiers & (SL_WINDOW_MOD_CTRL | SL_WINDOW_MOD_GUI)) != 0;
    switch (hid) {
    case SL_INPUT_KEY_ESCAPE: g_chat.close_composer(); return 1;
    case SL_INPUT_KEY_RETURN:
    case SL_INPUT_KEY_KP_ENTER:
        if (g_chat.draft_len > 0) {
            std::memcpy(g_chat.pending_submit, g_chat.draft, g_chat.draft_len + 1);
            g_chat.has_pending_submit = true;
            g_chat.push_history(g_chat.draft);
            g_chat.scroll_offset = 0;
        }
        g_chat.close_composer();
        return 1;
    case SL_INPUT_KEY_BACKSPACE:
        if (ctrl)
            g_chat.backspace_word();
        else
            g_chat.backspace();
        return 1;
    case SL_INPUT_KEY_DELETE: g_chat.del_char(); return 1;
    case SL_INPUT_KEY_LEFT:
        if (g_chat.cursor > 0) {
            --g_chat.cursor;
            g_chat.blink_sec = 0.0f;
        }
        return 1;
    case SL_INPUT_KEY_RIGHT:
        if (g_chat.cursor < g_chat.draft_len) {
            ++g_chat.cursor;
            g_chat.blink_sec = 0.0f;
        }
        return 1;
    case SL_INPUT_KEY_HOME:
        g_chat.cursor = 0;
        g_chat.blink_sec = 0.0f;
        return 1;
    case SL_INPUT_KEY_END:
        g_chat.cursor = g_chat.draft_len;
        g_chat.blink_sec = 0.0f;
        return 1;
    case SL_INPUT_KEY_UP:
        if (g_chat.hist_count > 0) {
            if (g_chat.hist_browse + 1 < static_cast<int>(g_chat.hist_count))
                ++g_chat.hist_browse;
            const size_t idx =
                (g_chat.hist_head + history_max - 1 - static_cast<size_t>(g_chat.hist_browse)) % history_max;
            g_chat.set_draft(g_chat.history[idx]);
        }
        return 1;
    case SL_INPUT_KEY_DOWN:
        if (g_chat.hist_browse > 0) {
            --g_chat.hist_browse;
            const size_t idx =
                (g_chat.hist_head + history_max - 1 - static_cast<size_t>(g_chat.hist_browse)) % history_max;
            g_chat.set_draft(g_chat.history[idx]);
        } else if (g_chat.hist_browse == 0) {
            g_chat.reset_draft();
        }
        return 1;
    case SL_INPUT_KEY_PAGEUP: g_chat.scroll_offset += 3; return 1;
    case SL_INPUT_KEY_PAGEDOWN:
        g_chat.scroll_offset = g_chat.scroll_offset > 3 ? g_chat.scroll_offset - 3 : 0;
        return 1;
    case SL_INPUT_KEY_TAB: g_chat.log_expanded = !g_chat.log_expanded; return 1;
    default: {
        if (ctrl && hid == SL_INPUT_KEY_C) {
            if (g_chat.draft_len > 0)
                (void)sl_ui_set_clipboard(g_chat.draft);
            return 1;
        }
        if (ctrl && hid == SL_INPUT_KEY_V) {
            char clip[256] = "";
            if (sl_ui_get_clipboard(clip, sizeof clip) == SL_OK && clip[0] != '\0')
                g_chat.insert_text(clip);
            return 1;
        }
        if ((modifiers & (SL_WINDOW_MOD_CTRL | SL_WINDOW_MOD_ALT | SL_WINDOW_MOD_GUI)) == 0) {
            const char ch = hid_to_ascii(hid, (modifiers & SL_WINDOW_MOD_SHIFT) != 0);
            if (ch != 0)
                g_chat.insert_char(ch);
        }
        return 1;
    }
    }
}

extern "C" void preburst_chat_tick(int32_t original_chat_active) {
    preburst_keyboard_in_game_set(1);
    preburst_keyboard_chat_active_set(original_chat_active);

    char to_send[chat_capacity + 1] = "";
    bool should_send = false;
    {
        std::lock_guard<std::mutex> lock(g_chat.mutex);
        g_chat.in_game = true;
        if (original_chat_active != 0 && g_chat.composer_open) {
            g_chat.close_composer();
        }
        if (g_chat.has_pending_submit && TWindowCtrl::is_submit_cooldown_clear()) {
            std::memcpy(to_send, g_chat.pending_submit, sizeof to_send);
            g_chat.has_pending_submit = false;
            g_chat.pending_submit[0] = '\0';
            should_send = true;
        }
    }

    if (should_send && to_send[0] != '\0') {
        ChatShortcut submission{};
        submission.kind.value = 1;
        const char lang = (current_language == LANGUAGE_JAPANESE) ? 'J' : 'E';
        std::snprintf(submission.body.text, sizeof submission.body.text, "\t%c%s", lang, to_send);
        chat_accept_submission(&submission);
    }
}

extern "C" void preburst_chat_leave_game(void) {
    preburst_keyboard_in_game_set(0);
    preburst_keyboard_chat_active_set(0);
    std::lock_guard<std::mutex> lock(g_chat.mutex);
    g_chat.in_game = false;
    g_chat.composer_open = false;
    g_chat.log_expanded = false;
    g_chat.has_pending_submit = false;
    g_chat.composer_anim = 0.0f;
    g_chat.panel_anim = 0.0f;
    g_chat.closing_draft[0] = '\0';
    g_chat.closing_len = 0;
    g_chat.reset_draft();
}

extern "C" void preburst_chat_on_log_line(const char* text) {
    if (text == nullptr || text[0] == '\0')
        return;
    std::lock_guard<std::mutex> lock(g_chat.mutex);
    g_chat.push_log(text);
}

// Legacy 640x480 render_ui hook: chat now renders at full native resolution on sonarlib's HUD layer
// (preburst_chat_present), so nothing is drawn on the 480p game frame.
extern "C" void preburst_chat_render(void) {}

extern "C" void preburst_chat_present(float delta_seconds) {
    if (!sl_ui_is_initialized())
        return;
    // Pause fade timers while the settings/network overlay sheet is open so messages don't expire off-screen.
    if (sl_ui_is_visible())
        return;

    const float dt = (delta_seconds > 0.0f && delta_seconds < 0.25f) ? delta_seconds : (1.0f / 60.0f);

    bool in_game = false;
    bool composer_open = false;
    bool log_expanded = false;
    float composer_anim = 0.0f;
    float panel_anim = 0.0f;
    float blink_sec = 0.0f;
    char draft[chat_capacity + 1] = "";
    size_t draft_len = 0;
    size_t cursor = 0;
    size_t scroll_offset = 0;

    struct ShownLine {
        char text[256];
        float alpha;
    };
    ShownLine shown[expanded_visible_rows];
    size_t shown_count = 0;
    bool need_clear = false;

    {
        std::lock_guard<std::mutex> lock(g_chat.mutex);
        in_game = g_chat.in_game;
        if (!in_game) {
            need_clear = g_chat.hud_active;
            g_chat.hud_active = false;
        } else {
            // Advance per-message fade timers smoothly in real wall-clock seconds.
            for (size_t i = 0; i < g_chat.log_count; ++i) {
                const size_t slot = (g_chat.log_head + i) % log_max_lines;
                if (g_chat.log[slot].age_sec < recent_hold_sec + recent_fade_sec + 0.5f)
                    g_chat.log[slot].age_sec += dt;
            }

            composer_open = g_chat.composer_open;
            log_expanded = g_chat.log_expanded;
            if (composer_open) {
                g_chat.composer_anim = std::min(1.0f, g_chat.composer_anim + dt / 0.12f);
                g_chat.blink_sec += dt;
            } else {
                g_chat.composer_anim = std::max(0.0f, g_chat.composer_anim - dt / 0.15f);
                if (g_chat.composer_anim <= 0.005f) {
                    g_chat.closing_draft[0] = '\0';
                    g_chat.closing_len = 0;
                }
            }

            const size_t total_count = g_chat.log_count;
            const size_t visible = log_expanded ? expanded_visible_rows : recent_visible_rows;
            const size_t max_scroll = total_count > visible ? total_count - visible : 0;
            if (g_chat.scroll_offset > max_scroll)
                g_chat.scroll_offset = max_scroll;
            scroll_offset = g_chat.scroll_offset;

            const bool pinned = composer_open || log_expanded || scroll_offset > 0;
            const size_t end = total_count - scroll_offset;
            size_t begin = end > visible ? end - visible : 0;
            if (!pinned) {
                while (begin < end) {
                    const size_t slot = (g_chat.log_head + begin) % log_max_lines;
                    if (line_alpha(g_chat.log[slot].age_sec, false) > 0.005f)
                        break;
                    ++begin;
                }
            }

            float max_line_a = 0.0f;
            for (size_t i = begin; i < end && shown_count < expanded_visible_rows; ++i) {
                const size_t slot = (g_chat.log_head + i) % log_max_lines;
                const float a = line_alpha(g_chat.log[slot].age_sec, pinned);
                if (a <= 0.005f && !pinned)
                    continue;
                std::memcpy(shown[shown_count].text, g_chat.log[slot].text, sizeof shown[shown_count].text);
                shown[shown_count].alpha = a;
                max_line_a = std::max(max_line_a, a);
                ++shown_count;
            }

            // Ease panel in smoothly when messages appear, and follow max_line_a directly on natural fade-out so the
            // container and individual rows share one smooth curve without double-multiplying opacity.
            const float target_panel = shown_count > 0 ? max_line_a : 0.0f;
            if (target_panel > g_chat.panel_anim)
                g_chat.panel_anim = std::min(target_panel, g_chat.panel_anim + dt / 0.14f);
            else
                g_chat.panel_anim = std::max(target_panel, g_chat.panel_anim - dt / 0.18f);

            composer_anim = g_chat.composer_anim;
            panel_anim = g_chat.panel_anim;
            blink_sec = g_chat.blink_sec;
            if (composer_open) {
                std::memcpy(draft, g_chat.draft, g_chat.draft_len + 1);
                draft_len = g_chat.draft_len;
                cursor = g_chat.cursor;
            } else {
                std::memcpy(draft, g_chat.closing_draft, g_chat.closing_len + 1);
                draft_len = g_chat.closing_len;
                cursor = g_chat.closing_len;
            }

            if (composer_anim <= 0.005f && (shown_count == 0 || panel_anim <= 0.005f)) {
                need_clear = g_chat.hud_active;
                g_chat.hud_active = false;
                in_game = false;
            } else {
                g_chat.hud_active = true;
            }
        }
    }

    if (!in_game) {
        if (need_clear)
            (void)sl_ui_set_hud("");
        return;
    }

    static char rml[SL_UI_HUD_MAX_LEN];
    rml[0] = '\0';
    RmlBuf out{rml, sizeof rml, 0};

    out.raw("<div id=\"pso-chat\">");

    // Recent messages strip: sharp, minimal dark translucent panel scaling dynamically with resolution.
    if (shown_count > 0 && panel_anim > 0.005f) {
        const float pa = std::clamp(panel_anim, 0.0f, 1.0f);
        if (pa < 0.995f)
            out.fmt("<div class=\"pso-chat-log%s\" style=\"opacity: %.3f;\">", log_expanded ? " expanded" : "", pa);
        else
            out.fmt("<div class=\"pso-chat-log%s\">", log_expanded ? " expanded" : "");
        if (scroll_offset > 0)
            out.fmt("<div class=\"pso-chat-meta\">+%u newer (PgUp/PgDn)</div>", static_cast<unsigned>(scroll_offset));
        for (size_t i = 0; i < shown_count; ++i) {
            // Divide out container opacity so each line renders at its exact target alpha (pa * rel == shown[i].alpha).
            const float rel = pa > 0.005f ? std::clamp(shown[i].alpha / pa, 0.0f, 1.0f) : 0.0f;
            if (rel < 0.995f)
                out.fmt("<div class=\"pso-chat-row\" style=\"opacity: %.3f;\">", rel);
            else
                out.raw("<div class=\"pso-chat-row\">");
            out.escaped(shown[i].text);
            out.raw("</div>");
        }
        out.raw("</div>");
    }

    // Composer bar: crisp dark strip with 1dp cyan top line, inline caret, and 0/66 counter.
    if (composer_anim > 0.005f) {
        const float ca = smoothstep(composer_anim);
        if (ca < 0.995f)
            out.fmt("<div class=\"pso-chat-input\" style=\"opacity: %.3f;\">", ca);
        else
            out.raw("<div class=\"pso-chat-input\">");
        out.raw("<div class=\"pso-chat-text\">");
        const bool caret_on = composer_open && ((static_cast<int>(blink_sec * 2.0f) % 2) == 0);
        const size_t c = std::min(cursor, draft_len);
        if (c > 0)
            out.escaped(draft, c);
        if (caret_on)
            out.raw("<span class=\"pso-chat-caret\"></span>");
        if (c < draft_len)
            out.escaped(draft + c);
        out.raw("</div>");
        out.fmt("<span class=\"pso-chat-cnt%s\">%u/%u</span>", draft_len >= 58 ? " warn" : "",
                static_cast<unsigned>(draft_len), static_cast<unsigned>(chat_capacity));
        out.raw("</div>");
    }

    out.raw("</div>");
    (void)sl_ui_set_hud(rml);
}

#else

extern "C" int32_t preburst_chat_handle_key(uint16_t hid, uint32_t modifiers, int32_t down, int32_t cursor_menu_open,
                                            int32_t allow_space_open) {
    (void)hid;
    (void)modifiers;
    (void)down;
    (void)cursor_menu_open;
    (void)allow_space_open;
    return 0;
}
extern "C" void preburst_chat_tick(int32_t original_chat_active) {
    preburst_keyboard_in_game_set(1);
    preburst_keyboard_chat_active_set(original_chat_active);
}
extern "C" void preburst_chat_leave_game(void) {
    preburst_keyboard_in_game_set(0);
    preburst_keyboard_chat_active_set(0);
}
extern "C" void preburst_chat_on_log_line(const char* text) { (void)text; }
extern "C" void preburst_chat_render(void) {}
extern "C" void preburst_chat_present(float delta_seconds) { (void)delta_seconds; }

#endif
