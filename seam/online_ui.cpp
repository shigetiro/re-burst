// SPDX-License-Identifier: GPL-3.0-or-later
// PSO-themed RmlUi Network & Hunter's License interface (mouse + real keyboard + copy/paste + controller with OSK),
// PSO Episode I & II cobalt/cyan overlay theme & RCSS (including the dynamically scaled native #port-hud chat bar),
// and the thread-safe bridge allowing the game thread to open sonarlib's settings overlay or compact Online sheet.
#include "preburst_seam.h"

#if defined(SONAR_WITH_UI)

#include <sonar/log.h>
#include <sonar/ui.h>

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr uint32_t max_entries = 16;

// Main-thread pending request from the game thread.
enum OpenKind : int32_t {
    OPEN_NONE = 0,
    OPEN_FULL_SETTINGS = 1,
    OPEN_ONLINE_CONNECT = 2,
    OPEN_ONLINE_MANAGE = 3,
    OPEN_PLAYERS = 4,
};

// Focused sub-views so the Online modal stays minimal, scannable, and effortless on mouse, keyboard, and controller.
enum OnlineView : uint8_t {
    VIEW_LIST = 0,    // Select/highlight a server preset, connect, or jump to Edit / Add / Hunter's License
    VIEW_EDIT = 1,    // Add or Edit a single server preset
    VIEW_LICENSE = 2, // View / edit / copy / paste / generate Hunter's License credentials
};

std::atomic<int32_t> g_open_request{OPEN_NONE};
std::atomic<int32_t> g_ui_available{0};
std::atomic<int32_t> g_ui_visible{0};
// Connect modal outcome read by TAdServerListGC: 0 = waiting/open, 1 = connect chosen, -1 = cancelled/closed.
std::atomic<int32_t> g_connect_outcome{0};

sl_ui_page g_online_page{};

// PSO Episode I & II cobalt/cyan styling for the compact Network modal and the dynamically scaled native #port-hud
// chat bar. Explicit height on #sheet.compact guarantees RmlUi flex layout never collapses the scrollable body.
constexpr const char* pso_port_rcss = R"RCSS(
#sheet.compact {
    width: 74%;
    min-width: 540dp;
    max-width: 780dp;
    height: 78%;
    min-height: 480dp;
    max-height: 740dp;
    border: 1dp #5cd8ff6b;
    border-top: 2dp #5cd8ffd9;
    box-shadow: #000000a6 0 24dp 68dp, #4fd6ff24 0 0 28dp, #9be8ff2e 0 1dp 0 0 inset;
}
#sheet.compact #page {
    padding: 20dp 26dp 16dp;
}
#sheet.compact #page-title {
    font-size: 22dp;
    letter-spacing: 0.4dp;
    color: #f0f9ff;
}
#sheet.compact #page-lede {
    font-size: 13dp;
    color: #8ec0e4;
    margin-top: 3dp;
}
#sheet.compact #foot {
    padding: 11dp 26dp 13dp;
    border-top: 1dp #5cd4ff33;
}
#sheet.compact .section {
    margin-top: 15dp;
}
#sheet.compact .row {
    min-height: 45dp;
    padding: 9dp 14dp;
    cursor: pointer;
}
#sheet.compact .row.focus {
    background-color: #4fd6ff24;
}
#sheet.compact input.field {
    width: 280dp;
    font-family: "JetBrains Mono";
    font-size: 13dp;
    border-radius: 6dp;
}
#sheet.compact .btn.small {
    padding: 4dp 11dp;
    font-size: 12dp;
    border-radius: 6dp;
    border-color: #5cd8ff55;
    background-color: #4fd6ff1a;
    color: #dff6ff;
}
#sheet.compact .row.focus .btn.small {
    background-color: var(--accent);
    color: var(--accent-ink);
    border-color: transparent;
    font-weight: 600;
}
.plain #sheet.compact {
    background-color: #061224d8;
    box-shadow: none;
    border-color: #5cd8ff66;
}
.plain #osk {
    background-color: #061224f0;
}

/* Highlighted/selected server preset row (persists cleanly while mouse/focus moves to Edit/License/Connect). */
.pso-sel .row {
    background-color: #4fd6ff1c;
    border-left: 3dp var(--accent);
    padding-left: 11dp;
}
.pso-sel .row:hover,
.pso-sel .row.focus {
    background-color: #4fd6ff2e;
}
.pso-sel .row .name {
    color: #ffffff;
    font-weight: 600;
}
.pso-sel .row .btn.small {
    background-color: #4fd6ff33;
    border-color: var(--accent);
    color: #ffffff;
    font-weight: 600;
}

/* Primary action rows (Connect, Save, initial Add Server). */
.pso-cta .row {
    background-color: #4fd6ff22;
    border-left: 3dp var(--accent);
    padding-left: 11dp;
}
.pso-cta .row:hover,
.pso-cta .row.focus {
    background-color: #4fd6ff38;
}
.pso-cta .row .name {
    color: #ffffff;
    font-weight: 600;
}
.pso-cta .row .btn.small {
    background-color: var(--accent);
    color: var(--accent-ink);
    border-color: transparent;
    font-weight: 700;
}

/* Destructive action row (Delete Server and armed Confirm Delete). */
.pso-danger .row .name {
    color: #ffb3ba;
}
.pso-danger .row .btn.small {
    border-color: #f2707a66;
    background-color: #f2707a1f;
    color: #ffdce0;
}
.pso-danger .row.focus .btn.small,
.pso-danger.armed .row .btn.small {
    background-color: var(--bad);
    color: #1c0508;
    border-color: transparent;
    font-weight: 700;
}
.pso-danger.armed .row {
    background-color: #f2707a24;
    border-left: 3dp var(--bad);
    padding-left: 11dp;
}

.pso-summary {
    display: flex;
    flex-direction: row;
    flex-wrap: wrap;
    justify-content: space-between;
    align-items: center;
    gap: 10dp;
    padding: 9dp 14dp;
    margin-top: 10dp;
    border-radius: var(--radius-box);
    background-color: #04102299;
    border: 1dp #5cd8ff40;
    border-left: 3dp var(--accent);
    font-size: 12dp;
    color: var(--fg-2);
}
.pso-summary b {
    color: var(--fg);
    font-family: "JetBrains Mono";
    font-weight: 600;
}
.pso-banner {
    display: block;
    padding: 9dp 13dp;
    margin-top: 10dp;
    border-radius: 7dp;
    background-color: #4fd6ff1c;
    border: 1dp #4fd6ff59;
    border-left: 3dp #4fd6ff;
    color: #e6f8ff;
    font-size: 13dp;
}
.pso-banner.err {
    background-color: #f2707a1f;
    border-color: #f2707a66;
    border-left: 3dp #f2707a;
    color: #ffdce0;
}
.pso-note {
    display: block;
    padding: 9dp 14dp;
    font-size: 12dp;
    color: var(--fg-2);
}

/* ---- Native high-resolution in-game Chat Bar (#port-hud) ---- */
/* Scales dynamically with window width while staying readable at 4:3 through 4K / ultrawide. */
#pso-chat {
    position: absolute;
    left: 16dp;
    bottom: 14dp;
    width: 42%;
    min-width: 240dp;
    max-width: 780dp;
    display: flex;
    flex-direction: column;
    justify-content: flex-end;
}
.pso-chat-log {
    display: flex;
    flex-direction: column;
    padding: 7dp 11dp;
    background-color: #030a14a6;
    border-top: 1dp #4fd6ff7a;
    backdrop-filter: blur(10dp);
    box-shadow: #00000059 0 6dp 18dp;
}
.pso-chat-log.expanded {
    background-color: #030a14c4;
    border-top: 1dp #4fd6ffb3;
}
.pso-chat-meta {
    display: block;
    font-family: "JetBrains Mono";
    font-size: 11dp;
    color: #8cb8d4;
    padding-bottom: 4dp;
    margin-bottom: 4dp;
    border-bottom: 1dp #4fd6ff33;
}
.pso-chat-row {
    display: block;
    font-family: "JetBrains Mono";
    font-size: 13dp;
    line-height: 1.42;
    color: #f4f7fa;
    white-space: pre-wrap;
}
.pso-chat-input {
    display: flex;
    flex-direction: row;
    align-items: center;
    gap: 10dp;
    margin-top: 6dp;
    padding: 7dp 11dp;
    min-height: 28dp;
    background-color: #030a14c8;
    border-top: 1dp #4fd6ffe0;
    backdrop-filter: blur(12dp);
    box-shadow: #00000066 0 6dp 20dp;
}
.pso-chat-text {
    flex: 1 1 0;
    min-width: 0;
    font-family: "JetBrains Mono";
    font-size: 13dp;
    line-height: 1.3;
    color: #ffffff;
    white-space: nowrap;
    overflow: hidden;
}
.pso-chat-caret {
    display: inline-block;
    width: 6dp;
    height: 2dp;
    vertical-align: baseline;
    background-color: #4fd6fff0;
    margin-left: 1dp;
}
.pso-chat-cnt {
    flex: 0 0 auto;
    font-family: "JetBrains Mono";
    font-size: 12dp;
    color: #b2cce6;
}
.pso-chat-cnt.warn {
    color: #f2b860;
}
.plain .pso-chat-log {
    backdrop-filter: none;
    box-shadow: none;
    background-color: #000000b3;
}
.plain .pso-chat-log.expanded {
    background-color: #000000cc;
}
.plain .pso-chat-input {
    backdrop-filter: none;
    box-shadow: none;
    background-color: #000000d9;
}
)RCSS";

