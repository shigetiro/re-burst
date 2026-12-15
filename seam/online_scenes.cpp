// SPDX-License-Identifier: GPL-3.0-or-later
// Online game server selection scene (docs/architecture.md, Online play):
// Keeps PSO's live animated blue holographic grid/code backdrop (TAdBackGC + TAdBackTxtGC) running behind the screen.
// - When RmlUi is active (desktop windowed play, preburst_ui_available() != 0), opens the PSO-themed RmlUi Network &
//   Hunter's License modal (seam/online_ui.cpp).
// - When RmlUi is disabled (console builds such as Dreamcast with SONAR_WITH_UI=OFF, or headless runs), mirrors the
//   exact same RmlUi layout and three-view flow (VIEW_LIST, VIEW_EDIT, VIEW_LICENSE) using native PSO windowing
//   (TWindowMessage, TWindowMenu, TKeyBoardControl).
#include "online_scenes.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "preburst_seam.h"

#include "pso/network/client_id.h"
#include "pso/system/MainPhase.h"
#include "pso/system/SoundEffect.h"
#include "pso/system/save/CharacterFile.h"
#include "pso/ui/keyboard/SystemBootInit.h"
#include "pso/ui/keyboard/TKeyBoardControl.h"
#include "pso/ui/frontend/CharacterSelectionRequest.h"
#include "pso/ui/frontend/TAdBackGC.h"
#include "pso/ui/frontend/TAdBackTxtGC.h"
#include "pso/ui/frontend/TAdEnterPasswordGC.h"
#include "pso/ui/frontend/TAdEnterSerialAccessGC.h"
#include "pso/ui/frontend/TAdMultiChgGameModeGC.h"
#include "pso/ui/frontend/TAdSelectGameModeGC.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"
#include "pso/ui/window/TWindowMenu.h"
#include "pso/ui/window/TWindowMessage.h"

extern game_mode_scene_id current_game_mode_scene;
extern game_mode_scene_change_state_id game_mode_scene_change_state;

namespace {

constexpr uint32_t max_entries = 8;
constexpr size_t label_max = 88;
// Maximum menu entries in VIEW_LIST: Connect + max_entries + Edit + License + Add + Back.
constexpr uint32_t max_menu_rows = max_entries + 6;

enum OnlineView : uint8_t {
    VIEW_LIST = 0,
    VIEW_EDIT = 1,
    VIEW_LICENSE = 2,
};

enum FieldTarget : uint8_t {
    FIELD_NONE = 0,
    FIELD_NAME = 1,
    FIELD_HOST = 2,
    FIELD_PORT = 3,
    FIELD_SERIAL = 4,
    FIELD_ACCESS = 5,
    FIELD_PASS = 6,
    FIELD_PROF_NAME = 7,
};

// Action values matching seam/online_ui.cpp's controls.
constexpr s32 act_connect = 1000;
constexpr s32 act_go_edit = 1001;
constexpr s32 act_go_license = 1002;
constexpr s32 act_go_add = 1003;
constexpr s32 act_back = -1;

constexpr s32 act_fld_name = 2000;
constexpr s32 act_fld_host = 2001;
constexpr s32 act_fld_port = 2002;
constexpr s32 act_lic_mode = 2003;
constexpr s32 act_srv_save = 2004;
constexpr s32 act_srv_del = 2005;
constexpr s32 act_edit_back = 2006;

constexpr s32 act_lic_seat = 3007;
constexpr s32 act_lic_profile = 3008;
constexpr s32 act_fld_prof_name = 3009;
constexpr s32 act_lic_prof_new = 3010;
constexpr s32 act_lic_prof_del = 3011;
constexpr s32 act_tog_hide = 3000;
constexpr s32 act_fld_serial = 3001;
constexpr s32 act_fld_access = 3002;
constexpr s32 act_fld_pass = 3003;
constexpr s32 act_lic_save = 3004;
constexpr s32 act_lic_gen = 3005;
constexpr s32 act_lic_back = 3006;

const f32 msg_pos[2] = {42.0f, 68.0f};
const f32 msg_size[2] = {556.0f, 118.0f};
const NJS_POINT2 menu_pos = {68.0f, 198.0f};
const NJS_POINT2 kb_pos = {96.0f, 204.0f};
constexpr f32 menu_width = 504.0f;

void copy_str(char* dst, size_t cap, const char* src) {
    if (cap == 0)
        return;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, cap, "%s", src);
}

