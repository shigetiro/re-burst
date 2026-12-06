// SPDX-License-Identifier: GPL-3.0-or-later
// Clean, PSO-styled Online Servers & Hunter's License RmlUi interface (mouse + real keyboard + controller),
// PSO cobalt/cyan theme + RCSS stylesheet (including the native high-res #port-hud chat bar), and the thread-safe
// bridge allowing the game thread to open sonarlib's settings overlay or compact Online sheet on the main thread.
#include "preburst_seam.h"

#include <sonar/log.h>
#include <sonar/ui.h>

#include <atomic>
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
};

// Focused sub-views so the Online modal stays minimal, uncrowded, and effortless with a controller.
enum OnlineView : uint8_t {
    VIEW_LIST = 0,    // Pick a server (or jump to Add / Edit / Hunter's License)
    VIEW_EDIT = 1,    // Add or Edit a single server preset
    VIEW_LICENSE = 2, // View / edit / generate 10-digit decimal Serial, Access Key, and Password
};

std::atomic<int32_t> g_open_request{OPEN_NONE};
std::atomic<int32_t> g_ui_available{0};
std::atomic<int32_t> g_ui_visible{0};
// Connect modal outcome read by TAdServerListGC: 0 = waiting/open, 1 = connect chosen, -1 = cancelled/closed.
std::atomic<int32_t> g_connect_outcome{0};

sl_ui_page g_online_page{};

// PSO Episode I & II holographic cobalt/cyan styling for both the compact Online modal and the native high-res chat.
constexpr const char* pso_port_rcss = R"RCSS(
#sheet.compact {
    width: 66%;
    max-width: 680dp;
    height: auto;
    max-height: 76%;
    border: 1dp #58d4ff66;
    box-shadow: #00000099 0 24dp 64dp, #4cd6ff22 0 0 24dp, #8ce6ff33 0 1dp 0 0 inset;
}
#sheet.compact #page {
    padding: 20dp 24dp 14dp;
}
#sheet.compact #page-title {
    font-size: 20dp;
    letter-spacing: 0.6dp;
    color: #eef9ff;
}
#sheet.compact #page-lede {
    font-size: 13dp;
    color: #8cc2e6;
    margin-bottom: 12dp;
}
#sheet.compact #foot {
    padding: 10dp 24dp 14dp;
    border-top: 1dp #58d4ff2e;
}
.pso-banner {
    display: block;
    padding: 9dp 13dp;
    margin-bottom: 12dp;
    border-radius: 7dp;
    background-color: #4cd6ff1c;
    border: 1dp #4cd6ff55;
    border-left: 3dp #4cd6ff;
    color: #e4f7ff;
    font-size: 13dp;
}
.pso-banner.err {
    background-color: #f2707a1c;
    border-color: #f2707a66;
    border-left: 3dp #f2707a;
    color: #ffdce0;
}
.pso-note {
    display: block;
    padding: 8dp 14dp;
    font-size: 12dp;
    color: #8cb7d6;
}