struct OnlineUiState {
    bool initialized = false;
    bool connect_mode = false;
    OnlineView view = VIEW_LIST;
    bool editing_existing = false;
    bool confirm_delete = false;
    bool hide_credentials = false;

    char editing_old_name[65] = "";
    char selected_server[65] = "";

    // Server Add/Edit form fields.
    char form_name[65] = "";
    char form_host[256] = "";
    char form_port[16] = "9103";
    uint8_t form_license_mode = PREBURST_LICENSE_MADE;

    // Hunter's License form fields: Serial is ALWAYS displayed & edited as 10-digit decimal.
    uint32_t lic_seat = 0; // 0..3 -> P1..P4
    bool lic_new_profile = false;
    bool confirm_prof_delete = false;
    char lic_prof_name[33] = "";
    char lic_prof_old[33] = "";
    char lic_serial_dec[16] = "";
    char lic_access[16] = "";
    char lic_password[16] = "";

    char status_msg[192] = "";
    bool status_is_error = false;
};

OnlineUiState g_ui;

void copy_str(char* dst, size_t cap, const char* src) {
    if (cap == 0)
        return;
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    std::snprintf(dst, cap, "%s", src);
}

void trim_copy(char* dst, size_t cap, const char* src) {
    if (cap == 0)
        return;
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    while (*src != '\0' && std::isspace(static_cast<unsigned char>(*src)))
        ++src;
    size_t len = std::strlen(src);
    while (len > 0 && std::isspace(static_cast<unsigned char>(src[len - 1])))
        --len;
    if (len >= cap)
        len = cap - 1;
    std::memcpy(dst, src, len);
    dst[len] = '\0';
}

void set_status(const char* msg, bool err = false) {
    copy_str(g_ui.status_msg, sizeof g_ui.status_msg, msg);
    g_ui.status_is_error = err;
}

const char* mode_pill(uint8_t mode) {
    if (mode == PREBURST_LICENSE_SAVE)
        return "Memory Card";
    if (mode == PREBURST_LICENSE_FIXED)
        return "Manual (Fixed)";
    return "Server File";
}

uint8_t next_license_mode(uint8_t mode) {
    if (mode == PREBURST_LICENSE_MADE)
        return PREBURST_LICENSE_FIXED;
    if (mode == PREBURST_LICENSE_FIXED)
        return PREBURST_LICENSE_SAVE;
    return PREBURST_LICENSE_MADE;
}

uint8_t selected_server_license_mode() {
    preburst_online_entry entries[max_entries];
    const uint32_t count = preburst_online_list(entries, max_entries, nullptr);
    for (uint32_t i = 0; i < count; ++i)
        if (std::strcmp(entries[i].name, g_ui.selected_server) == 0)
            return entries[i].license_mode;
    return PREBURST_LICENSE_MADE;
}

bool parse_port_u16(const char* text, uint16_t* out) {
    if (text == nullptr || text[0] == '\0') {
        *out = 9103;
        return true;
    }
    char* end = nullptr;
    const unsigned long v = std::strtoul(text, &end, 10);
    if (end == text || *end != '\0' || v == 0 || v > 65535)
        return false;
    *out = static_cast<uint16_t>(v);
    return true;
}

// Splits a pasted or typed "host" or "host:port" (optionally with a scheme prefix) into host and port fields.
bool apply_host_or_address(const char* raw, bool update_port) {
    char clean[300];
    trim_copy(clean, sizeof clean, raw);
    char* p = clean;
    if (std::strncmp(p, "http://", 7) == 0)
        p += 7;
    else if (std::strncmp(p, "https://", 8) == 0)
        p += 8;
    if (char* slash = std::strchr(p, '/'))
        *slash = '\0';

    char* colon = std::strrchr(p, ':');
    if (colon != nullptr && colon[1] != '\0') {
        uint16_t port = 9103;
        if (parse_port_u16(colon + 1, &port)) {
            *colon = '\0';
            copy_str(g_ui.form_host, sizeof g_ui.form_host, p);
            if (update_port)
                std::snprintf(g_ui.form_port, sizeof g_ui.form_port, "%u", (unsigned)port);
            return g_ui.form_host[0] != '\0';
        }
    }
    copy_str(g_ui.form_host, sizeof g_ui.form_host, p);
    return g_ui.form_host[0] != '\0';
}

bool is_alnum_ascii(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

bool strip_access_key(const char* in, char out[13]) {
    size_t len = 0;
    for (const char* p = in; *p != '\0'; ++p) {
        if (*p == ' ' || *p == '\t' || *p == '-')
            continue;
        if (len >= 12 || !is_alnum_ascii(*p))
            return false;
        out[len++] = *p;
    }
    out[len] = '\0';
    return len == 12;
}

bool valid_password(const char* in) {
    const size_t len = std::strlen(in);
    if (len == 0 || len > 8)
        return false;
    for (size_t i = 0; i < len; ++i)
        if (!is_alnum_ascii(in[i]))
            return false;
    return true;
}

void load_profile_into_form(const preburst_license_profile& p) {
    g_ui.lic_new_profile = false;
    g_ui.confirm_prof_delete = false;
    copy_str(g_ui.lic_prof_name, sizeof g_ui.lic_prof_name, p.name);
    copy_str(g_ui.lic_prof_old, sizeof g_ui.lic_prof_old, p.name);
    char dec[11] = "";
    preburst_online_serial_to_decimal(p.license.serial, dec);
    copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, dec[0] ? dec : p.license.serial);
    copy_str(g_ui.lic_access, sizeof g_ui.lic_access, p.license.access_key);
    copy_str(g_ui.lic_password, sizeof g_ui.lic_password, p.license.password);
}

void load_license_into_form(const char* server_name, uint32_t seat = 0) {
    if (seat >= 4)
        seat = 0;
    g_ui.lic_new_profile = false;
    g_ui.confirm_prof_delete = false;
    g_ui.lic_prof_name[0] = '\0';
    g_ui.lic_prof_old[0] = '\0';
    preburst_license lic{};
    bool found = false;
    const uint8_t mode = selected_server_license_mode();
    if (mode == PREBURST_LICENSE_SAVE) {
        if (preburst_memcard_get_seat_license(seat, &lic) != 0)
            found = true;
    } else if (server_name != nullptr && server_name[0] != '\0') {
        preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES]{};
        int32_t seat_profs[4] = {-1, -1, -1, -1};
        const uint32_t pcount =
            preburst_online_list_profiles(server_name, profs, PREBURST_MAX_LICENSE_PROFILES, seat_profs);
        if (seat_profs[seat] >= 0 && static_cast<uint32_t>(seat_profs[seat]) < pcount) {
            load_profile_into_form(profs[seat_profs[seat]]);
            std::memset(profs, 0, sizeof profs);
            return;
        }
        std::memset(profs, 0, sizeof profs);
    } else if (seat == 0 && preburst_memcard_get_seat_license(0, &lic) != 0) {
        found = true;
    }

    if (found) {
        char dec[11] = "";
        preburst_online_serial_to_decimal(lic.serial, dec);
        copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, dec[0] ? dec : lic.serial);
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, lic.access_key);
        copy_str(g_ui.lic_password, sizeof g_ui.lic_password, lic.password);
    } else {
        g_ui.lic_serial_dec[0] = '\0';
        g_ui.lic_access[0] = '\0';
        g_ui.lic_password[0] = '\0';
    }
    std::memset(&lic, 0, sizeof lic);
}

void populate_edit_form(const preburst_online_entry& e, bool editing) {
    g_ui.editing_existing = editing;
    g_ui.confirm_delete = false;
    copy_str(g_ui.editing_old_name, sizeof g_ui.editing_old_name, editing ? e.name : "");
    copy_str(g_ui.form_name, sizeof g_ui.form_name, e.name);
    copy_str(g_ui.form_host, sizeof g_ui.form_host, e.host);
    std::snprintf(g_ui.form_port, sizeof g_ui.form_port, "%u", (unsigned)(e.port ? e.port : 9103));
    if (e.license_mode == PREBURST_LICENSE_SAVE || e.license_mode == PREBURST_LICENSE_FIXED)
        g_ui.form_license_mode = e.license_mode;
    else
        g_ui.form_license_mode = PREBURST_LICENSE_MADE;
}

void sync_selection() {
    preburst_online_entry entries[max_entries];
    int32_t chosen = -1;
    const uint32_t count = preburst_online_list(entries, max_entries, &chosen);
    if (chosen >= 0 && (uint32_t)chosen < count) {
        copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[chosen].name);
        load_license_into_form(entries[chosen].name, g_ui.lic_seat);
    } else if (count > 0) {
        copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[0].name);
        load_license_into_form(entries[0].name, g_ui.lic_seat);
    } else {
        g_ui.selected_server[0] = '\0';
        load_license_into_form(nullptr, g_ui.lic_seat);
    }
}