void trim_copy(char* dst, size_t cap, const char* src) {
    if (cap == 0)
        return;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    while (*src != '\0' && isspace((unsigned char)*src))
        ++src;
    size_t len = strlen(src);
    while (len > 0 && isspace((unsigned char)src[len - 1]))
        --len;
    if (len >= cap)
        len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

bool parse_port_u16(const char* text, uint16_t* out) {
    if (text == NULL || text[0] == '\0') {
        *out = 9103;
        return true;
    }
    char* end = NULL;
    const unsigned long v = strtoul(text, &end, 10);
    if (end == text || *end != '\0' || v == 0 || v > 65535)
        return false;
    *out = (uint16_t)v;
    return true;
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
    const size_t len = strlen(in);
    if (len == 0 || len > 8)
        return false;
    for (size_t i = 0; i < len; ++i)
        if (!is_alnum_ascii(in[i]))
            return false;
    return true;
}

const char* mode_label(uint8_t mode) {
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

int32_t memcard_slot_for_seat(uint32_t seat) {
    if (seat >= 4)
        return 0;
    // Look up the seat's character slot from chr_select_request_buffer when online split-screen is queued:
    // card_slots[i] >= 4 indicates a Slot B character imported into a temporary slot, so its card license comes from
    // Slot B (secondary_card_character_save_buffer).
    if (preburst_online_party_size() > 1) {
        uint32_t active_idx = 0;
        for (int i = 0; i < 4; ++i) {
            if (chr_select_request_buffer.card_slots[i] >= 0 && chr_select_request_buffer.player_ids[i] >= 0) {
                if (active_idx == seat) {
                    return (chr_select_request_buffer.card_slots[i] >= 4 &&
                            secondary_card_character_save_buffer != NULL)
                               ? 1
                               : 0;
                }
                ++active_idx;
            }
        }
    }
    if (seat > 0 && secondary_card_character_save_buffer != NULL &&
        secondary_card_character_save_buffer->serial_number[0] != '\0')
        return 1;
    return 0;
}

CharacterFile* memcard_file_for_seat(uint32_t seat) {
    if (memcard_slot_for_seat(seat) == 1 && secondary_card_character_save_buffer != NULL)
        return secondary_card_character_save_buffer;
    return TAdSinglePlyChrSelectGC::get_instance();
}

void open_mode_scene(s32 state) {
    TAdMultiChgGameModeGC::save_previous_scene();
    current_game_mode_scene = static_cast<game_mode_scene_id>(state);
    game_mode_scene_change_state = GAME_MODE_SCENE_CHANGE_DESTROY_CURRENT;
}

// Populates PSO's serial/access/password globals and transitions into MAIN_PHASE_ONLINE.
void connect_chosen() {
    const uint32_t party = preburst_online_party_size();
    preburst_license license;
    memset(&license, 0, sizeof(license));
    if (party > 1) {
        if (preburst_online_seat_license(0, &license) == 0) {
            (void)preburst_memcard_get_seat_license(0, &license);
        }
        TAdEnterSerialAccessGC::initialize_serial_input(license.serial);
        TAdEnterSerialAccessGC::set_access_key(license.access_key);
        TAdEnterPasswordGC::set_password(license.password);
        memset(&license, 0, sizeof(license));
        request_main_phase(MAIN_PHASE_ONLINE);
        return;
    }
    if (preburst_online_license(&license) != 0) {
        TAdEnterSerialAccessGC::initialize_serial_input(license.serial);
        TAdEnterSerialAccessGC::set_access_key(license.access_key);
        TAdEnterPasswordGC::set_password(license.password);
        CharacterFile* instance = TAdSinglePlyChrSelectGC::get_instance();
        if (instance != NULL && instance->serial_number[0] == '\0') {
            strncpy(instance->serial_number, license.serial, sizeof(instance->serial_number) - 1);
            strncpy(instance->access_key, license.access_key, sizeof(instance->access_key) - 1);
            strncpy(instance->password, license.password, sizeof(instance->password) - 1);
        }
        memset(&license, 0, sizeof(license));
        request_main_phase(MAIN_PHASE_ONLINE);
        return;
    }
    open_mode_scene(15);
}

struct TAdServerListGC : public TObject {
    explicit TAdServerListGC(TObject* parent, bool start_in_add = false);
    ~TAdServerListGC() override;
    void run_task() override;

    void clear_native();
    void set_status(const char* msg, bool err = false);
    void sync_selection();
    void load_license_into_form(const char* server_name, uint32_t seat = 0);
    uint8_t current_license_mode() const;
    void populate_edit_form(const preburst_online_entry& e, bool editing);
    void format_serial_summary(char* out, size_t cap, uint8_t license_mode) const;
    bool apply_host_or_address(const char* raw, bool update_port);

    void open_list_view(s16 focus_row = 0);
    void open_edit_view(s16 focus_row = 0);
    void open_license_view(s16 focus_row = 0);
    void open_field_keyboard(FieldTarget field, const char* prompt, s32 max_len);
    void finish_field_keyboard();

    bool use_rmlui;
    bool done;
    OnlineView view;
    FieldTarget active_field;
    bool editing_existing;
    bool confirm_delete;
    bool hide_credentials;

    TWindowMessage* message;
    TWindowMenu* menu;
    TKeyBoardControl* keyboard;

    uint32_t count;
    int32_t sel_idx;
    preburst_online_entry entries[max_entries];

    char selected_server[65];
    char editing_old_name[65];

    // Edit Server Preset form fields (exact mirror of seam/online_ui.cpp).
    char form_name[65];
    char form_host[256];
    char form_port[16];
    uint8_t form_license_mode;

    // Hunter's License form fields (10-digit decimal Serial, 12-char Access Key, 1-8 char Password).
    uint32_t lic_seat;
    bool lic_new_profile;
    bool confirm_prof_delete;
    char lic_prof_name[33];
    char lic_prof_old[33];
    char lic_serial_dec[16];
    char lic_access[16];
    char lic_password[16];

    char status_msg[160];
    bool status_is_error;

    char row_labels[max_menu_rows][label_max + 1];
};

TAdServerListGC::TAdServerListGC(TObject* parent, bool start_in_add)
    : TObject(parent), use_rmlui(preburst_ui_available() != 0), done(false), view(VIEW_LIST), active_field(FIELD_NONE),
      editing_existing(false), confirm_delete(false), hide_credentials(false), message(NULL), menu(NULL),
      keyboard(NULL), count(0), sel_idx(-1), form_license_mode(PREBURST_LICENSE_MADE), lic_seat(0),
      lic_new_profile(false), confirm_prof_delete(false), status_is_error(false) {
    m_name = "TAdServerListGC";
    memset(entries, 0, sizeof entries);
    selected_server[0] = '\0';
    editing_old_name[0] = '\0';
    form_name[0] = '\0';
    form_host[0] = '\0';
    copy_str(form_port, sizeof form_port, "9103");
    lic_prof_name[0] = '\0';
    lic_prof_old[0] = '\0';
    lic_serial_dec[0] = '\0';
    lic_access[0] = '\0';
    lic_password[0] = '\0';
    status_msg[0] = '\0';
    memset(row_labels, 0, sizeof row_labels);

    new TAdBackGC(this);
    new TAdBackTxtGC(this);

    if (use_rmlui) {
        preburst_ui_open_online_connect();
    } else {
        sync_selection();
        if (start_in_add) {
            preburst_online_entry blank;
            memset(&blank, 0, sizeof blank);
            blank.port = 9103;
            blank.license_mode = PREBURST_LICENSE_MADE;
            populate_edit_form(blank, false);
            open_edit_view();
        } else {
            open_list_view();
        }
    }
}

TAdServerListGC::~TAdServerListGC() {
    clear_native();
    memset(lic_serial_dec, 0, sizeof lic_serial_dec);
    memset(lic_access, 0, sizeof lic_access);
    memset(lic_password, 0, sizeof lic_password);
}

void TAdServerListGC::clear_native() {
    if (keyboard != NULL) {
        keyboard->queue_destruction();
        keyboard = NULL;
    }
    if (menu != NULL) {
        menu->queue_destruction();
        menu = NULL;
    }
    if (message != NULL) {
        message->queue_destruction();
        message = NULL;
    }
}

void TAdServerListGC::set_status(const char* msg, bool err) {
    copy_str(status_msg, sizeof status_msg, msg);
    status_is_error = err;
}

uint8_t TAdServerListGC::current_license_mode() const {
    if (sel_idx >= 0 && (uint32_t)sel_idx < count)
        return entries[sel_idx].license_mode;
    return PREBURST_LICENSE_MADE;
}

void TAdServerListGC::load_license_into_form(const char* server_name, uint32_t seat) {
    if (seat >= 4)
        seat = 0;
    lic_new_profile = false;
    confirm_prof_delete = false;
    lic_prof_name[0] = '\0';
    lic_prof_old[0] = '\0';
    preburst_license lic;
    memset(&lic, 0, sizeof lic);
    bool found = false;
    const uint8_t mode = current_license_mode();
    if (mode == PREBURST_LICENSE_SAVE) {
        if (preburst_memcard_get_seat_license(seat, &lic) != 0)
            found = true;
    } else if (server_name != NULL && server_name[0] != '\0') {
        preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES];
        int32_t seat_profs[4] = {-1, -1, -1, -1};
        const uint32_t pcount =
            preburst_online_list_profiles(server_name, profs, PREBURST_MAX_LICENSE_PROFILES, seat_profs);
        if (seat_profs[seat] >= 0 && (uint32_t)seat_profs[seat] < pcount) {
            const preburst_license_profile& p = profs[seat_profs[seat]];
            copy_str(lic_prof_name, sizeof lic_prof_name, p.name);
            copy_str(lic_prof_old, sizeof lic_prof_old, p.name);
            lic = p.license;
            found = true;
        }
        memset(profs, 0, sizeof profs);
    } else if (seat == 0 && preburst_memcard_get_seat_license(0, &lic) != 0) {
        found = true;
    }

    if (found) {
        char dec[11] = "";
        preburst_online_serial_to_decimal(lic.serial, dec);
        copy_str(lic_serial_dec, sizeof lic_serial_dec, dec[0] ? dec : lic.serial);
        copy_str(lic_access, sizeof lic_access, lic.access_key);
        copy_str(lic_password, sizeof lic_password, lic.password);
    } else {
        lic_serial_dec[0] = '\0';
        lic_access[0] = '\0';
        lic_password[0] = '\0';
    }
    memset(&lic, 0, sizeof lic);
}

void TAdServerListGC::populate_edit_form(const preburst_online_entry& e, bool editing) {
    editing_existing = editing;
    confirm_delete = false;
    copy_str(editing_old_name, sizeof editing_old_name, editing ? e.name : "");
    copy_str(form_name, sizeof form_name, e.name);
    copy_str(form_host, sizeof form_host, e.host);
    snprintf(form_port, sizeof form_port, "%u", (unsigned)(e.port ? e.port : 9103));
    if (e.license_mode == PREBURST_LICENSE_SAVE || e.license_mode == PREBURST_LICENSE_FIXED)
        form_license_mode = e.license_mode;
    else
        form_license_mode = PREBURST_LICENSE_MADE;
}

void TAdServerListGC::sync_selection() {
    int32_t chosen = -1;
    count = preburst_online_list(entries, max_entries, &chosen);
    sel_idx = -1;
    for (uint32_t i = 0; i < count; ++i) {
        if (selected_server[0] != '\0' && strcmp(entries[i].name, selected_server) == 0) {
            sel_idx = (int32_t)i;
            break;
        }
    }
    if (sel_idx < 0 && chosen >= 0 && (uint32_t)chosen < count)
        sel_idx = chosen;
    if (sel_idx < 0 && count > 0)
        sel_idx = 0;
    if (sel_idx >= 0) {
        copy_str(selected_server, sizeof selected_server, entries[sel_idx].name);
        load_license_into_form(entries[sel_idx].name, lic_seat);
    } else {
        selected_server[0] = '\0';
        load_license_into_form(NULL, lic_seat);
    }
}

void TAdServerListGC::format_serial_summary(char* out, size_t cap, uint8_t license_mode) const {
    if (lic_serial_dec[0] == '\0') {
        if (license_mode == PREBURST_LICENSE_SAVE)
            copy_str(out, cap, "Memory Card");
        else if (license_mode == PREBURST_LICENSE_FIXED)
            copy_str(out, cap, "Not set");
        else
            copy_str(out, cap, "Auto on connect");
        return;
    }
    if (hide_credentials) {
        const size_t len = strlen(lic_serial_dec);
        if (len >= 4)
            snprintf(out, cap, "******%s", lic_serial_dec + len - 4);
        else
            copy_str(out, cap, "**********");
        return;
    }
    copy_str(out, cap, lic_serial_dec);
}

bool TAdServerListGC::apply_host_or_address(const char* raw, bool update_port) {
    char clean[300];
    trim_copy(clean, sizeof clean, raw);
    char* p = clean;
    if (strncmp(p, "http://", 7) == 0)
        p += 7;
    else if (strncmp(p, "https://", 8) == 0)
        p += 8;
    if (char* slash = strchr(p, '/'))
        *slash = '\0';

    char* colon = strrchr(p, ':');
    if (colon != NULL && colon[1] != '\0') {
        uint16_t port = 9103;
        if (parse_port_u16(colon + 1, &port)) {
            *colon = '\0';
            copy_str(form_host, sizeof form_host, p);
            if (update_port)
                snprintf(form_port, sizeof form_port, "%u", (unsigned)port);
            return form_host[0] != '\0';
        }
    }
    copy_str(form_host, sizeof form_host, p);
    return form_host[0] != '\0';
}

// Mirrors seam/online_ui.cpp's write_list_view:
//   - Summary strip (Selected server + Hunter's License status + optional status banner)
//   - Primary Connect CTA at row 0 (so one A press connects immediately)
//   - Saved Servers list (selecting highlights/selects without connecting)
//   - Edit "<selected>", Hunter's License, Add New Server, Back
void TAdServerListGC::open_list_view(s16 focus_row) {
    clear_native();
    view = VIEW_LIST;
    active_field = FIELD_NONE;
    confirm_delete = false;
    sync_selection();

    const uint8_t sel_mode = sel_idx >= 0 ? entries[sel_idx].license_mode : PREBURST_LICENSE_MADE;
    char serial_summary[32];
    format_serial_summary(serial_summary, sizeof serial_summary, sel_mode);

    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    if (sel_idx >= 0) {
        char line1[160];
        char addr[300];
        snprintf(addr, sizeof addr, "%s:%u", entries[sel_idx].host, (unsigned)entries[sel_idx].port);
        if (strcmp(entries[sel_idx].name, addr) != 0)
            snprintf(line1, sizeof line1, "Selected: %s (%s)", entries[sel_idx].name, addr);
        else
            snprintf(line1, sizeof line1, "Selected: %s", entries[sel_idx].name);
        message->append_line(line1, 1);
    } else {
        message->append_line("No server selected. Choose Add New Server below.", 1);
    }
    {
        char line2[128];
        snprintf(line2, sizeof line2, "License: %s", serial_summary);
        message->append_line(line2, 1);
    }
    if (status_msg[0] != '\0')
        message->append_line(status_msg, 1);

    uint32_t row = 0;
    const s32 total_rows = (sel_idx >= 0 ? 1 : 0) + (s32)count + (sel_idx >= 0 ? 4 : 3);
    menu = create_titled_window_menu(&menu_pos, total_rows, "NETWORK", local_client_id);

    if (sel_idx >= 0) {
        const preburst_online_entry& cur = entries[sel_idx];
        const uint32_t party = preburst_online_party_size();
        if (party > 1) {
            if (strcmp(cur.name, cur.host) == 0 || strchr(cur.name, ':') != NULL)
                snprintf(row_labels[row], sizeof row_labels[row], "Connect %uP to %s:%u", (unsigned)party, cur.host,
                         (unsigned)cur.port);
            else
                snprintf(row_labels[row], sizeof row_labels[row], "Connect %uP to %s (%s:%u)", (unsigned)party,
                         cur.name, cur.host, (unsigned)cur.port);
        } else if (strcmp(cur.name, cur.host) == 0 || strchr(cur.name, ':') != NULL) {
            snprintf(row_labels[row], sizeof row_labels[row], "Connect to %s:%u", cur.host, (unsigned)cur.port);
        } else {
            snprintf(row_labels[row], sizeof row_labels[row], "Connect to %s (%s:%u)", cur.name, cur.host,
                     (unsigned)cur.port);
        }
        menu->add_text_entry(row_labels[row], 6, act_connect);
        ++row;
    }

    for (uint32_t i = 0; i < count && row < max_menu_rows; ++i) {
        const bool selected = (int32_t)i == sel_idx;
        const char* src = entries[i].license_mode == PREBURST_LICENSE_SAVE
                              ? "Card"
                              : (entries[i].license_mode == PREBURST_LICENSE_FIXED ? "Fixed" : "File");
        const char* mark = selected ? "* " : "  ";
        if (strcmp(entries[i].name, entries[i].host) == 0 || strchr(entries[i].name, ':') != NULL)
            snprintf(row_labels[row], sizeof row_labels[row], "%s%s:%u [%s]", mark, entries[i].host,
                     (unsigned)entries[i].port, src);
        else
            snprintf(row_labels[row], sizeof row_labels[row], "%s%s (%s:%u - %s)", mark, entries[i].name,
                     entries[i].host, (unsigned)entries[i].port, src);
        menu->add_text_entry(row_labels[row], 6, (s32)i);
        ++row;
    }

    if (sel_idx >= 0 && row < max_menu_rows) {
        snprintf(row_labels[row], sizeof row_labels[row], "Edit \"%s\"", entries[sel_idx].name);
        menu->add_text_entry(row_labels[row], 6, act_go_edit);
        ++row;

        snprintf(row_labels[row], sizeof row_labels[row], "Hunter's License - %s", entries[sel_idx].name);
        menu->add_text_entry(row_labels[row], 6, act_go_license);
        ++row;
    }
    menu->add_text_entry("Add New Server", 6, act_go_add);
    if (sel_idx < 0)
        menu->add_text_entry("Hunter's License", 6, act_go_license);
    menu->add_text_entry("Back", 6, act_back);
    menu->update_layout_height(menu_width);
    if (focus_row > 0 && focus_row < total_rows)
        menu->set_selected_index(focus_row);
}

// Mirrors seam/online_ui.cpp's write_edit_view.
void TAdServerListGC::open_edit_view(s16 focus_row) {
    clear_native();
    view = VIEW_EDIT;
    active_field = FIELD_NONE;

    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    message->append_line(editing_existing ? "Edit Server Preset" : "Add Server Preset", 1);
    if (status_msg[0] != '\0')
        message->append_line(status_msg, 1);
    else
        message->append_line("Select a field to edit, then choose Save.", 1);

    const s32 total_rows = editing_existing ? 7 : 6;
    menu = create_titled_window_menu(&menu_pos, total_rows, editing_existing ? "EDIT SERVER" : "ADD SERVER",
                                     local_client_id);
    uint32_t row = 0;
    snprintf(row_labels[row], sizeof row_labels[row], "Nickname: %s", form_name[0] ? form_name : "(auto)");
    menu->add_text_entry(row_labels[row++], 6, act_fld_name);

    snprintf(row_labels[row], sizeof row_labels[row], "Host or IP: %s", form_host[0] ? form_host : "(required)");
    menu->add_text_entry(row_labels[row++], 6, act_fld_host);

    snprintf(row_labels[row], sizeof row_labels[row], "Port: %s", form_port[0] ? form_port : "9103");
    menu->add_text_entry(row_labels[row++], 6, act_fld_port);

    snprintf(row_labels[row], sizeof row_labels[row], "License Source: %s", mode_label(form_license_mode));
    menu->add_text_entry(row_labels[row++], 6, act_lic_mode);

    menu->add_text_entry(editing_existing ? "Save Changes" : "Save Server", 6, act_srv_save);
    if (editing_existing)
        menu->add_text_entry(confirm_delete ? "Confirm Delete Server" : "Delete Server", 6, act_srv_del);
    menu->add_text_entry("Back to Servers", 6, act_edit_back);
    menu->update_layout_height(menu_width);
    if (focus_row > 0 && focus_row < total_rows)
        menu->set_selected_index(focus_row);
}

// Mirrors seam/online_ui.cpp's write_license_view.
void TAdServerListGC::open_license_view(s16 focus_row) {
    clear_native();
    view = VIEW_LICENSE;
    active_field = FIELD_NONE;

    const uint8_t mode = current_license_mode();
    const bool server_profiles = (selected_server[0] != '\0' && mode != PREBURST_LICENSE_SAVE);
    preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES];
    int32_t seat_profs[4] = {-1, -1, -1, -1};
    const uint32_t pcount = server_profiles ? preburst_online_list_profiles(selected_server, profs,
                                                                            PREBURST_MAX_LICENSE_PROFILES, seat_profs)
                                            : 0;
    const char* assigned_name =
        (server_profiles && seat_profs[lic_seat] >= 0 && (uint32_t)seat_profs[lic_seat] < pcount)
            ? profs[seat_profs[lic_seat]].name
            : NULL;

    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    {
        char title[144];
        if (mode == PREBURST_LICENSE_SAVE) {
            snprintf(title, sizeof title, "Hunter's License (P%u - Memory Card Slot %c)", (unsigned)(lic_seat + 1),
                     preburst_memcard_seat_slot(lic_seat) == 1 ? 'B' : 'A');
        } else if (selected_server[0] != '\0' && assigned_name != NULL) {
            snprintf(title, sizeof title, "Hunter's License - %s (P%u: %s)", selected_server, (unsigned)(lic_seat + 1),
                     assigned_name);
        } else if (selected_server[0] != '\0') {
            snprintf(title, sizeof title, "Hunter's License - %s (P%u)", selected_server, (unsigned)(lic_seat + 1));
        } else {
            snprintf(title, sizeof title, "Hunter's License (P%u)", (unsigned)(lic_seat + 1));
        }
        message->append_line(title, 1);
    }
    if (hide_credentials) {
        char ser[32];
        char masked[128];
        format_serial_summary(ser, sizeof ser, mode);
        snprintf(masked, sizeof masked, "SN: %s  AK: %s  PW: %s", ser, lic_access[0] ? "************" : "(not set)",
                 lic_password[0] ? "********" : "(not set)");
        message->append_line(masked, 1);
    } else {
        message->append_line("10-digit Serial, 12-char Access Key, 1-8 char Password.", 1);
    }
    if (status_msg[0] != '\0')
        message->append_line(status_msg, 1);

    const bool show_profile_cycle = server_profiles && pcount > 0;
    const bool show_prof_name = server_profiles;
    const bool show_prof_new = server_profiles && pcount < PREBURST_MAX_LICENSE_PROFILES;
    const bool show_prof_del = server_profiles && !lic_new_profile && lic_prof_old[0] != '\0';
    s32 total_rows = 5 + (hide_credentials ? 0 : 3) + (show_profile_cycle ? 1 : 0) + (show_prof_name ? 1 : 0) +
                     (show_prof_new ? 1 : 0) + (show_prof_del ? 1 : 0);
    menu = create_titled_window_menu(&menu_pos, total_rows, "HUNTER'S LICENSE", local_client_id);
    uint32_t row = 0;
    if (mode == PREBURST_LICENSE_SAVE) {
        snprintf(row_labels[row], sizeof row_labels[row], "Player Seat: P%u (Slot %c)", (unsigned)(lic_seat + 1),
                 preburst_memcard_seat_slot(lic_seat) == 1 ? 'B' : 'A');
    } else {
        snprintf(row_labels[row], sizeof row_labels[row], "Player Seat: P%u (P1-P4)", (unsigned)(lic_seat + 1));
    }
    menu->add_text_entry(row_labels[row++], 6, act_lic_seat);

    if (show_profile_cycle) {
        snprintf(row_labels[row], sizeof row_labels[row], "Assigned Account (P%u): %s", (unsigned)(lic_seat + 1),
                 assigned_name != NULL ? assigned_name : "(Unassigned)");
        menu->add_text_entry(row_labels[row++], 6, act_lic_profile);
    }
    if (show_prof_name) {
        snprintf(row_labels[row], sizeof row_labels[row], "Account Name: %s",
                 lic_prof_name[0] ? lic_prof_name : "(auto)");
        menu->add_text_entry(row_labels[row++], 6, act_fld_prof_name);
    }

    snprintf(row_labels[row], sizeof row_labels[row], "Mask Credentials: %s", hide_credentials ? "On" : "Off");
    menu->add_text_entry(row_labels[row++], 6, act_tog_hide);

    if (!hide_credentials) {
        snprintf(row_labels[row], sizeof row_labels[row], "Serial (10 digits): %s",
                 lic_serial_dec[0] ? lic_serial_dec : "(not set)");
        menu->add_text_entry(row_labels[row++], 6, act_fld_serial);

        snprintf(row_labels[row], sizeof row_labels[row], "Access Key (12 chars): %s",
                 lic_access[0] ? lic_access : "(not set)");
        menu->add_text_entry(row_labels[row++], 6, act_fld_access);

        snprintf(row_labels[row], sizeof row_labels[row], "Password (1-8 chars): %s",
                 lic_password[0] ? lic_password : "(not set)");
        menu->add_text_entry(row_labels[row++], 6, act_fld_pass);
    }

    menu->add_text_entry(mode == PREBURST_LICENSE_SAVE ? "Save to Memory Card" : "Save License", 6, act_lic_save);
    if (show_prof_new)
        menu->add_text_entry("Add New Account", 6, act_lic_prof_new);
    menu->add_text_entry("Generate Random License", 6, act_lic_gen);
    if (show_prof_del)
        menu->add_text_entry(confirm_prof_delete ? "Confirm Delete Account" : "Delete Account", 6, act_lic_prof_del);
    menu->add_text_entry("Back to Servers", 6, act_lic_back);
    menu->update_layout_height(menu_width);
    if (focus_row > 0 && focus_row < total_rows)
        menu->set_selected_index(focus_row);
    memset(profs, 0, sizeof profs);
}