/* ---- Native high-resolution in-game Chat Bar (#port-hud) ---- */
#pso-chat {
    position: absolute;
    left: 22dp;
    bottom: 22dp;
    width: 470dp;
    display: flex;
    flex-direction: column;
    justify-content: flex-end;
}
.pso-chat-log {
    display: flex;
    flex-direction: column;
    padding: 10dp 14dp;
    background-color: #061426bd;
    border: 1dp #58d8ff3d;
    border-left: 2dp #4fd6ffaa;
    border-radius: 10dp;
    backdrop-filter: blur(18dp) saturate(1.25);
    box-shadow: #00000073 0 10dp 28dp;
}
.pso-chat-log.expanded {
    background-color: #061426d9;
    border-color: #58d8ff66;
}
.pso-chat-meta {
    display: flex;
    flex-direction: row;
    justify-content: space-between;
    font-size: 11dp;
    color: #79b8dc;
    padding-bottom: 6dp;
    margin-bottom: 6dp;
    border-bottom: 1dp #58d8ff29;
}
.pso-chat-row {
    display: block;
    font-family: Figtree;
    font-size: 14dp;
    line-height: 1.42;
    padding: 1dp 0;
}
.pso-chat-who {
    font-weight: bold;
    color: #7ee4ff;
}
.pso-chat-sep {
    color: #4b9bc2;
    margin: 0 6dp;
}
.pso-chat-body {
    color: #f2f8ff;
}
.pso-chat-sys {
    color: #b7d7ee;
}
.pso-chat-input {
    display: flex;
    flex-direction: row;
    align-items: center;
    gap: 10dp;
    margin-top: 8dp;
    padding: 8dp 12dp;
    background-color: #071930df;
    border: 1dp #58d8ff8c;
    border-radius: 9dp;
    backdrop-filter: blur(22dp) saturate(1.3);
    box-shadow: #00000080 0 8dp 24dp, #4fd6ff1f 0 0 12dp;
}
.pso-chat-tag {
    flex: 0 0 auto;
    font-family: "JetBrains Mono";
    font-weight: bold;
    font-size: 10dp;
    letter-spacing: 0.8dp;
    color: #7ee4ff;
    background-color: #4fd6ff22;
    border: 1dp #4fd6ff4d;
    border-radius: 5dp;
    padding: 2dp 6dp;
}
.pso-chat-text {
    flex: 1 1 0;
    min-width: 0;
    font-family: Figtree;
    font-size: 14dp;
    line-height: 1.3;
    color: #f6fbff;
    white-space: nowrap;
    overflow: hidden;
}
.pso-chat-ph {
    color: #7aa3c4;
}
.pso-chat-caret {
    display: inline-block;
    width: 2dp;
    height: 15dp;
    vertical-align: middle;
    background-color: #63deff;
    margin: 0 1dp;
}
.pso-chat-cnt {
    flex: 0 0 auto;
    font-family: "JetBrains Mono";
    font-size: 11dp;
    color: #84b4d6;
    background-color: #ffffff0e;
    border-radius: 5dp;
    padding: 2dp 6dp;
}
.pso-chat-cnt.warn {
    color: #f5c062;
    background-color: #f5c0621f;
}
.plain .pso-chat-log {
    backdrop-filter: none;
    box-shadow: none;
    background-color: #061426e0;
}
.plain .pso-chat-input {
    backdrop-filter: none;
    box-shadow: none;
    background-color: #071930ee;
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

    // Hunter's License form fields: Serial is ALWAYS displayed & edited as 10-digit decimal!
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

void set_status(const char* msg, bool err = false) {
    copy_str(g_ui.status_msg, sizeof g_ui.status_msg, msg);
    g_ui.status_is_error = err;
}

const char* mode_pill(uint8_t mode) { return mode == PREBURST_LICENSE_SAVE ? "Memory Card" : "Server File"; }

void load_license_into_form(const char* server_name) {
    preburst_license lic{};
    bool found = false;
    if (server_name != nullptr && server_name[0] != '\0' && preburst_online_get_license(server_name, &lic) != 0)
        found = true;
    else if (preburst_memcard_get_license(&lic) != 0)
        found = true;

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
}

void populate_edit_form(const preburst_online_entry& e, bool editing) {
    g_ui.editing_existing = editing;
    g_ui.confirm_delete = false;
    copy_str(g_ui.editing_old_name, sizeof g_ui.editing_old_name, editing ? e.name : "");
    copy_str(g_ui.form_name, sizeof g_ui.form_name, e.name);
    copy_str(g_ui.form_host, sizeof g_ui.form_host, e.host);
    std::snprintf(g_ui.form_port, sizeof g_ui.form_port, "%u", (unsigned)(e.port ? e.port : 9103));
    g_ui.form_license_mode = e.license_mode == PREBURST_LICENSE_SAVE ? PREBURST_LICENSE_SAVE : PREBURST_LICENSE_MADE;
}

void sync_selection() {
    preburst_online_entry entries[max_entries];
    int32_t chosen = -1;
    const uint32_t count = preburst_online_list(entries, max_entries, &chosen);
    if (chosen >= 0 && (uint32_t)chosen < count) {
        copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[chosen].name);
        load_license_into_form(entries[chosen].name);
    } else if (count > 0) {
        copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[0].name);
        load_license_into_form(entries[0].name);
    } else {
        g_ui.selected_server[0] = '\0';
        load_license_into_form(nullptr);
    }
}