void format_serial_text(char* out, size_t cap, const char* serial_hex_or_dec) {
    if (serial_hex_or_dec == nullptr || serial_hex_or_dec[0] == '\0') {
        copy_str(out, cap, "");
        return;
    }
    char dec[11] = "";
    preburst_online_serial_to_decimal(serial_hex_or_dec, dec);
    const char* show = dec[0] ? dec : serial_hex_or_dec;
    if (g_ui.hide_credentials) {
        const size_t len = std::strlen(show);
        if (len >= 4)
            std::snprintf(out, cap, "******%s", show + len - 4);
        else
            copy_str(out, cap, "**********");
        return;
    }
    copy_str(out, cap, show);
}

void format_serial_summary(char* out, size_t cap, uint8_t license_mode) {
    if (g_ui.lic_serial_dec[0] == '\0') {
        if (license_mode == PREBURST_LICENSE_SAVE)
            copy_str(out, cap, "Memory Card");
        else if (license_mode == PREBURST_LICENSE_FIXED)
            copy_str(out, cap, "Not set");
        else
            copy_str(out, cap, "Auto on connect");
        return;
    }
    format_serial_text(out, cap, g_ui.lic_serial_dec);
}

void write_banner(sl_ui_writer* w) {
    if (g_ui.status_msg[0] == '\0')
        return;
    sl_ui_write_leaf(w, "div", nullptr, g_ui.status_is_error ? "pso-banner err" : "pso-banner");
    sl_ui_write_text(w, g_ui.status_msg);
}

void write_list_view(sl_ui_writer* w) {
    preburst_online_entry entries[max_entries];
    int32_t chosen = -1;
    const uint32_t count = preburst_online_list(entries, max_entries, &chosen);

    // Resolve the currently highlighted preset index (preferring g_ui.selected_server, else chosen, else 0).
    int32_t sel_idx = -1;
    for (uint32_t i = 0; i < count; ++i) {
        if (g_ui.selected_server[0] != '\0' && std::strcmp(entries[i].name, g_ui.selected_server) == 0) {
            sel_idx = static_cast<int32_t>(i);
            break;
        }
    }
    if (sel_idx < 0 && chosen >= 0 && static_cast<uint32_t>(chosen) < count)
        sel_idx = chosen;
    if (sel_idx < 0 && count > 0)
        sel_idx = 0;
    if (sel_idx >= 0 && std::strcmp(g_ui.selected_server, entries[sel_idx].name) != 0) {
        copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[sel_idx].name);
        load_license_into_form(entries[sel_idx].name);
    }

    const uint8_t sel_mode = sel_idx >= 0 ? entries[sel_idx].license_mode : PREBURST_LICENSE_MADE;
    const uint32_t party = preburst_online_party_size();
    const bool server_profiles = (sel_idx >= 0 && sel_mode != PREBURST_LICENSE_SAVE);
    preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES]{};
    int32_t seat_profs[4] = {-1, -1, -1, -1};
    const uint32_t pcount = server_profiles ? preburst_online_list_profiles(entries[sel_idx].name, profs,
                                                                            PREBURST_MAX_LICENSE_PROFILES, seat_profs)
                                            : 0;

    char license_summary[144] = "";
    char lic_pill[48] = "";
    if (sel_mode == PREBURST_LICENSE_SAVE) {
        if (party > 1) {
            size_t pos = 0;
            for (uint32_t s = 0; s < party && s < 4; ++s) {
                preburst_license card{};
                const bool has = preburst_memcard_get_seat_license(s, &card) != 0;
                const char slot_ch = preburst_memcard_seat_slot(s) == 1 ? 'B' : 'A';
                const int n = std::snprintf(license_summary + pos, sizeof license_summary - pos, "%sP%u: Slot %c%s",
                                            s == 0 ? "" : " · ", (unsigned)(s + 1), slot_ch, has ? "" : " (unset)");
                if (n > 0 && pos + static_cast<size_t>(n) < sizeof license_summary)
                    pos += static_cast<size_t>(n);
            }
            copy_str(lic_pill, sizeof lic_pill, "Memory Card");
        } else {
            preburst_license card{};
            const char slot_ch = preburst_memcard_seat_slot(0) == 1 ? 'B' : 'A';
            if (preburst_memcard_get_seat_license(0, &card) != 0) {
                char ser[32];
                format_serial_text(ser, sizeof ser, card.serial);
                std::snprintf(license_summary, sizeof license_summary, "Slot %c (%s)", slot_ch, ser);
                copy_str(lic_pill, sizeof lic_pill, ser);
            } else {
                std::snprintf(license_summary, sizeof license_summary, "Memory Card (Slot %c)", slot_ch);
                copy_str(lic_pill, sizeof lic_pill, "Memory Card");
            }
        }
    } else if (server_profiles && party > 1) {
        size_t pos = 0;
        for (uint32_t s = 0; s < party && s < 4; ++s) {
            const char* who = (seat_profs[s] >= 0 && static_cast<uint32_t>(seat_profs[s]) < pcount)
                                  ? profs[seat_profs[s]].name
                                  : (sel_mode == PREBURST_LICENSE_MADE ? "auto" : "missing");
            const int n = std::snprintf(license_summary + pos, sizeof license_summary - pos, "%sP%u: %s",
                                        s == 0 ? "" : " · ", (unsigned)(s + 1), who);
            if (n > 0 && pos + static_cast<size_t>(n) < sizeof license_summary)
                pos += static_cast<size_t>(n);
        }
        std::snprintf(lic_pill, sizeof lic_pill, "%u saved", (unsigned)pcount);
    } else if (server_profiles && seat_profs[0] >= 0 && static_cast<uint32_t>(seat_profs[0]) < pcount) {
        const preburst_license_profile& p0 = profs[seat_profs[0]];
        char ser[32];
        format_serial_text(ser, sizeof ser, p0.license.serial);
        if (std::strcmp(p0.name, "Player 1") != 0 || pcount > 1) {
            std::snprintf(license_summary, sizeof license_summary, "%s (%s)", p0.name, ser);
            copy_str(lic_pill, sizeof lic_pill, p0.name);
        } else {
            copy_str(license_summary, sizeof license_summary, ser);
            copy_str(lic_pill, sizeof lic_pill, ser);
        }
    } else {
        format_serial_summary(license_summary, sizeof license_summary, sel_mode);
        copy_str(lic_pill, sizeof lic_pill, license_summary);
    }

    // Top primary Connect CTA when entering via ONLINE GAME (one press connects to the highlighted preset; clicking any
    // preset below highlights/selects it without connecting so it can be inspected, edited, or launched intentionally).
    if (g_ui.connect_mode && sel_idx >= 0) {
        const preburst_online_entry& cur = entries[sel_idx];
        char connect_lbl[192];
        if (party > 1) {
            if (std::strcmp(cur.name, cur.host) == 0 || std::strchr(cur.name, ':') != nullptr)
                std::snprintf(connect_lbl, sizeof connect_lbl, "Connect %u Players to %s:%u", (unsigned)party, cur.host,
                              (unsigned)cur.port);
            else
                std::snprintf(connect_lbl, sizeof connect_lbl, "Connect %u Players to %s  (%s:%u)", (unsigned)party,
                              cur.name, cur.host, (unsigned)cur.port);
        } else if (std::strcmp(cur.name, cur.host) == 0 || std::strchr(cur.name, ':') != nullptr) {
            std::snprintf(connect_lbl, sizeof connect_lbl, "Connect to %s:%u", cur.host, (unsigned)cur.port);
        } else {
            std::snprintf(connect_lbl, sizeof connect_lbl, "Connect to %s  (%s:%u)", cur.name, cur.host,
                          (unsigned)cur.port);
        }
        sl_ui_write_section(w, party > 1 ? "Ready to Connect (Online Split-Screen)" : "Ready to Connect");
        sl_ui_write_open(w, "div", nullptr, "pso-cta");
        sl_ui_write_button(w, "btn-connect", connect_lbl, "Connect");
        sl_ui_write_close(w);
        if (server_profiles && (party > 1 || pcount > 1)) {
            for (uint32_t s = 0; s < party && s < 4; ++s) {
                char qid[24];
                char qlbl[96];
                char qpill[48];
                std::snprintf(qid, sizeof qid, "seat-quick-%u", (unsigned)s);
                if (seat_profs[s] >= 0 && static_cast<uint32_t>(seat_profs[s]) < pcount) {
                    const preburst_license_profile& ps = profs[seat_profs[s]];
                    char ser[32];
                    format_serial_text(ser, sizeof ser, ps.license.serial);
                    std::snprintf(qlbl, sizeof qlbl, "Player %u Account  (%s)", (unsigned)(s + 1), ser);
                    copy_str(qpill, sizeof qpill, ps.name);
                } else {
                    std::snprintf(qlbl, sizeof qlbl, "Player %u Account", (unsigned)(s + 1));
                    copy_str(qpill, sizeof qpill, sel_mode == PREBURST_LICENSE_MADE ? "Auto" : "Set up");
                }
                sl_ui_write_button(w, qid, qlbl, qpill);
            }
        }
        sl_ui_write_section_close(w);
    }

    // Selected server summary strip (address + Hunter's License status at a glance).
    sl_ui_write_open(w, "div", nullptr, "pso-summary");
    sl_ui_write_leaf(w, "span", nullptr, nullptr);
    if (sel_idx >= 0) {
        char addr[300];
        std::snprintf(addr, sizeof addr, "%s:%u", entries[sel_idx].host, (unsigned)entries[sel_idx].port);
        sl_ui_write_text(w, "Selected: ");
        sl_ui_write_markup(w, "<b>");
        sl_ui_write_text(w, entries[sel_idx].name);
        sl_ui_write_markup(w, "</b>");
        if (std::strcmp(entries[sel_idx].name, addr) != 0) {
            sl_ui_write_text(w, " (");
            sl_ui_write_text(w, addr);
            sl_ui_write_text(w, ")");
        }
    } else {
        sl_ui_write_text(w, "No server selected");
    }
    sl_ui_write_leaf(w, "span", nullptr, nullptr);
    sl_ui_write_text(w, "License: ");
    sl_ui_write_markup(w, "<b>");
    sl_ui_write_text(w, license_summary);
    sl_ui_write_markup(w, "</b>");
    sl_ui_write_close(w);

    // Server presets list: clicking or activating any preset highlights and selects it without connecting.
    sl_ui_write_section(w, "Saved Servers");
    if (count == 0) {
        sl_ui_write_leaf(w, "div", nullptr, "pso-note");
        sl_ui_write_text(w, "No servers saved yet. Choose Add New Server below to configure a private server.");
    }
    for (uint32_t i = 0; i < count; ++i) {
        const bool selected = static_cast<int32_t>(i) == sel_idx;
        char label[184];
        const char* src = entries[i].license_mode == PREBURST_LICENSE_SAVE
                              ? "Card"
                              : (entries[i].license_mode == PREBURST_LICENSE_FIXED ? "Fixed" : "File");
        const char* dot = selected ? "\xE2\x97\x8F  " : "\xE2\x97\x8B  ";
        if (std::strcmp(entries[i].name, entries[i].host) == 0 || std::strchr(entries[i].name, ':') != nullptr)
            std::snprintf(label, sizeof label, "%s%s:%u  [%s]", dot, entries[i].host, (unsigned)entries[i].port, src);
        else
            std::snprintf(label, sizeof label, "%s%s  (%s:%u · %s)", dot, entries[i].name, entries[i].host,
                          (unsigned)entries[i].port, src);
        char id[24];
        std::snprintf(id, sizeof id, "srv-%u", i);
        if (selected)
            sl_ui_write_open(w, "div", nullptr, "pso-sel");
        sl_ui_write_button(w, id, label, selected ? "Selected" : "Select");
        if (selected)
            sl_ui_write_close(w);
    }
    sl_ui_write_section_close(w);

    // Selected server management and preset creation.
    sl_ui_write_section(w, sel_idx >= 0 ? "Selected Server & Management" : "Get Started");
    if (sel_idx >= 0) {
        char edit_lbl[128];
        std::snprintf(edit_lbl, sizeof edit_lbl, "Edit \"%s\"", entries[sel_idx].name);
        sl_ui_write_button(w, "go-edit", edit_lbl, "Edit");

        char lic_lbl[128];
        std::snprintf(lic_lbl, sizeof lic_lbl, "Hunter's License — %s", entries[sel_idx].name);
        sl_ui_write_button(w, "go-license", lic_lbl, lic_pill);
    }
    if (count == 0)
        sl_ui_write_open(w, "div", nullptr, "pso-cta");
    sl_ui_write_button(w, "go-add", "Add New Server", "+ New");
    if (count == 0)
        sl_ui_write_close(w);
    if (sel_idx < 0)
        sl_ui_write_button(w, "go-license", "Hunter's License", lic_pill);
    sl_ui_write_section_close(w);
    std::memset(profs, 0, sizeof profs);
}