void TAdServerListGC::open_field_keyboard(FieldTarget field, const char* prompt, s32 max_len) {
    clear_native();
    active_field = field;
    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    message->append_line(prompt, 1);
    if (status_msg[0] != '\0')
        message->append_line(status_msg, 1);
    keyboard = new TKeyBoardControl(this, max_len, 1, 2, local_client_id);
    if (keyboard != NULL) {
        NJS_POINT2 pos = kb_pos;
        keyboard->set_position(&pos);
    }
}

void TAdServerListGC::finish_field_keyboard() {
    if (keyboard == NULL) {
        active_field = FIELD_NONE;
        if (view == VIEW_EDIT)
            open_edit_view();
        else
            open_license_view();
        return;
    }
    if (keyboard->is_cancelled()) {
        const FieldTarget prev = active_field;
        active_field = FIELD_NONE;
        if (view == VIEW_EDIT) {
            const s16 row = prev == FIELD_NAME ? 0 : (prev == FIELD_HOST ? 1 : 2);
            open_edit_view(row);
        } else {
            const s16 row = prev == FIELD_SERIAL ? 2 : (prev == FIELD_ACCESS ? 3 : 4);
            open_license_view(row);
        }
        return;
    }
    if (!keyboard->is_confirmed())
        return;

    char* text = keyboard->realloc_buffer();
    const FieldTarget prev = active_field;
    active_field = FIELD_NONE;
    if (text != NULL) {
        switch (prev) {
        case FIELD_NAME: trim_copy(form_name, sizeof form_name, text); break;
        case FIELD_HOST: (void)apply_host_or_address(text, true); break;
        case FIELD_PORT: trim_copy(form_port, sizeof form_port, text); break;
        case FIELD_SERIAL: trim_copy(lic_serial_dec, sizeof lic_serial_dec, text); break;
        case FIELD_ACCESS: trim_copy(lic_access, sizeof lic_access, text); break;
        case FIELD_PASS: trim_copy(lic_password, sizeof lic_password, text); break;
        case FIELD_PROF_NAME: trim_copy(lic_prof_name, sizeof lic_prof_name, text); break;
        case FIELD_NONE:
        default: break;
        }
        delete[] text;
    }
    set_status("");
    if (view == VIEW_EDIT) {
        const s16 row = prev == FIELD_NAME ? 0 : (prev == FIELD_HOST ? 1 : 2);
        open_edit_view(row);
    } else {
        const s16 row = prev == FIELD_SERIAL ? 2 : (prev == FIELD_ACCESS ? 3 : 4);
        open_license_view(row);
    }
}