void format_serial_summary(char* out, size_t cap) {
    if (g_ui.lic_serial_dec[0] == '\0') {
        copy_str(out, cap, "Not set");
        return;
    }
    if (g_ui.hide_credentials) {
        const size_t len = std::strlen(g_ui.lic_serial_dec);
        if (len >= 4)
            std::snprintf(out, cap, "******%s", g_ui.lic_serial_dec + len - 4);
        else
            copy_str(out, cap, "**********");
        return;
    }
    copy_str(out, cap, g_ui.lic_serial_dec);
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

    sl_ui_write_section(w, g_ui.connect_mode ? "Choose Server to Connect" : "Saved Servers");
    if (count == 0) {
        sl_ui_write_leaf(w, "div", nullptr, "pso-note");
        sl_ui_write_text(w, "No servers saved yet. Choose Add Server below to configure a private server.");
    }
    for (uint32_t i = 0; i < count; ++i) {
        const bool active = (int32_t)i == chosen;
        char label[160];
        if (std::strcmp(entries[i].name, entries[i].host) == 0)
            std::snprintf(label, sizeof label, "%s%s:%u", active ? "\xE2\x97\x8F  " : "", entries[i].host,
                          (unsigned)entries[i].port);
        else
            std::snprintf(label, sizeof label, "%s%s  (%s:%u)", active ? "\xE2\x97\x8F  " : "", entries[i].name,
                          entries[i].host, (unsigned)entries[i].port);
        char id[24];
        std::snprintf(id, sizeof id, "srv-%u", i);
        const char* pill = g_ui.connect_mode ? "Connect" : (active ? "Active" : "Select");
        sl_ui_write_button(w, id, label, pill);
    }
    sl_ui_write_section_close(w);

    sl_ui_write_section(w, "Manage");
    sl_ui_write_button(w, "go-add", "Add Server", "New");
    if (count > 0 && g_ui.selected_server[0] != '\0') {
        char edit_lbl[120];
        std::snprintf(edit_lbl, sizeof edit_lbl, "Edit Server (%s)", g_ui.selected_server);
        sl_ui_write_button(w, "go-edit", edit_lbl, "Edit");
    }
    char serial_summary[32];
    format_serial_summary(serial_summary, sizeof serial_summary);
    sl_ui_write_button(w, "go-license", "Hunter's License", serial_summary);
    sl_ui_write_section_close(w);
}

void write_edit_view(sl_ui_writer* w) {
    sl_ui_write_section(w, g_ui.editing_existing ? "Edit Server" : "Add Server");
    sl_ui_write_field(w, "fld-name", "Nickname", g_ui.form_name);
    sl_ui_write_field(w, "fld-host", "Host or IP", g_ui.form_host);
    sl_ui_write_field(w, "fld-port", "Port", g_ui.form_port);
    sl_ui_write_button(w, "btn-lic-mode", "License Source", mode_pill(g_ui.form_license_mode));
    sl_ui_write_section_close(w);

    sl_ui_write_section(w, "Actions");
    sl_ui_write_button(w, "btn-srv-save", g_ui.editing_existing ? "Save Changes" : "Save Server", "Save");
    if (g_ui.editing_existing) {
        sl_ui_write_button(w, "btn-srv-del", g_ui.confirm_delete ? "Confirm Delete Server" : "Delete Server",
                           g_ui.confirm_delete ? "Confirm" : "Delete");
    }
    sl_ui_write_button(w, "back", "Back to Servers", "Back");
    sl_ui_write_section_close(w);
}

