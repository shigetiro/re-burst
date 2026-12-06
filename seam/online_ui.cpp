// SPDX-License-Identifier: GPL-3.0-or-later
// Online Servers & Hunter's License RmlUi page, plus the thread-safe bridge allowing the game thread (TAdServerListGC,
// TWindowSubOption, TWindowOptionCtrl) to open sonarlib's settings overlay or compact Online sheet on the main thread.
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

std::atomic<int32_t> g_open_request{OPEN_NONE};
std::atomic<int32_t> g_ui_available{0};
std::atomic<int32_t> g_ui_visible{0};
// Connect modal outcome read by TAdServerListGC: 0 = waiting/open, 1 = connect chosen, -1 = cancelled/closed.
std::atomic<int32_t> g_connect_outcome{0};

sl_ui_page g_online_page{};

// Main-thread UI state for the "Online" markup page.
struct OnlineUiState {
    bool initialized = false;
    bool connect_mode = false;
    bool reveal_credentials = false;
    bool editing_existing = false;
    char editing_old_name[65] = "";

    // Selected server whose license is currently loaded in the form.
    char selected_server[65] = "";

    // Server Add/Edit form fields.
    char form_name[65] = "";
    char form_host[256] = "";
    char form_port[16] = "9103";
    uint8_t form_license_mode = PREBURST_LICENSE_MADE;

    // Hunter's License form fields (serial accepts 8-hex or 10-decimal).
    char lic_serial[16] = "";
    char lic_access[16] = "";
    char lic_password[16] = "";

    char status_msg[192] = "";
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

const char* mode_label(uint8_t mode) {
    switch (mode) {
    case PREBURST_LICENSE_SAVE: return "GC Memory Card";
    case PREBURST_LICENSE_FIXED: return "Manual (server file)";
    default: return "Auto per-server";
    }
}

void load_license_for_server(const char* name) {
    preburst_license lic{};
    if (name != nullptr && name[0] != '\0' && preburst_online_get_license(name, &lic) != 0) {
        copy_str(g_ui.lic_serial, sizeof g_ui.lic_serial, lic.serial);
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, lic.access_key);
        copy_str(g_ui.lic_password, sizeof g_ui.lic_password, lic.password);
        return;
    }
    // Fall back to GC Memory Card license if present, otherwise clear fields.
    if (preburst_memcard_get_license(&lic) != 0) {
        copy_str(g_ui.lic_serial, sizeof g_ui.lic_serial, lic.serial);
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, lic.access_key);
        copy_str(g_ui.lic_password, sizeof g_ui.lic_password, lic.password);
        return;
    }
    g_ui.lic_serial[0] = '\0';
    g_ui.lic_access[0] = '\0';
    g_ui.lic_password[0] = '\0';
}

void populate_form_from_entry(const preburst_online_entry& e, bool editing) {
    g_ui.editing_existing = editing;
    copy_str(g_ui.editing_old_name, sizeof g_ui.editing_old_name, editing ? e.name : "");
    copy_str(g_ui.form_name, sizeof g_ui.form_name, e.name);
    copy_str(g_ui.form_host, sizeof g_ui.form_host, e.host);
    std::snprintf(g_ui.form_port, sizeof g_ui.form_port, "%u", (unsigned)(e.port ? e.port : 9103));
    g_ui.form_license_mode = e.license_mode;
}

void sync_initial_selection() {
    preburst_online_entry entries[max_entries];
    int32_t chosen = -1;
    const uint32_t count = preburst_online_list(entries, max_entries, &chosen);
    if (chosen >= 0 && (uint32_t)chosen < count) {
        copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[chosen].name);
        populate_form_from_entry(entries[chosen], true);
        load_license_for_server(entries[chosen].name);
    } else if (count > 0) {
        copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[0].name);
        populate_form_from_entry(entries[0], true);
        load_license_for_server(entries[0].name);
    } else {
        g_ui.selected_server[0] = '\0';
        g_ui.editing_existing = false;
        g_ui.editing_old_name[0] = '\0';
        g_ui.form_name[0] = '\0';
        g_ui.form_host[0] = '\0';
        copy_str(g_ui.form_port, sizeof g_ui.form_port, "9103");
        g_ui.form_license_mode = PREBURST_LICENSE_MADE;
        load_license_for_server(nullptr);
    }
}