void write_edit_view(sl_ui_writer* w) {
    sl_ui_write_section(w, g_ui.editing_existing ? "Edit Server Preset" : "Add Server Preset");
    sl_ui_write_field(w, "fld-name", "Nickname", g_ui.form_name);
    sl_ui_write_field(w, "fld-host", "Host or IP", g_ui.form_host);
    sl_ui_write_field(w, "fld-port", "Port", g_ui.form_port);
    sl_ui_write_button(w, "btn-lic-mode", "License Source", mode_pill(g_ui.form_license_mode));
    sl_ui_write_button(w, "btn-srv-paste", "Paste Address from Clipboard", "Paste");
    sl_ui_write_section_close(w);

    sl_ui_write_section(w, "Actions");
    sl_ui_write_open(w, "div", nullptr, "pso-cta");
    sl_ui_write_button(w, "btn-srv-save", g_ui.editing_existing ? "Save Changes" : "Save Server", "Save");
    sl_ui_write_close(w);
    if (g_ui.editing_existing) {
        sl_ui_write_open(w, "div", nullptr, g_ui.confirm_delete ? "pso-danger armed" : "pso-danger");
        sl_ui_write_button(w, "btn-srv-del", g_ui.confirm_delete ? "Confirm Delete Server" : "Delete Server",
                           g_ui.confirm_delete ? "Confirm" : "Delete");
        sl_ui_write_close(w);
    }
    sl_ui_write_button(w, "back", "Back to Servers", "Back");
    sl_ui_write_section_close(w);
}

