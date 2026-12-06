// SPDX-License-Identifier: GPL-3.0-or-later
// pso-rewritten-style in-game keyboard chat bar & fading recent-line panel built directly on PSO's original decomp
// chat system:
// - Keeps 100% of original GameCube controller chat (Y button -> Soft Keyboard / Word Select / Symbol Chat).
// - Press Enter or '/' in gameplay to open the translucent lower-left composer bar; type with a real PC keyboard
//   (66-byte PSO capacity, Left/Right/Home/End cursor editing, Backspace/Delete, Up/Down sent-history recall).
// - Press Enter to submit straight through PSO's original chat_accept_submission -> submit_chat_text pipeline
//   (with \tE / \tJ language tag), firing original TProtocol::send_chat online, TWindowFukidasi speech balloon + sound
//   offline, TWindowMessageLog history, and quest chat sensors.
// - Mirrors every line added to PSO's chat log (local + online received + controller chats) into a 200-line scrollback
//   panel above the composer (10s hold + 1s fade, PgUp/PgDn scroll, Tab toggles expanded log).
// - Anchored SL_ANCHOR_LEFT | SL_ANCHOR_BOTTOM so it scales cleanly at any aspect ratio and sonar.video.ui_scale.
// - Inactive when headless / without RmlUi overlay so deterministic tests are untouched.
#include "preburst_seam.h"

#include <sonar/input.h>
#include <sonar/window.h>

#include "pso/render/Draw2D.h"
#include "pso/system/NinjaTypes.h"
#include "pso/ui/Language.h"
#include "pso/ui/MenuText.h"
#include "pso/ui/chat/ChatShortcuts.h"
#include "pso/ui/font/MenuFontGlyphs.h"
#include "pso/ui/window/TWindowCtrl.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace {

constexpr size_t chat_capacity = 66;        // Original TWindowChat keyboard text field capacity (200px x 2 lines)
constexpr size_t log_max_lines = 200;       // Scrollback capacity (matching pso-rewritten)
constexpr size_t history_max = 32;          // Sent message recall ring
constexpr uint32_t recent_hold_ticks = 300; // 10s at 30 Hz
constexpr uint32_t recent_fade_ticks = 30;  // 1s fade at 30 Hz
constexpr size_t recent_visible_rows = 6;
constexpr size_t expanded_visible_rows = 12;

// pso-rewritten lower-left geometry in PSO's 640x480 logical frame (anchored LEFT | BOTTOM).
constexpr float bar_x = 12.0f;
constexpr float composer_y = 442.0f;
constexpr float composer_h = 26.0f;
constexpr float panel_w = 396.0f;
constexpr float panel_gap = 6.0f;
constexpr float panel_pad = 6.0f;
constexpr float text_inset = 8.0f;
constexpr float row_h = 18.0f;

struct LogEntry {
    char text[256];
    uint32_t age;
};

struct ChatState {
    std::mutex mutex;
    bool in_game = false;
    bool composer_open = false;
    bool log_expanded = false;
    uint32_t tick = 0;

    // Composer text buffer and cursor byte index.
    char draft[chat_capacity + 1] = "";
    size_t draft_len = 0;
    size_t cursor = 0;

    // Sent message recall history (newest at (hist_head - 1)).
    char history[history_max][chat_capacity + 1] = {};
    size_t hist_count = 0;
    size_t hist_head = 0;
    int hist_browse = -1; // -1 = not browsing, 0 = newest, ...

    // Queued submission waiting for game thread / PSO submit cooldown.
    bool has_pending_submit = false;
    char pending_submit[chat_capacity + 1] = "";

    // Scrollback log ring (newest at index log_count - 1 after wrapping).
    LogEntry log[log_max_lines] = {};
    size_t log_head = 0;
    size_t log_count = 0;
    size_t scroll_offset = 0; // rows scrolled up from bottom

    void reset_draft() {
        draft[0] = '\0';
        draft_len = 0;
        cursor = 0;
        hist_browse = -1;
    }