void write_license_view(sl_ui_writer* w) {
    char title[120];
    if (g_ui.selected_server[0] != '\0')
        std::snprintf(title, sizeof title, "Hunter's License — %s", g_ui.selected_server);
    else
        copy_str(title, sizeof title, "Hunter's License");

    sl_ui_write_section(w, title);
    sl_ui_write_leaf(w, "div", nullptr, "pso-note");
    sl_ui_write_text(
        w, "10-digit decimal Serial Number & 12-character Access Key (Schthack / Sylverant / GameCube format).");
    sl_ui_write_toggle(w, "tog-hide", "Mask Credentials", g_ui.hide_credentials ? 1 : 0);

    if (!g_ui.hide_credentials) {
        sl_ui_write_field(w, "fld-serial", "Serial Number (10 digits)", g_ui.lic_serial_dec);
        sl_ui_write_field(w, "fld-access", "Access Key (12 chars)", g_ui.lic_access);
        sl_ui_write_field(w, "fld-pass", "Password (1-8 chars)", g_ui.lic_password);
    } else {
        char masked[128];
        char ser[32];
        format_serial_summary(ser, sizeof ser);
        std::snprintf(masked, sizeof masked, "Serial: %s   |   Access Key: %s   |   Password: %s", ser,
                      g_ui.lic_access[0] ? "************" : "(not set)",
                      g_ui.lic_password[0] ? "********" : "(not set)");
        sl_ui_write_leaf(w, "div", nullptr, "pso-note");
        sl_ui_write_text(w, masked);
    }
    sl_ui_write_section_close(w);

    sl_ui_write_section(w, "Actions");
    sl_ui_write_button(w, "btn-lic-gen", "Generate Random License", "Generate");
    sl_ui_write_button(w, "btn-lic-save", "Save License", "Save");
    sl_ui_write_button(w, "back", "Back to Servers", "Back");
    sl_ui_write_section_close(w);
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
    if (std::strcmp(id, "fld-name") == 0)
        copy_str(g_ui.form_name, sizeof g_ui.form_name, text);
    else if (std::strcmp(id, "fld-host") == 0)
        copy_str(g_ui.form_host, sizeof g_ui.form_host, text);
    else if (std::strcmp(id, "fld-port") == 0)
        copy_str(g_ui.form_port, sizeof g_ui.form_port, text);
    else if (std::strcmp(id, "fld-serial") == 0)
        copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, text);
    else if (std::strcmp(id, "fld-access") == 0)
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, text);
    else if (std::strcmp(id, "fld-pass") == 0)
        copy_str(g_ui.lic_password, sizeof g_ui.lic_password, text);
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