void write_license_view(sl_ui_writer* w) {
    const uint8_t mode = selected_server_license_mode();
    const bool server_profiles = (g_ui.selected_server[0] != '\0' && mode != PREBURST_LICENSE_SAVE);
    preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES]{};
    int32_t seat_profs[4] = {-1, -1, -1, -1};
    const uint32_t pcount = server_profiles ? preburst_online_list_profiles(g_ui.selected_server, profs,
                                                                            PREBURST_MAX_LICENSE_PROFILES, seat_profs)
                                            : 0;

    char title[144];
    if (mode == PREBURST_LICENSE_SAVE) {
        const char slot_ch = preburst_memcard_seat_slot(g_ui.lic_seat) == 1 ? 'B' : 'A';
        if (g_ui.selected_server[0] != '\0')
            std::snprintf(title, sizeof title, "Hunter's License — %s (P%u · Slot %c)", g_ui.selected_server,
                          (unsigned)(g_ui.lic_seat + 1), slot_ch);
        else
            std::snprintf(title, sizeof title, "Hunter's License (P%u · Slot %c)", (unsigned)(g_ui.lic_seat + 1),
                          slot_ch);
    } else if (g_ui.selected_server[0] != '\0') {
        std::snprintf(title, sizeof title, "Hunter's License — %s (P%u)", g_ui.selected_server,
                      (unsigned)(g_ui.lic_seat + 1));
    } else {
        std::snprintf(title, sizeof title, "Hunter's License (P%u)", (unsigned)(g_ui.lic_seat + 1));
    }

    char seat_pill[16];
    std::snprintf(seat_pill, sizeof seat_pill, "P%u / 4", (unsigned)(g_ui.lic_seat + 1));

    char seat_summary[224] = "";
    size_t spos = 0;
    for (uint32_t s = 0; s < 4; ++s) {
        char state[48] = "";
        if (mode == PREBURST_LICENSE_SAVE) {
            preburst_license check{};
            const bool has = preburst_memcard_get_seat_license(s, &check) != 0;
            const char slot_ch = preburst_memcard_seat_slot(s) == 1 ? 'B' : 'A';
            std::snprintf(state, sizeof state, "Slot %c (%s)", slot_ch, has ? "set" : "missing");
        } else if (server_profiles && seat_profs[s] >= 0 && static_cast<uint32_t>(seat_profs[s]) < pcount) {
            copy_str(state, sizeof state, profs[seat_profs[s]].name);
        } else {
            copy_str(state, sizeof state, mode == PREBURST_LICENSE_MADE ? "auto" : "missing");
        }
        const int n =
            std::snprintf(seat_summary + spos, sizeof seat_summary - spos, "%s%sP%u: %s%s", s == 0 ? "" : "   ",
                          s == g_ui.lic_seat ? "[" : "", (unsigned)(s + 1), state, s == g_ui.lic_seat ? "]" : "");
        if (n > 0 && spos + static_cast<size_t>(n) < sizeof seat_summary)
            spos += static_cast<size_t>(n);
    }

    sl_ui_write_section(w, title);
    sl_ui_write_leaf(w, "div", nullptr, "pso-note");
    if (mode == PREBURST_LICENSE_SAVE) {
        sl_ui_write_text(w,
                         "Reads and saves each seat's Hunter's License on its GameCube Memory Card (Slot A / Slot B).");
    } else {
        sl_ui_write_text(w,
                         "Keep each player's pre-registered credentials separated by account name, then assign or swap "
                         "P1–P4 seats without overwriting anyone's license.");
    }
    sl_ui_write_leaf(w, "div", nullptr, "pso-summary");
    sl_ui_write_text(w, seat_summary);
    if (mode == PREBURST_LICENSE_SAVE) {
        char seat_lbl[64];
        std::snprintf(seat_lbl, sizeof seat_lbl, "Player Seat (Memory Card Slot %c)",
                      preburst_memcard_seat_slot(g_ui.lic_seat) == 1 ? 'B' : 'A');
        sl_ui_write_button(w, "btn-lic-seat", seat_lbl, seat_pill);
    } else {
        sl_ui_write_button(w, "btn-lic-seat", "Player Seat (P1 / P2 / P3 / P4)", seat_pill);
        if (server_profiles && pcount > 0) {
            char assign_lbl[64];
            std::snprintf(assign_lbl, sizeof assign_lbl, "Assigned Account (P%u)", (unsigned)(g_ui.lic_seat + 1));
            const char* assigned_pill =
                (seat_profs[g_ui.lic_seat] >= 0 && static_cast<uint32_t>(seat_profs[g_ui.lic_seat]) < pcount)
                    ? profs[seat_profs[g_ui.lic_seat]].name
                    : "Unassigned";
            sl_ui_write_button(w, "btn-lic-assign", assign_lbl, assigned_pill);
        }
    }
    sl_ui_write_section_close(w);

    if (server_profiles) {
        sl_ui_write_section(w, "Saved Accounts");
        for (uint32_t i = 0; i < pcount; ++i) {
            char seat_tag[24] = "Unassigned";
            for (uint32_t s = 0; s < 4; ++s) {
                if (seat_profs[s] == static_cast<int32_t>(i)) {
                    std::snprintf(seat_tag, sizeof seat_tag, "P%u", (unsigned)(s + 1));
                    break;
                }
            }
            char ser[32];
            format_serial_text(ser, sizeof ser, profs[i].license.serial);
            const bool editing_this = !g_ui.lic_new_profile && std::strcmp(profs[i].name, g_ui.lic_prof_old) == 0;
            const char* dot = editing_this ? "\xE2\x97\x8F  " : "\xE2\x97\x8B  ";
            char plbl[144];
            std::snprintf(plbl, sizeof plbl, "%s%s  (%s · %s)", dot, profs[i].name, ser, seat_tag);
            char pid[24];
            std::snprintf(pid, sizeof pid, "prof-%u", (unsigned)i);
            if (editing_this)
                sl_ui_write_open(w, "div", nullptr, "pso-sel");
            sl_ui_write_button(w, pid, plbl, editing_this ? "Editing" : "Edit");
            if (editing_this)
                sl_ui_write_close(w);
        }
        if (pcount < PREBURST_MAX_LICENSE_PROFILES) {
            if (g_ui.lic_new_profile)
                sl_ui_write_open(w, "div", nullptr, "pso-sel");
            sl_ui_write_button(w, "btn-prof-new", "Add New Account", g_ui.lic_new_profile ? "New" : "+ Add");
            if (g_ui.lic_new_profile)
                sl_ui_write_close(w);
        }
        sl_ui_write_section_close(w);
    }

    sl_ui_write_section(w, g_ui.lic_new_profile ? "New Account Credentials" : "Credentials");
    if (server_profiles)
        sl_ui_write_field(w, "fld-prof-name", "Account Label", g_ui.lic_prof_name);
    sl_ui_write_toggle(w, "tog-hide", "Mask Credentials", g_ui.hide_credentials ? 1 : 0);

    if (!g_ui.hide_credentials) {
        sl_ui_write_field(w, "fld-serial", "Serial Number (10 digits)", g_ui.lic_serial_dec);
        sl_ui_write_field(w, "fld-access", "Access Key (12 chars)", g_ui.lic_access);
        sl_ui_write_field(w, "fld-pass", "Password (1-8 chars)", g_ui.lic_password);
    } else {
        char masked[128];
        char ser[32];
        format_serial_summary(ser, sizeof ser, mode);
        std::snprintf(masked, sizeof masked, "Serial: %s   |   Access Key: %s   |   Password: %s", ser,
                      g_ui.lic_access[0] ? "************" : "(not set)",
                      g_ui.lic_password[0] ? "********" : "(not set)");
        sl_ui_write_leaf(w, "div", nullptr, "pso-note");
        sl_ui_write_text(w, masked);
    }
    sl_ui_write_section_close(w);

    sl_ui_write_section(w, "Clipboard & Actions");
    sl_ui_write_open(w, "div", nullptr, "pso-cta");
    if (mode == PREBURST_LICENSE_SAVE) {
        char save_lbl[64];
        std::snprintf(save_lbl, sizeof save_lbl, "Save to Memory Card (Slot %c)",
                      preburst_memcard_seat_slot(g_ui.lic_seat) == 1 ? 'B' : 'A');
        sl_ui_write_button(w, "btn-lic-save", save_lbl, "Save");
    } else {
        sl_ui_write_button(w, "btn-lic-save", g_ui.lic_new_profile ? "Save New Account" : "Save License", "Save");
    }
    sl_ui_write_close(w);
    sl_ui_write_button(w, "btn-lic-copy", "Copy License to Clipboard", "Copy");
    sl_ui_write_button(w, "btn-lic-paste", "Paste License from Clipboard", "Paste");
    sl_ui_write_button(w, "btn-lic-gen", "Generate Random License", "Generate");
    if (server_profiles) {
        char imp_pill[16];
        std::snprintf(imp_pill, sizeof imp_pill, "Slot %c", preburst_memcard_seat_slot(g_ui.lic_seat) == 1 ? 'B' : 'A');
        sl_ui_write_button(w, "btn-lic-import-card", "Import from Memory Card", imp_pill);
        if (!g_ui.lic_new_profile && g_ui.lic_prof_old[0] != '\0') {
            sl_ui_write_open(w, "div", nullptr, g_ui.confirm_prof_delete ? "pso-danger armed" : "pso-danger");
            sl_ui_write_button(w, "btn-prof-del",
                               g_ui.confirm_prof_delete ? "Confirm Delete Account" : "Delete Account",
                               g_ui.confirm_prof_delete ? "Confirm" : "Delete");
            sl_ui_write_close(w);
        }
    }
    sl_ui_write_button(w, "back", "Back to Servers", "Back");
    sl_ui_write_section_close(w);
    std::memset(profs, 0, sizeof profs);
}

void write_online_page(void* user, sl_ui_writer* w) {
    (void)user;
    if (!g_ui.initialized) {
        g_ui.initialized = true;
        sync_selection();
    }
    write_banner(w);
    switch (g_ui.view) {
    case VIEW_EDIT: write_edit_view(w); break;
    case VIEW_LICENSE: write_license_view(w); break;
    case VIEW_LIST:
    default: write_list_view(w); break;
    }
}

void handle_online_field(void* user, const char* id, const char* text) {
    (void)user;
    if (id == nullptr || text == nullptr)
        return;
    if (std::strcmp(id, "fld-name") == 0) {
        trim_copy(g_ui.form_name, sizeof g_ui.form_name, text);
    } else if (std::strcmp(id, "fld-host") == 0) {
        (void)apply_host_or_address(text, true);
    } else if (std::strcmp(id, "fld-port") == 0) {
        trim_copy(g_ui.form_port, sizeof g_ui.form_port, text);
    } else if (std::strcmp(id, "fld-prof-name") == 0) {
        trim_copy(g_ui.lic_prof_name, sizeof g_ui.lic_prof_name, text);
    } else if (std::strcmp(id, "fld-serial") == 0) {
        trim_copy(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, text);
    } else if (std::strcmp(id, "fld-access") == 0) {
        trim_copy(g_ui.lic_access, sizeof g_ui.lic_access, text);
    } else if (std::strcmp(id, "fld-pass") == 0) {
        trim_copy(g_ui.lic_password, sizeof g_ui.lic_password, text);
    }
}

// Parses clipboard text containing a full license (key: value lines or whitespace-separated tokens) or a single
// serial / access key, updating matching form fields and returning how many fields were filled.
int paste_license_text(const char* clip) {
    if (clip == nullptr || clip[0] == '\0')
        return 0;
    bool got_serial = false;
    bool got_access = false;
    bool got_pass = false;

    const char* p = clip;
    while (*p != '\0') {
        const char* eol = std::strchr(p, '\n');
        const size_t len = eol ? static_cast<size_t>(eol - p) : std::strlen(p);
        char line[160];
        const size_t take = len < sizeof(line) - 1 ? len : sizeof(line) - 1;
        std::memcpy(line, p, take);
        line[take] = '\0';
        if (char* colon = std::strchr(line, ':')) {
            *colon = '\0';
            char key[48];
            char val[112];
            trim_copy(key, sizeof key, line);
            trim_copy(val, sizeof val, colon + 1);
            for (char* c = key; *c; ++c)
                *c = static_cast<char>(std::tolower(static_cast<unsigned char>(*c)));
            char hex[9];
            char norm_ak[13];
            if (std::strstr(key, "serial") != nullptr && preburst_online_normalize_serial(val, hex) != 0) {
                char dec[11] = "";
                preburst_online_serial_to_decimal(hex, dec);
                copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, dec);
                got_serial = true;
            } else if (std::strstr(key, "access") != nullptr && strip_access_key(val, norm_ak)) {
                copy_str(g_ui.lic_access, sizeof g_ui.lic_access, norm_ak);
                got_access = true;
            } else if (std::strstr(key, "pass") != nullptr && valid_password(val)) {
                copy_str(g_ui.lic_password, sizeof g_ui.lic_password, val);
                got_pass = true;
            }
        }
        p = eol ? eol + 1 : p + len;
    }

    if (got_serial || got_access || got_pass)
        return (got_serial ? 1 : 0) + (got_access ? 1 : 0) + (got_pass ? 1 : 0);

    char buf[512];
    copy_str(buf, sizeof buf, clip);
    char* tok = buf;
    while (*tok != '\0') {
        while (*tok != '\0' && (std::isspace(static_cast<unsigned char>(*tok)) || *tok == ',' || *tok == ';'))
            ++tok;
        if (*tok == '\0')
            break;
        char* end = tok;
        while (*end != '\0' && !std::isspace(static_cast<unsigned char>(*end)) && *end != ',' && *end != ';')
            ++end;
        const char saved = *end;
        *end = '\0';

        char hex[9];
        char norm_ak[13];
        if (!got_serial && preburst_online_normalize_serial(tok, hex) != 0) {
            char dec[11] = "";
            preburst_online_serial_to_decimal(hex, dec);
            copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, dec);
            got_serial = true;
        } else if (!got_access && strip_access_key(tok, norm_ak)) {
            copy_str(g_ui.lic_access, sizeof g_ui.lic_access, norm_ak);
            got_access = true;
        } else if (!got_pass && (got_serial || got_access) && valid_password(tok)) {
            copy_str(g_ui.lic_password, sizeof g_ui.lic_password, tok);
            got_pass = true;
        }
        tok = saved ? end + 1 : end;
    }
    return (got_serial ? 1 : 0) + (got_access ? 1 : 0) + (got_pass ? 1 : 0);
}