    void set_draft(const char* src) {
        size_t len = std::strlen(src);
        if (len > chat_capacity)
            len = chat_capacity;
        std::memcpy(draft, src, len);
        draft[len] = '\0';
        draft_len = len;
        cursor = len;
    }

    void insert_char(char c) {
        if (draft_len >= chat_capacity || c < 0x20 || c > 0x7E)
            return;
        std::memmove(draft + cursor + 1, draft + cursor, draft_len - cursor + 1);
        draft[cursor] = c;
        ++draft_len;
        ++cursor;
        hist_browse = -1;
    }

    void backspace() {
        if (cursor == 0)
            return;
        std::memmove(draft + cursor - 1, draft + cursor, draft_len - cursor + 1);
        --draft_len;
        --cursor;
        hist_browse = -1;
    }

    void del_char() {
        if (cursor >= draft_len)
            return;
        std::memmove(draft + cursor, draft + cursor + 1, draft_len - cursor);
        --draft_len;
        hist_browse = -1;
    }

    void push_history(const char* text) {
        if (text[0] == '\0')
            return;
        if (hist_count > 0) {
            const size_t last = (hist_head + history_max - 1) % history_max;
            if (std::strcmp(history[last], text) == 0)
                return;
        }
        std::snprintf(history[hist_head], sizeof history[0], "%s", text);
        hist_head = (hist_head + 1) % history_max;
        if (hist_count < history_max)
            ++hist_count;
    }

    void push_log(const char* raw) {
        if (raw == nullptr || raw[0] == '\0')
            return;
        // Strip PSO's internal \tE / \tJ language tags anywhere in the formatted line (e.g. "Name > \tEHello").
        char clean[256];
        size_t out = 0;
        for (size_t i = 0; raw[i] != '\0' && out + 1 < sizeof clean; ++i) {
            if (raw[i] == '\t' && raw[i + 1] != '\0') {
                ++i;
                continue;
            }
            if ((unsigned char)raw[i] >= 0x20u)
                clean[out++] = raw[i];
        }
        clean[out] = '\0';
        if (out == 0)
            return;
        const size_t slot = (log_head + log_count) % log_max_lines;
        if (log_count == log_max_lines)
            log_head = (log_head + 1) % log_max_lines;
        else
            ++log_count;
        std::memcpy(log[slot].text, clean, out + 1);
        log[slot].age = 0;
    }
};

ChatState g_chat;

char hid_to_ascii(uint16_t hid, bool shift) {
    if (hid >= SL_INPUT_KEY_A && hid <= SL_INPUT_KEY_Z)
        return static_cast<char>((shift ? 'A' : 'a') + (hid - SL_INPUT_KEY_A));
    if (hid >= SL_INPUT_KEY_1 && hid <= SL_INPUT_KEY_9) {
        static const char shifted[] = "!@#$%^&*(";
        return shift ? shifted[hid - SL_INPUT_KEY_1] : static_cast<char>('1' + (hid - SL_INPUT_KEY_1));
    }
    if (hid == SL_INPUT_KEY_0)
        return shift ? ')' : '0';
    if (hid >= SL_INPUT_KEY_KP_1 && hid <= SL_INPUT_KEY_KP_9)
        return static_cast<char>('1' + (hid - SL_INPUT_KEY_KP_1));
    switch (hid) {
    case SL_INPUT_KEY_KP_0: return '0';
    case SL_INPUT_KEY_KP_PERIOD: return '.';
    case SL_INPUT_KEY_KP_DIVIDE: return '/';
    case SL_INPUT_KEY_KP_MULTIPLY: return '*';
    case SL_INPUT_KEY_KP_MINUS: return '-';
    case SL_INPUT_KEY_KP_PLUS: return '+';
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
    default: return 0;
    }
}

float line_alpha(uint32_t age, bool pinned) {
    if (pinned)
        return 1.0f;
    if (age >= recent_hold_ticks + recent_fade_ticks)
        return 0.0f;
    if (age > recent_hold_ticks)
        return static_cast<float>(recent_hold_ticks + recent_fade_ticks - age) / static_cast<float>(recent_fade_ticks);
    return 1.0f;
}

uint32_t rgba_u32(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | (uint32_t)a;
}