void TAdServerListGC::run_task() {
    if (done)
        return;

    if (use_rmlui) {
        const int32_t outcome = preburst_ui_online_connect_result();
        if (outcome == 1) {
            done = true;
            connect_chosen();
        } else if (outcome < 0) {
            done = true;
            play_sound_effect(0x52F16, 0, 0, 0);
            TAdMultiChgGameModeGC::open_lic_agreement_scene();
        }
        return;
    }

    if (active_field != FIELD_NONE) {
        finish_field_keyboard();
        return;
    }

    if (menu == NULL)
        return;

    if (view == VIEW_EDIT) {
        if (menu->is_cancelled()) {
            set_status("");
            open_list_view();
            return;
        }
        if (!menu->is_decided())
            return;
        const s32 value = menu->get_selected_value();
        switch (value) {
        case act_fld_name:
            set_status("");
            open_field_keyboard(FIELD_NAME, "Enter server nickname (optional).", 64);
            break;
        case act_fld_host:
            set_status("");
            open_field_keyboard(FIELD_HOST, "Enter Host or IP (or host:port).", 64);
            break;
        case act_fld_port:
            set_status("");
            open_field_keyboard(FIELD_PORT, "Enter server port (1-65535, default 9103).", 8);
            break;
        case act_lic_mode:
            form_license_mode = next_license_mode(form_license_mode);
            confirm_delete = false;
            set_status("");
            open_edit_view(3);
            break;
        case act_srv_save: {
            uint16_t port = 9103;
            if (!parse_port_u16(form_port, &port)) {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status("Port must be between 1 and 65535.", true);
                open_edit_view(2);
                return;
            }
            if (form_host[0] == '\0') {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status("Enter a Host or IP address first.", true);
                open_edit_view(1);
                return;
            }
            preburst_online_entry entry;
            memset(&entry, 0, sizeof entry);
            copy_str(entry.host, sizeof entry.host, form_host);
            if (form_name[0] != '\0')
                copy_str(entry.name, sizeof entry.name, form_name);
            else
                snprintf(entry.name, sizeof entry.name, "%s:%u", entry.host, (unsigned)port);
            entry.port = port;
            entry.license_mode = form_license_mode;
            const int32_t res = preburst_online_save_entry(editing_existing ? editing_old_name : NULL, &entry);
            if (res == 1) {
                copy_str(selected_server, sizeof selected_server, entry.name);
                load_license_into_form(entry.name, lic_seat);
                char msg[140];
                snprintf(msg, sizeof msg, "Saved %s (%s:%u).", entry.name, entry.host, (unsigned)entry.port);
                set_status(msg);
                open_list_view();
            } else if (res == -2) {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status("Another server already uses that nickname.", true);
                open_edit_view(0);
            } else {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status("Invalid host or nickname.", true);
                open_edit_view(1);
            }
            break;
        }
        case act_srv_del:
            if (!confirm_delete) {
                confirm_delete = true;
                set_status("Press Confirm Delete Server to remove this preset.", true);
                open_edit_view(5);
                return;
            }
            if (preburst_online_delete_entry(editing_old_name) != 0) {
                char msg[128];
                snprintf(msg, sizeof msg, "Deleted %s.", editing_old_name);
                selected_server[0] = '\0';
                set_status(msg);
                open_list_view();
            } else {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status("Could not delete that server entry.", true);
                open_edit_view(5);
            }
            break;
        case act_edit_back:
        default:
            set_status("");
            open_list_view();
            break;
        }
        return;
    }

    if (view == VIEW_LICENSE) {
        if (menu->is_cancelled()) {
            set_status("");
            open_list_view();
            return;
        }
        if (!menu->is_decided())
            return;
        const s32 value = menu->get_selected_value();
        switch (value) {
        case act_lic_seat:
            lic_seat = (lic_seat + 1) % 4;
            load_license_into_form(selected_server, lic_seat);
            set_status("");
            open_license_view(0);
            break;
        case act_lic_profile: {
            preburst_license_profile profs[PREBURST_MAX_LICENSE_PROFILES];
            int32_t seat_profs[4] = {-1, -1, -1, -1};
            const uint32_t pcount =
                preburst_online_list_profiles(selected_server, profs, PREBURST_MAX_LICENSE_PROFILES, seat_profs);
            if (pcount > 0) {
                const int32_t cur = seat_profs[lic_seat];
                const int32_t next = (cur < 0) ? 0 : (cur + 1 < (int32_t)pcount ? cur + 1 : 0);
                (void)preburst_online_assign_seat_profile(selected_server, lic_seat, profs[next].name);
                load_license_into_form(selected_server, lic_seat);
                char msg[128];
                snprintf(msg, sizeof msg, "Assigned %s to P%u.", profs[next].name, (unsigned)(lic_seat + 1));
                set_status(msg);
            }
            memset(profs, 0, sizeof profs);
            open_license_view(1);
            break;
        }
        case act_fld_prof_name:
            set_status("");
            open_field_keyboard(FIELD_PROF_NAME, "Enter Account Name (e.g. Alice, Bob).", 32);
            break;
        case act_lic_prof_new:
            lic_new_profile = true;
            confirm_prof_delete = false;
            lic_prof_old[0] = '\0';
            lic_prof_name[0] = '\0';
            lic_serial_dec[0] = '\0';
            lic_access[0] = '\0';
            lic_password[0] = '\0';
            hide_credentials = false;
            set_status("Enter credentials for the new account, then select Save License.");
            open_license_view();
            break;
        case act_lic_prof_del:
            if (!confirm_prof_delete) {
                confirm_prof_delete = true;
                set_status("Press Confirm Delete Account to remove this saved account.", true);
                open_license_view();
                return;
            }
            if (lic_prof_old[0] != '\0' && preburst_online_delete_profile(selected_server, lic_prof_old) != 0) {
                char msg[128];
                snprintf(msg, sizeof msg, "Deleted account %s.", lic_prof_old);
                load_license_into_form(selected_server, lic_seat);
                set_status(msg);
            } else {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status("Could not delete that account.", true);
            }
            open_license_view();
            break;
        case act_tog_hide:
            hide_credentials = !hide_credentials;
            set_status("");
            open_license_view();
            break;
        case act_fld_serial:
            set_status("");
            open_field_keyboard(FIELD_SERIAL, "Enter 10-digit decimal Serial Number.", 12);
            break;
        case act_fld_access:
            set_status("");
            open_field_keyboard(FIELD_ACCESS, "Enter 12-character Access Key.", 16);
            break;
        case act_fld_pass:
            set_status("");
            open_field_keyboard(FIELD_PASS, "Enter Password (1-8 letters or digits).", 8);
            break;
        case act_lic_gen: {
            preburst_license fresh;
            memset(&fresh, 0, sizeof fresh);
            (void)preburst_online_generate_seat_license(NULL, lic_seat, &fresh);
            char dec[11] = "";
            preburst_online_serial_to_decimal(fresh.serial, dec);
            copy_str(lic_serial_dec, sizeof lic_serial_dec, dec);
            copy_str(lic_access, sizeof lic_access, fresh.access_key);
            copy_str(lic_password, sizeof lic_password, fresh.password);
            memset(&fresh, 0, sizeof fresh);
            hide_credentials = false;
            set_status("Generated new license. Select Save License to keep.");
            open_license_view();
            break;
        }
        case act_lic_save: {
            preburst_license lic;
            memset(&lic, 0, sizeof lic);
            if (preburst_online_normalize_serial(lic_serial_dec, lic.serial) == 0) {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status("Serial must be 10 decimal digits (non-zero).", true);
                open_license_view();
                return;
            }
            if (!strip_access_key(lic_access, lic.access_key)) {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status("Access Key must be 12 letters or digits.", true);
                open_license_view();
                return;
            }
            copy_str(lic.password, sizeof lic.password, lic_password);
            if (!valid_password(lic.password) || preburst_online_license_valid(&lic) == 0) {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status("Password must be 1 to 8 letters or digits.", true);
                open_license_view();
                return;
            }
            char dec[11] = "";
            preburst_online_serial_to_decimal(lic.serial, dec);
            copy_str(lic_serial_dec, sizeof lic_serial_dec, dec);
            copy_str(lic_access, sizeof lic_access, lic.access_key);

            const uint8_t mode = current_license_mode();
            char msg[160];
            bool ok = false;
            if (mode == PREBURST_LICENSE_SAVE || selected_server[0] == '\0') {
                ok = preburst_memcard_set_seat_license(lic_seat, &lic) != 0;
                snprintf(msg, sizeof msg,
                         ok ? "Saved P%u Hunter's License to Memory Card (Slot %c)." : "Could not save to Memory Card.",
                         (unsigned)(lic_seat + 1), preburst_memcard_seat_slot(lic_seat) == 1 ? 'B' : 'A');
            } else if (lic_new_profile || lic_prof_name[0] != '\0') {
                preburst_license_profile prof;
                memset(&prof, 0, sizeof prof);
                if (lic_prof_name[0] != '\0')
                    copy_str(prof.name, sizeof prof.name, lic_prof_name);
                else
                    snprintf(prof.name, sizeof prof.name, "Player %u", (unsigned)(lic_seat + 1));
                prof.license = lic;
                const int32_t res =
                    preburst_online_save_profile(selected_server, lic_new_profile ? NULL : lic_prof_old, &prof);
                if (res == 1) {
                    (void)preburst_online_assign_seat_profile(selected_server, lic_seat, prof.name);
                    copy_str(lic_prof_name, sizeof lic_prof_name, prof.name);
                    copy_str(lic_prof_old, sizeof lic_prof_old, prof.name);
                    lic_new_profile = false;
                    confirm_prof_delete = false;
                    ok = true;
                    snprintf(msg, sizeof msg, "Saved account \"%s\" and assigned to P%u.", prof.name,
                             (unsigned)(lic_seat + 1));
                } else if (res == -2) {
                    copy_str(msg, sizeof msg, "Another saved account already uses that name.");
                } else {
                    copy_str(msg, sizeof msg, "Could not save account (check name and fields).");
                }
                memset(&prof, 0, sizeof prof);
            } else {
                ok = preburst_online_set_seat_license(selected_server, lic_seat, &lic) > 0;
                snprintf(msg, sizeof msg,
                         ok ? "Saved P%u Hunter's License for this server." : "Could not save license for this server.",
                         (unsigned)(lic_seat + 1));
            }
            memset(&lic, 0, sizeof lic);
            if (!ok)
                play_sound_effect(0x53F06, 0, 0, 0);
            set_status(msg, !ok);
            open_license_view();
            break;
        }
        case act_lic_back:
        default:
            set_status("");
            open_list_view();
            break;
        }
        return;
    }

    // VIEW_LIST
    if (menu->is_cancelled()) {
        done = true;
        clear_native();
        TAdMultiChgGameModeGC::open_lic_agreement_scene();
        return;
    }
    if (!menu->is_decided())
        return;
    const s32 value = menu->get_selected_value();
    if (value == act_connect) {
        if (selected_server[0] == '\0') {
            play_sound_effect(0x53F06, 0, 0, 0);
            set_status("Select or add a server first.", true);
            open_list_view();
            return;
        }
        const uint32_t party = preburst_online_party_size();
        const uint8_t mode = current_license_mode();
        if (party > 1 || mode != PREBURST_LICENSE_SAVE) {
            preburst_license cards[4];
            memset(cards, 0, sizeof cards);
            for (uint32_t s = 0; s < party && s < 4; ++s)
                (void)preburst_memcard_get_seat_license(s, &cards[s]);
            char err[160] = "";
            if (preburst_online_validate_party_licenses(selected_server, party, cards, err, sizeof err) == 0) {
                play_sound_effect(0x53F06, 0, 0, 0);
                set_status(err[0] != '\0' ? err : "Missing or duplicate Hunter's License.", true);
                open_list_view();
                return;
            }
        }
        (void)preburst_online_choose(selected_server);
        done = true;
        clear_native();
        connect_chosen();
        return;
    }
    if (value == act_go_edit && sel_idx >= 0) {
        populate_edit_form(entries[sel_idx], true);
        set_status("");
        open_edit_view();
        return;
    }
    if (value == act_go_license) {
        load_license_into_form(selected_server, lic_seat);
        set_status("");
        open_license_view();
        return;
    }
    if (value == act_go_add) {
        preburst_online_entry blank;
        memset(&blank, 0, sizeof blank);
        blank.port = 9103;
        blank.license_mode = PREBURST_LICENSE_MADE;
        populate_edit_form(blank, false);
        set_status("");
        open_edit_view();
        return;
    }
    if (value >= 0 && (uint32_t)value < count) {
        // Selecting a saved server highlights it and updates selection + license preview without connecting,
        // matching seam/online_ui.cpp's srv-<i> button behavior.
        (void)preburst_online_choose(entries[value].name);
        copy_str(selected_server, sizeof selected_server, entries[value].name);
        load_license_into_form(entries[value].name, lic_seat);
        set_status("");
        open_list_view((s16)(value + 1));
        return;
    }
    done = true;
    clear_native();
    TAdMultiChgGameModeGC::open_lic_agreement_scene();
}