void handle_online_act(void* user, const char* id, const char* value) {
    (void)user;
    if (id == nullptr)
        return;

    if (std::strcmp(id, "back") == 0) {
        g_ui.view = VIEW_LIST;
        g_ui.confirm_delete = false;
        g_ui.confirm_prof_delete = false;
        g_ui.lic_new_profile = false;
        set_status("");
        return;
    }

    if (std::strcmp(id, "btn-connect") == 0) {
        if (g_ui.selected_server[0] == '\0') {
            set_status("Select or add a server first.", true);
            return;
        }
        const uint32_t party = preburst_online_party_size();
        const uint8_t mode = selected_server_license_mode();
        if (party > 1 || mode != PREBURST_LICENSE_SAVE) {
            preburst_license cards[4]{};
            for (uint32_t s = 0; s < party && s < 4; ++s)
                (void)preburst_memcard_get_seat_license(s, &cards[s]);
            char err[192] = "";
            if (preburst_online_validate_party_licenses(g_ui.selected_server, party, cards, err, sizeof err) == 0) {
                set_status(err[0] != '\0' ? err : "Missing or duplicate Hunter's License for local players.", true);
                return;
            }
        }
        (void)preburst_online_choose(g_ui.selected_server);
        g_connect_outcome.store(1, std::memory_order_release);
        g_ui.connect_mode = false;
        (void)sl_ui_hide();
        return;
    }

    if (std::strncmp(id, "seat-quick-", 11) == 0) {
        const uint32_t seat = static_cast<uint32_t>(std::strtoul(id + 11, nullptr, 10));
        if (seat >= 4 || g_ui.selected_server[0] == '\0')
            return;
        preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES]{};
        int32_t seat_profs[4] = {-1, -1, -1, -1};
        const uint32_t pcount =
            preburst_online_list_profiles(g_ui.selected_server, profs, PREBURST_MAX_LICENSE_PROFILES, seat_profs);
        if (pcount == 0 || (pcount == 1 && seat_profs[seat] >= 0)) {
            g_ui.lic_seat = seat;
            load_license_into_form(g_ui.selected_server, seat);
            g_ui.view = VIEW_LICENSE;
            set_status("Configure or add an account for this player seat.");
            std::memset(profs, 0, sizeof profs);
            return;
        }
        const int32_t cur = seat_profs[seat];
        const int32_t next = (cur < 0) ? 0 : (cur + 1 < static_cast<int32_t>(pcount) ? cur + 1 : 0);
        int32_t swapped_seat = -1;
        for (uint32_t s = 0; s < 4; ++s) {
            if (s != seat && seat_profs[s] == next) {
                swapped_seat = static_cast<int32_t>(s);
                break;
            }
        }
        if (preburst_online_assign_seat_profile(g_ui.selected_server, seat, profs[next].name) != 0) {
            char msg[160];
            if (swapped_seat >= 0 && cur >= 0 && static_cast<uint32_t>(cur) < pcount) {
                std::snprintf(msg, sizeof msg, "Swapped P%u (%s) with P%u (%s).", (unsigned)(seat + 1),
                              profs[next].name, (unsigned)(swapped_seat + 1), profs[cur].name);
            } else {
                std::snprintf(msg, sizeof msg, "Assigned %s to P%u.", profs[next].name, (unsigned)(seat + 1));
            }
            set_status(msg);
        }
        std::memset(profs, 0, sizeof profs);
        return;
    }

    if (std::strcmp(id, "go-add") == 0) {
        preburst_online_entry blank{};
        blank.port = 9103;
        blank.license_mode = PREBURST_LICENSE_MADE;
        populate_edit_form(blank, false);
        g_ui.view = VIEW_EDIT;
        set_status("");
        return;
    }

    if (std::strcmp(id, "go-edit") == 0) {
        preburst_online_entry entries[max_entries];
        int32_t chosen = -1;
        const uint32_t count = preburst_online_list(entries, max_entries, &chosen);
        uint32_t idx = (chosen >= 0 && (uint32_t)chosen < count) ? (uint32_t)chosen : 0;
        for (uint32_t i = 0; i < count; ++i) {
            if (std::strcmp(entries[i].name, g_ui.selected_server) == 0) {
                idx = i;
                break;
            }
        }
        if (idx < count) {
            populate_edit_form(entries[idx], true);
            g_ui.view = VIEW_EDIT;
            set_status("");
        }
        return;
    }

    if (std::strcmp(id, "go-license") == 0) {
        load_license_into_form(g_ui.selected_server, g_ui.lic_seat);
        g_ui.view = VIEW_LICENSE;
        set_status("");
        return;
    }

    if (std::strcmp(id, "btn-lic-seat") == 0) {
        g_ui.lic_seat = (g_ui.lic_seat + 1) % 4;
        load_license_into_form(g_ui.selected_server, g_ui.lic_seat);
        set_status("");
        return;
    }

    if (std::strcmp(id, "btn-lic-assign") == 0) {
        if (g_ui.selected_server[0] == '\0')
            return;
        preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES]{};
        int32_t seat_profs[4] = {-1, -1, -1, -1};
        const uint32_t pcount =
            preburst_online_list_profiles(g_ui.selected_server, profs, PREBURST_MAX_LICENSE_PROFILES, seat_profs);
        if (pcount > 0) {
            const int32_t cur = seat_profs[g_ui.lic_seat];
            const int32_t next = (cur < 0) ? 0 : (cur + 1 < static_cast<int32_t>(pcount) ? cur + 1 : 0);
            int32_t swapped_seat = -1;
            for (uint32_t s = 0; s < 4; ++s) {
                if (s != g_ui.lic_seat && seat_profs[s] == next) {
                    swapped_seat = static_cast<int32_t>(s);
                    break;
                }
            }
            if (preburst_online_assign_seat_profile(g_ui.selected_server, g_ui.lic_seat, profs[next].name) != 0) {
                load_license_into_form(g_ui.selected_server, g_ui.lic_seat);
                char msg[160];
                if (swapped_seat >= 0 && cur >= 0 && static_cast<uint32_t>(cur) < pcount) {
                    std::snprintf(msg, sizeof msg, "Swapped P%u (%s) with P%u (%s).", (unsigned)(g_ui.lic_seat + 1),
                                  profs[next].name, (unsigned)(swapped_seat + 1), profs[cur].name);
                } else {
                    std::snprintf(msg, sizeof msg, "Assigned %s to P%u.", profs[next].name,
                                  (unsigned)(g_ui.lic_seat + 1));
                }
                set_status(msg);
            }
        }
        std::memset(profs, 0, sizeof profs);
        return;
    }

    if (std::strncmp(id, "prof-", 5) == 0) {
        const uint32_t idx = static_cast<uint32_t>(std::strtoul(id + 5, nullptr, 10));
        preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES]{};
        const uint32_t pcount =
            preburst_online_list_profiles(g_ui.selected_server, profs, PREBURST_MAX_LICENSE_PROFILES, nullptr);
        if (idx < pcount) {
            load_profile_into_form(profs[idx]);
            char msg[128];
            std::snprintf(msg, sizeof msg, "Editing saved account \"%s\".", profs[idx].name);
            set_status(msg);
        }
        std::memset(profs, 0, sizeof profs);
        return;
    }

    if (std::strcmp(id, "btn-prof-new") == 0) {
        g_ui.lic_new_profile = true;
        g_ui.confirm_prof_delete = false;
        g_ui.lic_prof_old[0] = '\0';
        g_ui.lic_prof_name[0] = '\0';
        g_ui.lic_serial_dec[0] = '\0';
        g_ui.lic_access[0] = '\0';
        g_ui.lic_password[0] = '\0';
        g_ui.hide_credentials = false;
        set_status("Enter an Account Label and credentials, then press Save New Account.");
        return;
    }

    if (std::strcmp(id, "btn-prof-del") == 0) {
        if (g_ui.selected_server[0] == '\0' || g_ui.lic_prof_old[0] == '\0')
            return;
        if (!g_ui.confirm_prof_delete) {
            g_ui.confirm_prof_delete = true;
            set_status("Press Confirm Delete Account to remove this saved account.", true);
            return;
        }
        char doomed[33];
        copy_str(doomed, sizeof doomed, g_ui.lic_prof_old);
        if (preburst_online_delete_profile(g_ui.selected_server, doomed) != 0) {
            load_license_into_form(g_ui.selected_server, g_ui.lic_seat);
            char msg[128];
            std::snprintf(msg, sizeof msg, "Deleted saved account \"%s\".", doomed);
            set_status(msg);
        } else {
            set_status("Could not delete that saved account.", true);
        }
        return;
    }

    if (std::strcmp(id, "btn-lic-import-card") == 0) {
        preburst_license card{};
        const char slot_ch = preburst_memcard_seat_slot(g_ui.lic_seat) == 1 ? 'B' : 'A';
        if (preburst_memcard_get_seat_license(g_ui.lic_seat, &card) == 0) {
            char msg[128];
            std::snprintf(msg, sizeof msg, "Memory Card Slot %c has no saved Hunter's License yet.", slot_ch);
            set_status(msg, true);
            return;
        }
        char dec[11] = "";
        preburst_online_serial_to_decimal(card.serial, dec);
        copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, dec[0] ? dec : card.serial);
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, card.access_key);
        copy_str(g_ui.lic_password, sizeof g_ui.lic_password, card.password);
        std::memset(&card, 0, sizeof card);
        g_ui.hide_credentials = false;
        char msg[144];
        std::snprintf(msg, sizeof msg, "Imported credentials from Memory Card Slot %c. Press Save to keep.", slot_ch);
        set_status(msg);
        return;
    }

    // Selecting a server preset highlights it and updates active selection + license preview without connecting.
    if (std::strncmp(id, "srv-", 4) == 0) {
        const uint32_t idx = (uint32_t)std::strtoul(id + 4, nullptr, 10);
        preburst_online_entry entries[max_entries];
        const uint32_t count = preburst_online_list(entries, max_entries, nullptr);
        if (idx >= count)
            return;
        (void)preburst_online_choose(entries[idx].name);
        copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[idx].name);
        load_license_into_form(entries[idx].name, g_ui.lic_seat);
        set_status("");
        return;
    }

    if (std::strcmp(id, "btn-lic-mode") == 0) {
        g_ui.form_license_mode = next_license_mode(g_ui.form_license_mode);
        return;
    }

    if (std::strcmp(id, "btn-srv-paste") == 0) {
        char clip[300] = "";
        if (sl_ui_get_clipboard(clip, sizeof clip) != SL_OK || clip[0] == '\0') {
            set_status("Clipboard is empty.", true);
            return;
        }
        if (apply_host_or_address(clip, true))
            set_status("Pasted server address from clipboard.");
        else
            set_status("Clipboard did not contain a valid host or host:port.", true);
        return;
    }

    if (std::strcmp(id, "btn-srv-save") == 0) {
        uint16_t port = 9103;
        if (!parse_port_u16(g_ui.form_port, &port)) {
            set_status("Port must be between 1 and 65535.", true);
            return;
        }
        if (g_ui.form_host[0] == '\0') {
            set_status("Enter a Host or IP address first.", true);
            return;
        }
        preburst_online_entry entry{};
        copy_str(entry.host, sizeof entry.host, g_ui.form_host);
        if (g_ui.form_name[0] != '\0')
            copy_str(entry.name, sizeof entry.name, g_ui.form_name);
        else
            std::snprintf(entry.name, sizeof entry.name, "%s:%u", entry.host, (unsigned)port);
        entry.port = port;
        entry.license_mode = g_ui.form_license_mode;
        const int32_t res = preburst_online_save_entry(g_ui.editing_existing ? g_ui.editing_old_name : nullptr, &entry);
        if (res == 1) {
            copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entry.name);
            load_license_into_form(entry.name, g_ui.lic_seat);
            g_ui.view = VIEW_LIST;
            g_ui.confirm_delete = false;
            char msg[160];
            std::snprintf(msg, sizeof msg, "Saved %s (%s:%u).", entry.name, entry.host, (unsigned)entry.port);
            set_status(msg);
        } else if (res == -2) {
            set_status("Another server already uses that nickname.", true);
        } else {
            set_status("Invalid host or nickname (use letters, digits, '.' or '-').", true);
        }
        return;
    }

    if (std::strcmp(id, "btn-srv-del") == 0) {
        if (!g_ui.confirm_delete) {
            g_ui.confirm_delete = true;
            set_status("Press Confirm Delete Server to remove this preset.", true);
            return;
        }
        if (preburst_online_delete_entry(g_ui.editing_old_name) != 0) {
            char msg[128];
            std::snprintf(msg, sizeof msg, "Deleted %s.", g_ui.editing_old_name);
            sync_selection();
            g_ui.view = VIEW_LIST;
            g_ui.confirm_delete = false;
            set_status(msg);
        } else {
            set_status("Could not delete that server entry.", true);
        }
        return;
    }

    if (std::strcmp(id, "tog-hide") == 0) {
        g_ui.hide_credentials = (value != nullptr && value[0] == '1');
        return;
    }

    if (std::strcmp(id, "btn-lic-copy") == 0) {
        if (g_ui.lic_serial_dec[0] == '\0' && g_ui.lic_access[0] == '\0' && g_ui.lic_password[0] == '\0') {
            set_status("No Hunter's License fields to copy yet.", true);
            return;
        }
        char clip[160];
        std::snprintf(clip, sizeof clip, "Serial: %s\nAccess Key: %s\nPassword: %s", g_ui.lic_serial_dec,
                      g_ui.lic_access, g_ui.lic_password);
        (void)sl_ui_set_clipboard(clip);
        set_status("Copied Hunter's License to clipboard.");
        return;
    }

    if (std::strcmp(id, "btn-lic-paste") == 0) {
        char clip[512] = "";
        if (sl_ui_get_clipboard(clip, sizeof clip) != SL_OK || clip[0] == '\0') {
            set_status("Clipboard is empty.", true);
            return;
        }
        const int filled = paste_license_text(clip);
        if (filled > 0) {
            g_ui.hide_credentials = false;
            char msg[128];
            std::snprintf(msg, sizeof msg, "Pasted %d license field%s from clipboard. Press Save License to keep.",
                          filled, filled == 1 ? "" : "s");
            set_status(msg);
        } else {
            set_status("Clipboard did not contain a valid Serial Number or Access Key.", true);
        }
        return;
    }

    if (std::strcmp(id, "btn-lic-gen") == 0) {
        preburst_license fresh{};
        (void)preburst_online_generate_seat_license(nullptr, g_ui.lic_seat, &fresh);
        char dec[11] = "";
        preburst_online_serial_to_decimal(fresh.serial, dec);
        copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, dec);
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, fresh.access_key);
        copy_str(g_ui.lic_password, sizeof g_ui.lic_password, fresh.password);
        g_ui.hide_credentials = false;
        char msg[144];
        std::snprintf(msg, sizeof msg,
                      "Generated a new P%u Serial, Access Key, and Password. Press Save License to keep it.",
                      (unsigned)(g_ui.lic_seat + 1));
        set_status(msg);
        return;
    }

    if (std::strcmp(id, "btn-lic-save") == 0) {
        preburst_license lic{};
        if (preburst_online_normalize_serial(g_ui.lic_serial_dec, lic.serial) == 0) {
            set_status("Serial Number must be 10 decimal digits (non-zero, e.g. 0123456789).", true);
            return;
        }
        if (!strip_access_key(g_ui.lic_access, lic.access_key)) {
            set_status("Access Key must be 12 letters or digits.", true);
            return;
        }
        copy_str(lic.password, sizeof lic.password, g_ui.lic_password);
        if (!valid_password(lic.password) || preburst_online_license_valid(&lic) == 0) {
            set_status("Password must be 1 to 8 letters or digits.", true);
            return;
        }
        char dec[11] = "";
        preburst_online_serial_to_decimal(lic.serial, dec);
        copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, dec);
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, lic.access_key);

        const uint8_t mode = selected_server_license_mode();
        char msg[180];
        if (mode == PREBURST_LICENSE_SAVE || g_ui.selected_server[0] == '\0') {
            const char slot_ch = preburst_memcard_seat_slot(g_ui.lic_seat) == 1 ? 'B' : 'A';
            if (preburst_memcard_set_seat_license(g_ui.lic_seat, &lic) != 0) {
                std::snprintf(msg, sizeof msg, "Saved P%u Hunter's License to GC Memory Card (Slot %c).",
                              (unsigned)(g_ui.lic_seat + 1), slot_ch);
                set_status(msg);
            } else {
                set_status("Could not write Hunter's License to GC Memory Card.", true);
            }
            std::memset(&lic, 0, sizeof lic);
            return;
        }

        // Preserve simple unnamed legacy format when saving directly to a seat with no custom account label;
        // use named profiles whenever the user provides a label, creates a new account, or edits an existing profile.
        if (!g_ui.lic_new_profile && g_ui.lic_prof_old[0] == '\0' && g_ui.lic_prof_name[0] == '\0') {
            if (preburst_online_set_seat_license(g_ui.selected_server, g_ui.lic_seat, &lic) > 0) {
                load_license_into_form(g_ui.selected_server, g_ui.lic_seat);
                std::snprintf(msg, sizeof msg, "Saved P%u Hunter's License for %s.", (unsigned)(g_ui.lic_seat + 1),
                              g_ui.selected_server);
                set_status(msg);
            } else {
                set_status("Could not save Hunter's License for this server.", true);
            }
            std::memset(&lic, 0, sizeof lic);
            return;
        }

        preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES]{};
        int32_t seat_profs[4] = {-1, -1, -1, -1};
        const uint32_t pcount =
            preburst_online_list_profiles(g_ui.selected_server, profs, PREBURST_MAX_LICENSE_PROFILES, seat_profs);
        preburst_license_profile prof{};
        if (g_ui.lic_prof_name[0] != '\0') {
            copy_str(prof.name, sizeof prof.name, g_ui.lic_prof_name);
        } else {
            for (uint32_t n = 1; n <= PREBURST_MAX_LICENSE_PROFILES + 4; ++n) {
                char cand[33];
                std::snprintf(cand, sizeof cand, "Account %u", (unsigned)n);
                bool taken = false;
                for (uint32_t i = 0; i < pcount; ++i)
                    if (std::strcmp(profs[i].name, cand) == 0)
                        taken = true;
                if (!taken) {
                    copy_str(prof.name, sizeof prof.name, cand);
                    break;
                }
            }
        }
        prof.license = lic;
        const char* old_name = g_ui.lic_new_profile ? nullptr : (g_ui.lic_prof_old[0] ? g_ui.lic_prof_old : nullptr);
        const int32_t res = preburst_online_save_profile(g_ui.selected_server, old_name, &prof);
        if (res == 1) {
            bool assigned = false;
            if (seat_profs[g_ui.lic_seat] < 0) {
                assigned = preburst_online_assign_seat_profile(g_ui.selected_server, g_ui.lic_seat, prof.name) != 0;
            }
            copy_str(g_ui.lic_prof_name, sizeof g_ui.lic_prof_name, prof.name);
            copy_str(g_ui.lic_prof_old, sizeof g_ui.lic_prof_old, prof.name);
            g_ui.lic_new_profile = false;
            g_ui.confirm_prof_delete = false;
            if (assigned) {
                std::snprintf(msg, sizeof msg, "Saved account \"%s\" and assigned to P%u.", prof.name,
                              (unsigned)(g_ui.lic_seat + 1));
            } else {
                std::snprintf(msg, sizeof msg, "Saved account \"%s\" for %s.", prof.name, g_ui.selected_server);
            }
            set_status(msg);
        } else if (res == -2) {
            set_status("Another saved account already uses that label.", true);
        } else {
            set_status("Account Label must be 1 to 32 printable characters (no quotes).", true);
        }
        std::memset(profs, 0, sizeof profs);
        std::memset(&prof, 0, sizeof prof);
        std::memset(&lic, 0, sizeof lic);
        return;
    }
}