uint32_t argb_u32(uint8_t a, uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void draw_rect(float x, float y, float w, float h, uint32_t rgba) {
    NJS_POINT2 pos[4] = {{x, y}, {x, y + h}, {x + w, y + h}, {x + w, y}};
    NJS_COLOR col[4];
    for (int i = 0; i < 4; ++i)
        col[i].color = rgba;
    NJS_POINT2COL poly{};
    poly.p = pos;
    poly.col = col;
    poly.tex = NULL;
    poly.num = 4;
    draw_polygon_2d(&poly, 4, 6, -2.0f);
}

struct WrappedRow {
    char text[128];
    uint32_t age;
};

// Word-wraps `src` to `max_w` pixels using PSO's bitmap font width, appending to rows[0..max_rows).
void wrap_into_rows(const char* src, uint32_t age, float max_w, WrappedRow* rows, size_t& count, size_t max_rows) {
    char line[128] = "";
    size_t line_len = 0;
    const char* p = src;
    while (*p != '\0' && count < max_rows) {
        // Extract next space-delimited token (preserving leading spaces if any).
        char word[128];
        size_t wlen = 0;
        while (*p == ' ')
            ++p;
        while (*p != '\0' && *p != ' ' && wlen + 1 < sizeof word)
            word[wlen++] = *p++;
        word[wlen] = '\0';
        if (wlen == 0)
            break;

        char cand[128];
        if (line_len == 0)
            std::snprintf(cand, sizeof cand, "%s", word);
        else
            std::snprintf(cand, sizeof cand, "%s %s", line, word);
        if (static_cast<float>(calc_text_width(cand)) <= max_w) {
            std::snprintf(line, sizeof line, "%s", cand);
            line_len = std::strlen(line);
        } else {
            if (line_len > 0 && count < max_rows) {
                std::snprintf(rows[count].text, sizeof rows[count].text, "%s", line);
                rows[count].age = age;
                ++count;
            }
            // If a single word exceeds max_w, split by characters.
            size_t off = 0;
            while (off < wlen && count < max_rows) {
                size_t take = wlen - off;
                char piece[128];
                while (take > 1) {
                    std::memcpy(piece, word + off, take);
                    piece[take] = '\0';
                    if (static_cast<float>(calc_text_width(piece)) <= max_w)
                        break;
                    --take;
                }
                std::memcpy(piece, word + off, take);
                piece[take] = '\0';
                off += take;
                if (off < wlen) {
                    std::snprintf(rows[count].text, sizeof rows[count].text, "%s", piece);
                    rows[count].age = age;
                    ++count;
                } else {
                    std::snprintf(line, sizeof line, "%s", piece);
                    line_len = std::strlen(line);
                }
            }
        }
    }
    if (line_len > 0 && count < max_rows) {
        std::snprintf(rows[count].text, sizeof rows[count].text, "%s", line);
        rows[count].age = age;
        ++count;
    }
}

} // namespace