struct TAdServerAddGC : public TAdServerListGC {
    explicit TAdServerAddGC(TObject* parent) : TAdServerListGC(parent, true) {}
};

} // namespace

TObject* preburst_server_list_scene(TObject* parent) { return new TAdServerListGC(parent, false); }

TObject* preburst_server_add_scene(TObject* parent) { return new TAdServerAddGC(parent); }

extern "C" int32_t preburst_memcard_get_seat_license(uint32_t seat, preburst_license* out) {
    if (out == NULL || seat >= 4)
        return 0;
    memset(out, 0, sizeof(*out));
    CharacterFile* instance = memcard_file_for_seat(seat);
    if (instance == NULL)
        return 0;
    memcpy(out->serial, instance->serial_number, sizeof(out->serial) - 1);
    out->serial[sizeof(out->serial) - 1] = '\0';
    memcpy(out->access_key, instance->access_key, sizeof(out->access_key) - 1);
    out->access_key[sizeof(out->access_key) - 1] = '\0';
    memcpy(out->password, instance->password, sizeof(out->password) - 1);
    out->password[sizeof(out->password) - 1] = '\0';
    return out->serial[0] != '\0' ? 1 : 0;
}

extern "C" int32_t preburst_memcard_set_seat_license(uint32_t seat, const preburst_license* in) {
    if (in == NULL || seat >= 4)
        return 0;
    CharacterFile* instance = memcard_file_for_seat(seat);
    if (instance == NULL)
        return 0;
    memset(instance->serial_number, 0, sizeof(instance->serial_number));
    memset(instance->access_key, 0, sizeof(instance->access_key));
    memset(instance->password, 0, sizeof(instance->password));
    strncpy(instance->serial_number, in->serial, sizeof(instance->serial_number) - 1);
    strncpy(instance->access_key, in->access_key, sizeof(instance->access_key) - 1);
    strncpy(instance->password, in->password, sizeof(instance->password) - 1);
    return 1;
}

extern "C" int32_t preburst_memcard_get_license(preburst_license* out) {
    return preburst_memcard_get_seat_license(0, out);
}

extern "C" int32_t preburst_memcard_set_license(const preburst_license* in) {
    return preburst_memcard_set_seat_license(0, in);
}

extern "C" int32_t preburst_memcard_seat_slot(uint32_t seat) { return memcard_slot_for_seat(seat); }

extern "C" uint32_t preburst_online_party_size(void) {
    if (TAdSinglePlyChrSelectGC::get_data() == 0 && TAdSelectGameModeGC::get_mode_data() == 1 &&
        chr_select_request_buffer.count >= 2 && chr_select_request_buffer.count <= 4) {
        return static_cast<uint32_t>(chr_select_request_buffer.count);
    }
    return 1;
}