void apply_pso_theme() {
    (void)sl_ui_set_theme_token("accent", "#4fd6ff");
    (void)sl_ui_set_theme_token("accent-ink", "#041526");
    (void)sl_ui_set_theme_token("sheet", "#061224a4");
    (void)sl_ui_set_theme_token("raise", "#5cc8ff10");
    (void)sl_ui_set_theme_token("raise-2", "#5cc8ff20");
    (void)sl_ui_set_theme_token("line", "#5cd4ff38");
    (void)sl_ui_set_theme_token("fg", "#eef7ff");
    (void)sl_ui_set_theme_token("fg-2", "#9ac1de");
    (void)sl_ui_set_theme_token("fg-3", "#628ab0");
    (void)sl_ui_set_theme_token("well", "#030b187a");
    (void)sl_ui_set_theme_token("radius", "12dp");
    const sl_result r = sl_ui_set_stylesheet(pso_port_rcss);
    if (r != SL_OK)
        SL_WARN("preburst.ui", "failed to apply PSO stylesheet: %s", sl_result_string(r));
}

} // namespace

extern "C" void preburst_online_ui_register(void) {
    if (!sl_ui_is_initialized())
        return;
    apply_pso_theme();
    sl_ui_markup_page_desc desc = {SL_SIZE(sl_ui_markup_page_desc)};
    desc.title = "Network & Hunter's License";
    desc.lede = "Select a private server preset to connect, edit, or manage its Hunter's License.";
    desc.write = write_online_page;
    desc.act = handle_online_act;
    desc.field = handle_online_field;
    if (sl_ui_add_markup_page(&desc, &g_online_page) == SL_OK)
        g_ui_available.store(1, std::memory_order_release);
}