extern "C" int32_t preburst_chat_handle_key(uint16_t hid, uint32_t modifiers, int32_t down) {
    if (preburst_ui_available() == 0)
        return 0;

    std::lock_guard<std::mutex> lock(g_chat.mutex);
    if (!g_chat.in_game)
        return 0;

    // When closed, listen for Enter or '/' to open composer, PgUp/PgDn to scroll log, and Tab to toggle expanded log.
    if (!g_chat.composer_open) {
        if (!down)
            return 0;
        if (hid == SL_INPUT_KEY_RETURN && !(modifiers & (SL_WINDOW_MOD_ALT | SL_WINDOW_MOD_CTRL))) {
            g_chat.composer_open = true;
            g_chat.reset_draft();
            return 1;
        }
        if (hid == SL_INPUT_KEY_SLASH &&
            !(modifiers & (SL_WINDOW_MOD_ALT | SL_WINDOW_MOD_CTRL | SL_WINDOW_MOD_SHIFT))) {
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
        if (hid == SL_INPUT_KEY_TAB && !(modifiers & SL_WINDOW_MOD_ALT)) {
            g_chat.log_expanded = !g_chat.log_expanded;
            if (!g_chat.log_expanded)
                g_chat.scroll_offset = 0;
            return 1;
        }
        return 0;
    }

    // Composer is open: consume all keyboard presses so WASD/Space/Shift/E/Q/R never leak to gameplay.
    if (!down)
        return 0;

    switch (hid) {
    case SL_INPUT_KEY_ESCAPE:
        g_chat.composer_open = false;
        g_chat.reset_draft();
        return 1;
    case SL_INPUT_KEY_RETURN:
    case SL_INPUT_KEY_KP_ENTER:
        if (g_chat.draft_len > 0) {
            std::memcpy(g_chat.pending_submit, g_chat.draft, g_chat.draft_len + 1);
            g_chat.has_pending_submit = true;
            g_chat.push_history(g_chat.draft);
            g_chat.scroll_offset = 0;
        }
        g_chat.composer_open = false;
        g_chat.reset_draft();
        return 1;
    case SL_INPUT_KEY_BACKSPACE: g_chat.backspace(); return 1;
    case SL_INPUT_KEY_DELETE: g_chat.del_char(); return 1;
    case SL_INPUT_KEY_LEFT:
        if (g_chat.cursor > 0)
            --g_chat.cursor;
        return 1;
    case SL_INPUT_KEY_RIGHT:
        if (g_chat.cursor < g_chat.draft_len)
            ++g_chat.cursor;
        return 1;
    case SL_INPUT_KEY_HOME: g_chat.cursor = 0; return 1;
    case SL_INPUT_KEY_END: g_chat.cursor = g_chat.draft_len; return 1;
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
        if ((modifiers & (SL_WINDOW_MOD_CTRL | SL_WINDOW_MOD_ALT)) == 0) {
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
        ++g_chat.tick;
        for (size_t i = 0; i < g_chat.log_count; ++i) {
            const size_t slot = (g_chat.log_head + i) % log_max_lines;
            if (g_chat.log[slot].age < recent_hold_ticks + recent_fade_ticks)
                ++g_chat.log[slot].age;
        }
        if (original_chat_active != 0 && g_chat.composer_open) {
            g_chat.composer_open = false;
            g_chat.reset_draft();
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
    g_chat.reset_draft();
}

extern "C" void preburst_chat_on_log_line(const char* text) {
    if (text == nullptr || text[0] == '\0')
        return;
    std::lock_guard<std::mutex> lock(g_chat.mutex);
    g_chat.push_log(text);
}

extern "C" void preburst_chat_render(void) {
    if (preburst_ui_available() == 0)
        return;

    bool composer_open = false;
    bool log_expanded = false;
    uint32_t tick = 0;
    char draft[chat_capacity + 1] = "";
    size_t draft_len = 0;
    size_t cursor = 0;
    size_t scroll_offset = 0;
    static WrappedRow rows[256];
    size_t total_rows = 0;

    {
        std::lock_guard<std::mutex> lock(g_chat.mutex);
        if (!g_chat.in_game)
            return;
        composer_open = g_chat.composer_open;
        log_expanded = g_chat.log_expanded;
        tick = g_chat.tick;
        std::memcpy(draft, g_chat.draft, g_chat.draft_len + 1);
        draft_len = g_chat.draft_len;
        cursor = g_chat.cursor;
        scroll_offset = g_chat.scroll_offset;

        // Wrap only the newest 48 entries (more than enough to fill any scrollback view).
        const size_t start = g_chat.log_count > 48 ? g_chat.log_count - 48 : 0;
        for (size_t i = start; i < g_chat.log_count && total_rows < 256; ++i) {
            const size_t slot = (g_chat.log_head + i) % log_max_lines;
            wrap_into_rows(g_chat.log[slot].text, g_chat.log[slot].age, panel_w - 2.0f * text_inset - 8.0f, rows,
                           total_rows, 256);
        }
        const size_t vis = log_expanded ? expanded_visible_rows : recent_visible_rows;
        const size_t max_scroll = total_rows > vis ? total_rows - vis : 0;
        if (scroll_offset > max_scroll) {
            scroll_offset = max_scroll;
            g_chat.scroll_offset = max_scroll;
        }
    }

    const bool pinned = composer_open || log_expanded || scroll_offset > 0;
    const size_t visible = log_expanded ? expanded_visible_rows : recent_visible_rows;
    const size_t end = total_rows - scroll_offset;
    size_t begin = end > visible ? end - visible : 0;
    if (!pinned) {
        while (begin < end && line_alpha(rows[begin].age, false) <= 0.0f)
            ++begin;
    }

    if (!composer_open && begin >= end)
        return;

    // Anchor bottom-left so the chat bar stays cleanly in the lower-left corner on any aspect ratio and UI scale.
    preburst_draw_anchor(PREBURST_ANCHOR_LEFT | PREBURST_ANCHOR_BOTTOM);

    if (begin < end) {
        float max_a = 0.0f;
        for (size_t i = begin; i < end; ++i)
            max_a = std::max(max_a, line_alpha(rows[i].age, pinned));
        const float panel_h = static_cast<float>(end - begin) * row_h + 2.0f * panel_pad;
        const float panel_y = composer_y - panel_gap - panel_h;
        draw_rect(bar_x, panel_y, panel_w, panel_h, rgba_u32(0, 0, 0, static_cast<uint8_t>(153.0f * max_a)));
        draw_rect(bar_x, panel_y, panel_w, 1.0f, rgba_u32(77, 179, 230, static_cast<uint8_t>(90.0f * max_a)));
        float y = panel_y + panel_pad;
        for (size_t i = begin; i < end; ++i) {
            const float a = line_alpha(rows[i].age, pinned);
            const uint8_t alpha_byte = static_cast<uint8_t>(std::clamp(a * 255.0f, 0.0f, 255.0f));
            draw_menu_text(bar_x + text_inset, y, rows[i].text, argb_u32(alpha_byte, 245, 248, 255));
            y += row_h;
        }
        // Subtle cyan scrollbar thumb on the right edge when pinned and scrollable.
        if (pinned && total_rows > visible) {
            const float track_h = panel_h - 8.0f;
            const float thumb_h =
                std::max(12.0f, track_h * static_cast<float>(visible) / static_cast<float>(total_rows));
            const float frac = static_cast<float>(begin) / static_cast<float>(total_rows - visible);
            const float thumb_y = panel_y + 4.0f + frac * (track_h - thumb_h);
            draw_rect(bar_x + panel_w - 5.0f, panel_y + 4.0f, 2.0f, track_h, rgba_u32(255, 255, 255, 36));
            draw_rect(bar_x + panel_w - 5.0f, thumb_y, 2.0f, thumb_h, rgba_u32(77, 179, 230, 190));
        }
    }

    if (composer_open) {
        draw_rect(bar_x, composer_y, panel_w, composer_h, rgba_u32(0, 0, 0, 191));
        draw_rect(bar_x, composer_y, panel_w, 1.0f, rgba_u32(77, 179, 230, 204));
        draw_menu_text(bar_x + text_inset, composer_y + 5.0f, draft, argb_u32(255, 255, 255, 255));

        // Blinking underscore cursor at the current byte position (toggles every 15 ticks).
        if ((tick / 15u) % 2u == 0u) {
            char prefix[chat_capacity + 1];
            const size_t c = std::min(cursor, draft_len);
            std::memcpy(prefix, draft, c);
            prefix[c] = '\0';
            const float cx = bar_x + text_inset + static_cast<float>(calc_text_width(prefix));
            draw_rect(cx, composer_y + 19.0f, 7.0f, 2.0f, rgba_u32(77, 179, 230, 240));
        }

        char counter[16];
        std::snprintf(counter, sizeof counter, "%u/%u", static_cast<unsigned>(draft_len),
                      static_cast<unsigned>(chat_capacity));
        const float cw = static_cast<float>(calc_text_width(counter));
        draw_menu_text(bar_x + panel_w - 8.0f - cw, composer_y + 5.0f, counter, argb_u32(220, 178, 204, 230));
    }

    preburst_draw_anchor(0);
}