void handle_online_act(void* user, const char* id, const char* value) {
    (void)user;
    if (id == nullptr)
        return;

    if (std::strcmp(id, "back") == 0) {
        g_ui.view = VIEW_LIST;
        g_ui.confirm_delete = false;
        set_status("");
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
        load_license_into_form(g_ui.selected_server);
        g_ui.view = VIEW_LICENSE;
        set_status("");
        return;
    }

    if (std::strncmp(id, "srv-", 4) == 0) {
        const uint32_t idx = (uint32_t)std::strtoul(id + 4, nullptr, 10);
        preburst_online_entry entries[max_entries];
        const uint32_t count = preburst_online_list(entries, max_entries, nullptr);
        if (idx >= count)
            return;
        (void)preburst_online_choose(entries[idx].name);
        copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[idx].name);
        load_license_into_form(entries[idx].name);
        if (g_ui.connect_mode) {
            g_connect_outcome.store(1, std::memory_order_release);
            g_ui.connect_mode = false;
            (void)sl_ui_hide();
        } else {
            char msg[160];
            std::snprintf(msg, sizeof msg, "Active server set to %s (%s:%u).", entries[idx].name, entries[idx].host,
                          (unsigned)entries[idx].port);
            set_status(msg);
        }
        return;
    }

    if (std::strcmp(id, "btn-lic-mode") == 0) {
        g_ui.form_license_mode =
            g_ui.form_license_mode == PREBURST_LICENSE_SAVE ? PREBURST_LICENSE_MADE : PREBURST_LICENSE_SAVE;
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
            load_license_into_form(entry.name);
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

    if (std::strcmp(id, "btn-lic-gen") == 0) {
        preburst_license fresh{};
        (void)preburst_online_generate_license(nullptr, &fresh);
        char dec[11] = "";
        preburst_online_serial_to_decimal(fresh.serial, dec);
        copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, dec);
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, fresh.access_key);
        copy_str(g_ui.lic_password, sizeof g_ui.lic_password, fresh.password);
        g_ui.hide_credentials = false;
        set_status("Generated a new 10-digit Serial, Access Key, and Password. Press Save License to keep it.");
        return;
    }

    if (std::strcmp(id, "btn-lic-save") == 0) {
        preburst_license lic{};
        if (preburst_online_normalize_serial(g_ui.lic_serial_dec, lic.serial) == 0) {
            set_status("Serial Number must be 10 decimal digits (non-zero, e.g. 0123456789).", true);
            return;
        }
        // Strip dashes/spaces from Access Key (e.g. XXXX-XXXX-XXXX) before validating into 12-char field.
        size_t ak_len = 0;
        for (const char* p = g_ui.lic_access; *p != '\0'; ++p) {
            if (*p == ' ' || *p == '\t' || *p == '-')
                continue;
            if (ak_len + 1 < sizeof lic.access_key)
                lic.access_key[ak_len++] = *p;
            else {
                ak_len = sizeof lic.access_key;
                break;
            }
        }
        lic.access_key[ak_len < sizeof lic.access_key ? ak_len : sizeof lic.access_key - 1] = '\0';
        copy_str(lic.password, sizeof lic.password, g_ui.lic_password);
        if (ak_len != 12 || preburst_online_license_valid(&lic) == 0) {
            set_status("Access Key must be 12 letters/digits and Password 1-8 letters/digits.", true);
            return;
        }
        // Normalize displayed 10-digit decimal serial and stripped access key.
        char dec[11] = "";
        preburst_online_serial_to_decimal(lic.serial, dec);
        copy_str(g_ui.lic_serial_dec, sizeof g_ui.lic_serial_dec, dec);
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, lic.access_key);

        bool saved_server = false;
        if (g_ui.selected_server[0] != '\0')
            saved_server = preburst_online_set_license(g_ui.selected_server, &lic) > 0;
        const bool saved_card = preburst_memcard_set_license(&lic) != 0;

        if (saved_server && saved_card)
            set_status("Saved Hunter's License to server and GC Memory Card.");
        else if (saved_server)
            set_status("Saved Hunter's License for this server.");
        else if (saved_card)
            set_status("Saved Hunter's License to GC Memory Card.");
        else
            set_status("Add and select a server first to save this license.", true);
        return;
    }
}

void apply_pso_theme() {
    (void)sl_ui_set_theme_token("accent", "#4cd6ff");
    (void)sl_ui_set_theme_token("accent-ink", "#041626");
    (void)sl_ui_set_theme_token("sheet", "#061428d4");
    (void)sl_ui_set_theme_token("raise", "#58c8ff12");
    (void)sl_ui_set_theme_token("raise-2", "#58c8ff22");
    (void)sl_ui_set_theme_token("line", "#58d4ff36");
    (void)sl_ui_set_theme_token("fg", "#eef7ff");
    (void)sl_ui_set_theme_token("fg-2", "#9bc2e0");
    (void)sl_ui_set_theme_token("fg-3", "#5d85a8");
    (void)sl_ui_set_theme_token("well", "#030a1688");
    (void)sl_ui_set_theme_token("radius", "10dp");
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
    desc.lede = "Private server presets and GameCube Hunter's License.";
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
    } else if (req == OPEN_ONLINE_CONNECT || req == OPEN_ONLINE_MANAGE) {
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