void format_masked(const char* src, char* out, size_t cap) {
    if (src == nullptr || src[0] == '\0') {
        copy_str(out, cap, "(not set)");
        return;
    }
    if (g_ui.reveal_credentials) {
        copy_str(out, cap, src);
        return;
    }
    const size_t len = std::strlen(src);
    size_t i = 0;
    for (; i < len && i + 1 < cap; ++i)
        out[i] = (len > 4 && i >= len - 2) ? src[i] : '*';
    out[i] = '\0';
}

void write_online_page(void* user, sl_ui_writer* w) {
    (void)user;
    if (!g_ui.initialized) {
        g_ui.initialized = true;
        sync_initial_selection();
    }

    preburst_online_entry entries[max_entries];
    int32_t chosen = -1;
    const uint32_t count = preburst_online_list(entries, max_entries, &chosen);

    if (g_ui.status_msg[0] != '\0') {
        sl_ui_write_section(w, "Status");
        sl_ui_write_leaf(w, "p", nullptr, "row");
        sl_ui_write_text(w, g_ui.status_msg);
        sl_ui_write_section_close(w);
    }

    if (g_ui.connect_mode) {
        sl_ui_write_section(w, "Connect");
        if (chosen >= 0 && (uint32_t)chosen < count) {
            char label[128];
            std::snprintf(label, sizeof label, "Connect to %s (%s:%u)", entries[chosen].name, entries[chosen].host,
                          (unsigned)entries[chosen].port);
            sl_ui_write_button(w, "connect-now", label, "Connect");
        } else {
            sl_ui_write_leaf(w, "p", nullptr, "row");
            sl_ui_write_text(w, "Add and save a server below, then choose Connect.");
        }
        sl_ui_write_button(w, "connect-cancel", "Return to License Agreement", "Back");
        sl_ui_write_section_close(w);
    }

    sl_ui_write_section(w, "Saved Servers");
    if (count == 0) {
        sl_ui_write_leaf(w, "p", nullptr, "row");
        sl_ui_write_text(w, "No servers saved yet. Use the form below to add a private server.");
    }
    for (uint32_t i = 0; i < count; ++i) {
        const bool is_chosen = (int32_t)i == chosen;
        char label[160];
        std::snprintf(label, sizeof label, "%s%s — %s:%u [%s]", is_chosen ? "* " : "", entries[i].name, entries[i].host,
                      (unsigned)entries[i].port, mode_label(entries[i].license_mode));
        char id_sel[32];
        char id_edit[32];
        char id_del[32];
        std::snprintf(id_sel, sizeof id_sel, "srv-sel-%u", i);
        std::snprintf(id_edit, sizeof id_edit, "srv-edit-%u", i);
        std::snprintf(id_del, sizeof id_del, "srv-del-%u", i);
        sl_ui_write_button(w, id_sel, label, g_ui.connect_mode ? "Connect" : (is_chosen ? "Selected" : "Select"));
        sl_ui_write_button(w, id_edit, "  Edit server preset", "Edit");
        sl_ui_write_button(w, id_del, "  Delete server preset", "Delete");
    }
    sl_ui_write_button(w, "srv-new", "Add a new server preset", "New");
    sl_ui_write_section_close(w);

    sl_ui_write_section(w, g_ui.editing_existing ? "Edit Server Preset" : "Add Server Preset");
    sl_ui_write_field(w, "fld-name", "Nickname", g_ui.form_name);
    sl_ui_write_field(w, "fld-host", "Host or IP", g_ui.form_host);
    sl_ui_write_field(w, "fld-port", "Port (default 9103)", g_ui.form_port);
    sl_ui_write_button(w, "btn-lic-mode", "License source", mode_label(g_ui.form_license_mode));
    sl_ui_write_button(w, "btn-srv-save", g_ui.editing_existing ? "Save changes to server" : "Save new server", "Save");
    sl_ui_write_section_close(w);

    // Hunter's License section: shows both server license and GC Memory Card sync options.
    char lic_title[128];
    if (g_ui.selected_server[0] != '\0')
        std::snprintf(lic_title, sizeof lic_title, "Hunter's License (%s)", g_ui.selected_server);
    else
        copy_str(lic_title, sizeof lic_title, "Hunter's License");
    sl_ui_write_section(w, lic_title);
    sl_ui_write_toggle(w, "tog-reveal", "Show Serial / Access Key / Password", g_ui.reveal_credentials ? 1 : 0);

    char dec_serial[16] = "";
    preburst_online_serial_to_decimal(g_ui.lic_serial, dec_serial);
    char dec_shown[32];
    format_masked(dec_serial, dec_shown, sizeof dec_shown);
    char hex_shown[32];
    format_masked(g_ui.lic_serial, hex_shown, sizeof hex_shown);
    char info_line[160];
    std::snprintf(info_line, sizeof info_line, "GC Serial (10-digit portal): %s   |   Hex: %s", dec_shown, hex_shown);
    sl_ui_write_leaf(w, "p", nullptr, "row");
    sl_ui_write_text(w, info_line);

    if (g_ui.reveal_credentials) {
        sl_ui_write_field(w, "fld-serial", "Serial Number (8 hex or 10 decimal)", g_ui.lic_serial);
        sl_ui_write_field(w, "fld-access", "Access Key (12 digits)", g_ui.lic_access);
        sl_ui_write_field(w, "fld-pass", "Password (1-8 letters/digits)", g_ui.lic_password);
    } else {
        char ak_shown[32], pw_shown[32];
        format_masked(g_ui.lic_access, ak_shown, sizeof ak_shown);
        format_masked(g_ui.lic_password, pw_shown, sizeof pw_shown);
        char masked_line[160];
        std::snprintf(masked_line, sizeof masked_line, "Access Key: %s   |   Password: %s  (enable Show above to edit)",
                      ak_shown, pw_shown);
        sl_ui_write_leaf(w, "p", nullptr, "row");
        sl_ui_write_text(w, masked_line);
    }

    sl_ui_write_button(w, "btn-lic-gen", "Generate / Regenerate new random license", "Generate");
    sl_ui_write_button(w, "btn-lic-save-srv", "Save license to selected server", "Save Server");
    sl_ui_write_button(w, "btn-lic-save-mc", "Save license to GC Memory Card", "Save Card");
    sl_ui_write_button(w, "btn-lic-load-mc", "Load license from GC Memory Card", "Load Card");
    sl_ui_write_section_close(w);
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
        copy_str(g_ui.lic_serial, sizeof g_ui.lic_serial, text);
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

    if (std::strcmp(id, "connect-now") == 0) {
        g_connect_outcome.store(1, std::memory_order_release);
        g_ui.connect_mode = false;
        (void)sl_ui_hide();
        return;
    }
    if (std::strcmp(id, "connect-cancel") == 0) {
        g_connect_outcome.store(-1, std::memory_order_release);
        g_ui.connect_mode = false;
        (void)sl_ui_hide();
        return;
    }
    if (std::strcmp(id, "tog-reveal") == 0) {
        g_ui.reveal_credentials = (value != nullptr && value[0] == '1');
        return;
    }
    if (std::strcmp(id, "srv-new") == 0) {
        g_ui.editing_existing = false;
        g_ui.editing_old_name[0] = '\0';
        g_ui.form_name[0] = '\0';
        g_ui.form_host[0] = '\0';
        copy_str(g_ui.form_port, sizeof g_ui.form_port, "9103");
        g_ui.form_license_mode = PREBURST_LICENSE_MADE;
        copy_str(g_ui.status_msg, sizeof g_ui.status_msg, "Enter a nickname, host/IP, and port, then click Save.");
        return;
    }
    if (std::strcmp(id, "btn-lic-mode") == 0) {
        g_ui.form_license_mode = (uint8_t)((g_ui.form_license_mode + 1) % 3);
        return;
    }
    if (std::strcmp(id, "btn-srv-save") == 0) {
        uint16_t port = 9103;
        if (!parse_port_u16(g_ui.form_port, &port)) {
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg, "Port must be a number from 1 to 65535.");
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
            populate_form_from_entry(entry, true);
            load_license_for_server(entry.name);
            std::snprintf(g_ui.status_msg, sizeof g_ui.status_msg, "Saved server \"%s\" (%s:%u).", entry.name,
                          entry.host, (unsigned)entry.port);
        } else if (res == -2) {
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg, "Another server already uses that nickname.");
        } else {
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg,
                     "Could not save server: check nickname, host (letters/digits/'.'/'-'), and port.");
        }
        return;
    }

    // Per-server list buttons: srv-sel-N, srv-edit-N, srv-del-N.
    if (std::strncmp(id, "srv-sel-", 8) == 0 || std::strncmp(id, "srv-edit-", 9) == 0 ||
        std::strncmp(id, "srv-del-", 8) == 0) {
        const bool is_sel = std::strncmp(id, "srv-sel-", 8) == 0;
        const bool is_edit = std::strncmp(id, "srv-edit-", 9) == 0;
        const uint32_t idx = (uint32_t)std::strtoul(id + (is_edit ? 9 : 8), nullptr, 10);
        preburst_online_entry entries[max_entries];
        const uint32_t count = preburst_online_list(entries, max_entries, nullptr);
        if (idx >= count)
            return;
        if (is_sel) {
            (void)preburst_online_choose(entries[idx].name);
            copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[idx].name);
            populate_form_from_entry(entries[idx], true);
            load_license_for_server(entries[idx].name);
            if (g_ui.connect_mode) {
                g_connect_outcome.store(1, std::memory_order_release);
                g_ui.connect_mode = false;
                (void)sl_ui_hide();
            } else {
                std::snprintf(g_ui.status_msg, sizeof g_ui.status_msg, "Selected \"%s\" (%s:%u).", entries[idx].name,
                              entries[idx].host, (unsigned)entries[idx].port);
            }
        } else if (is_edit) {
            copy_str(g_ui.selected_server, sizeof g_ui.selected_server, entries[idx].name);
            populate_form_from_entry(entries[idx], true);
            load_license_for_server(entries[idx].name);
            std::snprintf(g_ui.status_msg, sizeof g_ui.status_msg, "Editing \"%s\".", entries[idx].name);
        } else {
            if (preburst_online_delete_entry(entries[idx].name) != 0) {
                std::snprintf(g_ui.status_msg, sizeof g_ui.status_msg, "Deleted server \"%s\".", entries[idx].name);
                sync_initial_selection();
            } else {
                copy_str(g_ui.status_msg, sizeof g_ui.status_msg, "Could not delete that server entry.");
            }
        }
        return;
    }

    // Hunter's License actions.
    if (std::strcmp(id, "btn-lic-gen") == 0) {
        preburst_license fresh{};
        (void)preburst_online_generate_license(g_ui.selected_server[0] ? g_ui.selected_server : nullptr, &fresh);
        copy_str(g_ui.lic_serial, sizeof g_ui.lic_serial, fresh.serial);
        copy_str(g_ui.lic_access, sizeof g_ui.lic_access, fresh.access_key);
        copy_str(g_ui.lic_password, sizeof g_ui.lic_password, fresh.password);
        g_ui.reveal_credentials = true;
        if (g_ui.selected_server[0] != '\0')
            std::snprintf(g_ui.status_msg, sizeof g_ui.status_msg, "Generated & saved new Hunter's License for \"%s\".",
                          g_ui.selected_server);
        else
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg, "Generated a new Hunter's License.");
        return;
    }
    if (std::strcmp(id, "btn-lic-save-srv") == 0) {
        if (g_ui.selected_server[0] == '\0') {
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg, "Select or save a server first.");
            return;
        }
        preburst_license lic{};
        if (preburst_online_normalize_serial(g_ui.lic_serial, lic.serial) == 0) {
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg,
                     "Invalid serial: enter 8 hex or 10 decimal digits (non-zero).");
            return;
        }
        copy_str(lic.access_key, sizeof lic.access_key, g_ui.lic_access);
        copy_str(lic.password, sizeof lic.password, g_ui.lic_password);
        const int32_t res = preburst_online_set_license(g_ui.selected_server, &lic);
        if (res > 0) {
            load_license_for_server(g_ui.selected_server);
            std::snprintf(g_ui.status_msg, sizeof g_ui.status_msg, "Saved Hunter's License for \"%s\".",
                          g_ui.selected_server);
        } else {
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg,
                     "Invalid license: Serial must be 8 hex or 10 decimal digits (non-zero), Access Key 12 digits, "
                     "Password 1-8 alphanumeric.");
        }
        return;
    }
    if (std::strcmp(id, "btn-lic-save-mc") == 0) {
        preburst_license lic{};
        if (preburst_online_normalize_serial(g_ui.lic_serial, lic.serial) == 0) {
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg,
                     "Invalid serial: enter 8 hex or 10 decimal digits (non-zero).");
            return;
        }
        copy_str(lic.access_key, sizeof lic.access_key, g_ui.lic_access);
        copy_str(lic.password, sizeof lic.password, g_ui.lic_password);
        if (preburst_online_license_valid(&lic) == 0) {
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg,
                     "Invalid license: Access Key must be 12 digits, Password 1-8 alphanumeric.");
            return;
        }
        copy_str(g_ui.lic_serial, sizeof g_ui.lic_serial, lic.serial);
        if (preburst_memcard_set_license(&lic) != 0)
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg,
                     "Saved Hunter's License into the loaded GC Memory Card character file.");
        else
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg,
                     "No GC Memory Card character file is loaded yet (enter Character Select or Online Game first).");
        return;
    }
    if (std::strcmp(id, "btn-lic-load-mc") == 0) {
        preburst_license lic{};
        if (preburst_memcard_get_license(&lic) != 0) {
            copy_str(g_ui.lic_serial, sizeof g_ui.lic_serial, lic.serial);
            copy_str(g_ui.lic_access, sizeof g_ui.lic_access, lic.access_key);
            copy_str(g_ui.lic_password, sizeof g_ui.lic_password, lic.password);
            g_ui.reveal_credentials = true;
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg, "Loaded Hunter's License from GC Memory Card.");
        } else {
            copy_str(g_ui.status_msg, sizeof g_ui.status_msg,
                     "No Hunter's License found on the currently loaded GC Memory Card.");
        }
        return;
    }
}

} // namespace

extern "C" void preburst_online_ui_register(void) {
    if (!sl_ui_is_initialized())
        return;
    sl_ui_markup_page_desc desc = {SL_SIZE(sl_ui_markup_page_desc)};
    desc.title = "Online";
    desc.lede = "Private server presets and Hunter's License (Serial Number, Access Key, Password).";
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

extern "C" void preburst_ui_poll_main(void) {
    if (!sl_ui_is_initialized()) {
        g_ui_visible.store(0, std::memory_order_release);
        return;
    }
    const int32_t req = g_open_request.exchange(OPEN_NONE, std::memory_order_acq_rel);
    if (req == OPEN_FULL_SETTINGS) {
        g_ui.connect_mode = false;
        (void)sl_ui_show();
    } else if (req == OPEN_ONLINE_CONNECT || req == OPEN_ONLINE_MANAGE) {
        sync_initial_selection();
        g_ui.status_msg[0] = '\0';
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
    // If the user closed the compact Online connect modal with Esc / controller East / F1, report cancel.
    if (!visible && g_ui.connect_mode) {
        g_ui.connect_mode = false;
        if (g_connect_outcome.load(std::memory_order_acquire) == 0)
            g_connect_outcome.store(-1, std::memory_order_release);
    }
}