extern "C" int32_t preburst_ui_available(void) { return g_ui_available.load(std::memory_order_acquire); }

extern "C" int32_t preburst_ui_is_open(void) {
    if (g_open_request.load(std::memory_order_acquire) != OPEN_NONE)
        return 1;
    return g_ui_visible.load(std::memory_order_acquire);
}

extern "C" void preburst_ui_open_settings(void) {
    if (!preburst_ui_available())
        return;
    g_open_request.store(OPEN_FULL_SETTINGS, std::memory_order_release);
}

extern "C" void preburst_ui_open_players(void) {
    if (!preburst_ui_available())
        return;
    g_open_request.store(OPEN_PLAYERS, std::memory_order_release);
}

extern "C" void preburst_ui_open_online_manage(void) {
    if (!preburst_ui_available())
        return;
    g_open_request.store(OPEN_ONLINE_MANAGE, std::memory_order_release);
}

extern "C" void preburst_ui_open_online_connect(void) {
    if (!preburst_ui_available())
        return;
    g_connect_outcome.store(0, std::memory_order_release);
    g_open_request.store(OPEN_ONLINE_CONNECT, std::memory_order_release);
}

extern "C" int32_t preburst_ui_online_connect_result(void) { return g_connect_outcome.load(std::memory_order_acquire); }

extern "C" void preburst_ui_poll_main(float delta_seconds) {
    if (!sl_ui_is_initialized()) {
        g_ui_visible.store(0, std::memory_order_release);
        return;
    }
    const int32_t req = g_open_request.exchange(OPEN_NONE, std::memory_order_acq_rel);
    if (req == OPEN_FULL_SETTINGS) {
        g_ui.connect_mode = false;
        g_ui.view = VIEW_LIST;
        set_status("");
        (void)sl_ui_show();
    } else if (req == OPEN_PLAYERS) {
        g_ui.connect_mode = false;
        g_ui.view = VIEW_LIST;
        set_status("");
        const sl_ui_page players = sl_ui_find_page("Players");
        if (players.id != 0) {
            sl_ui_open_desc open = {SL_SIZE(sl_ui_open_desc)};
            open.page = players;
            open.flags = SL_UI_OPEN_COMPACT;
            open.pages = &players;
            open.page_count = 1;
            if (sl_ui_open(&open) != SL_OK) {
                (void)sl_ui_select_page(players);
                (void)sl_ui_show();
            }
        } else {
            (void)sl_ui_show();
        }
    } else if (req == OPEN_ONLINE_CONNECT || req == OPEN_ONLINE_MANAGE) {
        g_ui.lic_seat = 0;
        sync_selection();
        g_ui.view = VIEW_LIST;
        g_ui.confirm_delete = false;
        set_status("");
        g_ui.connect_mode = (req == OPEN_ONLINE_CONNECT);
        if (g_online_page.id != 0) {
            sl_ui_open_desc open = {SL_SIZE(sl_ui_open_desc)};
            open.page = g_online_page;
            open.flags = SL_UI_OPEN_COMPACT;
            open.pages = &g_online_page;
            open.page_count = 1;
            if (sl_ui_open(&open) != SL_OK)
                (void)sl_ui_show();
        } else {
            (void)sl_ui_show();
        }
    }
    const int visible = sl_ui_is_visible();
    g_ui_visible.store(visible ? 1 : 0, std::memory_order_release);
    if (!visible && g_ui.connect_mode) {
        g_ui.connect_mode = false;
        if (g_connect_outcome.load(std::memory_order_acquire) == 0)
            g_connect_outcome.store(-1, std::memory_order_release);
    }
    preburst_chat_present(delta_seconds);
}

#else

extern "C" void preburst_online_ui_register(void) {}
extern "C" int32_t preburst_ui_available(void) { return 0; }
extern "C" int32_t preburst_ui_is_open(void) { return 0; }
extern "C" void preburst_ui_open_settings(void) {}
extern "C" void preburst_ui_open_players(void) {}
extern "C" void preburst_ui_open_online_manage(void) {}
extern "C" void preburst_ui_open_online_connect(void) {}
extern "C" int32_t preburst_ui_online_connect_result(void) { return -1; }
extern "C" void preburst_ui_poll_main(float delta_seconds) { (void)delta_seconds; }

#endif
