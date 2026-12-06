// SPDX-License-Identifier: GPL-3.0-or-later
// Native PSO online server manager & Hunter's License menus (docs/architecture.md, Online play):
// Built 100% with PSO's own translucent blue window system (TAdBackGC, TAdBackTxtGC, TWindowMessage, TWindowMenu,
// TWindowCallBack, TAdSelectCurGC, TKeyBoardControl), matching the game's original look, sound effects, and
// controller navigation while also accepting real PC keyboard input on every text entry screen via seam/keyboard.cpp.
//
// Features:
// - Server list with nicknames, host:port, instant A-to-connect on the chosen server (preserving online_input.txt).
// - Add server (Nickname + Host[:Port]).
// - Edit / Delete server (Edit Nickname, Edit Address, toggle Server File vs GC Memory Card license, Delete with
// confirm).
// - Hunter's License menu displaying & editing 10-digit decimal Serial Number (Schthack / Sylverant / GC format),
//   12-character alphanumeric Access Key, and 1-8 char Password, plus Generate Random and Save to GC Memory Card.
#include "online_scenes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "preburst_seam.h"

#include "pso/network/client_id.h"
#include "pso/system/ControllerInput.h"
#include "pso/system/ControllerInputState.h"
#include "pso/system/MainPhase.h"
#include "pso/system/SoundEffect.h"
#include "pso/system/save/CharacterFile.h"
#include "pso/system/task/TMainTask.h"
#include "pso/ui/MenuText.h"
#include "pso/ui/font/MenuFontGlyphs.h"
#include "pso/ui/frontend/TAdBackGC.h"
#include "pso/ui/frontend/TAdBackTxtGC.h"
#include "pso/ui/frontend/TAdEnterBaseGC.h"
#include "pso/ui/frontend/TAdEnterPasswordGC.h"
#include "pso/ui/frontend/TAdEnterSerialAccessGC.h"
#include "pso/ui/frontend/TAdMultiChgGameModeGC.h"
#include "pso/ui/frontend/TAdPlyChrSelPlateGC.h"
#include "pso/ui/frontend/TAdSelectCurGC.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"
#include "pso/ui/keyboard/KeyBoardMenu.h"
#include "pso/ui/keyboard/SystemBootInit.h"
#include "pso/ui/keyboard/TKeyBoardControl.h"
#include "pso/ui/window/TWindowBase.h"
#include "pso/ui/window/TWindowCallBack.h"
#include "pso/ui/window/TWindowKeyBoardBase.h"
#include "pso/ui/window/TWindowMenu.h"
#include "pso/ui/window/TWindowMessage.h"
#include "pso/ui/window/WindowDrawContext.h"

extern s32 multi_chg_game_mode_state;
extern s32 game_mode_scene_change_state;

namespace {

constexpr uint32_t list_max = 8;
constexpr size_t label_max = 72;

// Menu item values for TAdServerListGC.
constexpr s32 val_add_server = 0x100;
constexpr s32 val_manage_servers = 0x101;
constexpr s32 val_hunters_license = 0x102;
constexpr s32 val_back = 0x200;

constexpr s32 val_edit_nick = 0x300;
constexpr s32 val_edit_addr = 0x301;
constexpr s32 val_toggle_lic_mode = 0x302;
constexpr s32 val_delete_server = 0x303;

constexpr s32 val_del_no = 0x400;
constexpr s32 val_del_yes = 0x401;

constexpr s32 val_lic_edit_serial = 0x500;
constexpr s32 val_lic_edit_access = 0x501;
constexpr s32 val_lic_edit_pass = 0x502;
constexpr s32 val_lic_generate = 0x503;
constexpr s32 val_lic_save_card = 0x504;

// Standard PSO frontend network screen geometry (640x480 console layout).
const f32 msg_pos[2] = {46.0f, 100.0f};
const f32 msg_size[2] = {548.0f, 102.0f};
const NJS_POINT2 menu_pos = {85.0f, 214.0f};
constexpr f32 menu_width = 470.0f;

const f32 kb_msg_pos[2] = {46.0f, 110.0f};
const f32 kb_msg_size[2] = {548.0f, 100.0f};
const NJS_POINT2 kb_cb_pos = {73.0f, 220.0f};
const NJS_POINT2 kb_cb_size = {494.0f, 60.0f};
const TAdEnterBaseGC::Position kb_cursor_pos[2] = {{87.0f, 231.0f}, {87.0f, 251.0f}};
const NJS_POINT2 kb_cursor_size = {466.0f, 20.0f};
const f32 kb_sub_pos[2] = {87.0f, 500.0f};
const NJS_POINT2 kb_field_pos = {87.0f, 230.0f};
const f32 kb_field_size[2] = {466.0f, 18.0f};

void open_mode_scene(s32 state) {
    TAdMultiChgGameModeGC::sync_mode_state();
    multi_chg_game_mode_state = state;
    game_mode_scene_change_state = 1;
}

bool pressed_b() {
    return test_pressed_buttons_packed(&controller_physical_port_bank.controllers[0], 2) ||
           test_controller_flag_4c_color(&controller_input_state.keyboard, 2);
}

bool parse_host_port(const char* text, char* host_out, size_t host_cap, uint16_t* port_out) {
    if (text == NULL || preburst_online_address_valid(text) == 0)
        return false;
    char buf[300];
    snprintf(buf, sizeof buf, "%s", text);
    uint16_t port = 9103;
    char* colon = strrchr(buf, ':');
    if (colon != NULL) {
        *colon = '\0';
        const unsigned long p = strtoul(colon + 1, NULL, 10);
        if (p == 0 || p > 65535)
            return false;
        port = (uint16_t)p;
    }
    snprintf(host_out, host_cap, "%s", buf);
    *port_out = port;
    return true;
}

bool is_alnum_ascii(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

bool strip_and_validate_access_key(const char* in, char out[13]) {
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

bool validate_password_text(const char* in) {
    const size_t len = strlen(in);
    if (len == 0 || len > 8)
        return false;
    for (size_t i = 0; i < len; ++i)
        if (!is_alnum_ascii(in[i]))
            return false;
    return true;
}

// Populates PSO's serial/access/password globals and transitions into MAIN_PHASE_ONLINE.
void connect_chosen() {
    preburst_license license;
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

// Active keyboard pointer shared with the native PSO callback renderer.
TKeyBoardControl* active_keyboard = NULL;

void render_text_input(void* window, void* context) {
    WindowDrawContext* draw_context = (WindowDrawContext*)context;
    ((TWindowBase*)window)->draw_window_frame(draw_context);
    draw_menu_text_scaled(password_screen_status_line_position[0].x, password_screen_status_line_position[0].y, 0.8f,
                          get_localized_text_entry(23, 4), -1);
    if (active_keyboard == NULL)
        return;
    ChrSelPlateLayout layout;
    layout.width = kb_field_size[0];
    layout.height = kb_field_size[1];
    TAdPlyChrSelPlateGC plate(tl_clipout, &layout);
    NJS_COLOR white = {0xFF};
    draw_selection_plate(&plate, const_cast<NJS_POINT2*>(&kb_field_pos), white, 0);
    char* text = active_keyboard->realloc_buffer();
    char shown[64];
    snprintf(shown, sizeof shown, "%s", text);
    delete[] text;
    draw_menu_font_string_white(shown, kb_field_pos.x, kb_field_pos.y);
    s32 cursor = active_keyboard->get_cursor_position();
    const s32 length = (s32)strlen(shown);
    if (cursor < 0)
        cursor = 0;
    if (cursor > length)
        cursor = length;
    shown[cursor] = '\0';
    NJS_POINT2 at;
    at.x = kb_field_pos.x + (f32)calc_text_width(shown);
    at.y = kb_field_pos.y;
    draw_text_cursor(draw_context, &at);
}

enum class ScreenMode : u8 {
    SERVER_LIST = 0,
    MANAGE_PICK = 1,
    MANAGE_ACTIONS = 2,
    DELETE_CONFIRM = 3,
    LICENSE_MENU = 4,
    KEYBOARD_INPUT = 5,
};

enum class InputPurpose : u8 {
    NONE = 0,
    ADD_NICK = 1,
    ADD_ADDR = 2,
    EDIT_NICK = 3,
    EDIT_ADDR = 4,
    LIC_SERIAL = 5,
    LIC_ACCESS = 6,
    LIC_PASS = 7,
};

struct TAdServerListGC : public TObject {
    explicit TAdServerListGC(TObject* parent);
    ~TAdServerListGC() override;
    void run_task() override;

    void clear_widgets();
    void open_server_list(const char* notice = NULL);
    void open_manage_pick();
    void open_manage_actions(const char* notice = NULL);
    void open_delete_confirm();
    void open_license_menu(const char* notice = NULL);
    void open_keyboard_input(InputPurpose purpose, const char* prompt, const char* initial, u32 max_len);
    void update_keyboard_input();
    bool validate_input(InputPurpose purpose, const char* text) const;
    void commit_input(InputPurpose purpose, const char* text);
    void load_active_license();
    void save_draft_license(bool to_card_too, char* status_out, size_t status_cap);

    ScreenMode mode;
    InputPurpose input_purpose;
    bool done;

    TWindowMessage* message;
    TWindowMenu* menu;
    TWindowCallBack* callback_window;
    TAdSelectCurGC* select_cursor;
    TKeyBoardControl* keyboard;
    s32 kb_text_len;
    s32 kb_valid;
    s32 kb_prev_valid;

    uint32_t count;
    int32_t chosen_index;
    preburst_online_entry entries[list_max];
    char labels[list_max][label_max + 1];

    // Currently edited server preset.
    preburst_online_entry edit_entry;
    char edit_old_name[65];

    // License draft for LICENSE_MENU (serial kept in 10-digit decimal for display & editing).
    char lic_server_name[65];
    char lic_serial_dec[16];
    char lic_access[16];
    char lic_password[16];
};

TAdServerListGC::TAdServerListGC(TObject* parent)
    : TObject(parent), mode(ScreenMode::SERVER_LIST), input_purpose(InputPurpose::NONE), done(false), message(NULL),
      menu(NULL), callback_window(NULL), select_cursor(NULL), keyboard(NULL), kb_text_len(0), kb_valid(0),
      kb_prev_valid(0), count(0), chosen_index(-1) {
    m_name = "TAdServerListGC";
    memset(entries, 0, sizeof entries);
    memset(&edit_entry, 0, sizeof edit_entry);
    edit_old_name[0] = '\0';
    lic_server_name[0] = '\0';
    lic_serial_dec[0] = '\0';
    lic_access[0] = '\0';
    lic_password[0] = '\0';
    new TAdBackGC(this);
    new TAdBackTxtGC(this);
    open_server_list();
}

TAdServerListGC::~TAdServerListGC() { clear_widgets(); }

void TAdServerListGC::clear_widgets() {
    if (menu != NULL) {
        menu->queue_destruction();
        menu = NULL;
    }
    if (message != NULL) {
        message->queue_destruction();
        message = NULL;
    }
    if (callback_window != NULL) {
        callback_window->queue_destruction();
        callback_window = NULL;
    }
    if (select_cursor != NULL) {
        select_cursor->queue_destruction();
        select_cursor = NULL;
    }
    if (keyboard != NULL) {
        if (active_keyboard == keyboard)
            active_keyboard = NULL;
        keyboard->queue_destruction();
        keyboard = NULL;
    }
}

void TAdServerListGC::load_active_license() {
    lic_server_name[0] = '\0';
    if (chosen_index >= 0 && (uint32_t)chosen_index < count)
        snprintf(lic_server_name, sizeof lic_server_name, "%s", entries[chosen_index].name);
    else if (count > 0)
        snprintf(lic_server_name, sizeof lic_server_name, "%s", entries[0].name);

    preburst_license lic;
    memset(&lic, 0, sizeof lic);
    bool found = false;
    if (lic_server_name[0] != '\0' && preburst_online_get_license(lic_server_name, &lic) != 0)
        found = true;
    else if (preburst_memcard_get_license(&lic) != 0)
        found = true;

    if (found) {
        char dec[11] = "";
        preburst_online_serial_to_decimal(lic.serial, dec);
        snprintf(lic_serial_dec, sizeof lic_serial_dec, "%s", dec[0] ? dec : lic.serial);
        snprintf(lic_access, sizeof lic_access, "%s", lic.access_key);
        snprintf(lic_password, sizeof lic_password, "%s", lic.password);
    } else {
        lic_serial_dec[0] = '\0';
        lic_access[0] = '\0';
        lic_password[0] = '\0';
    }
}

void TAdServerListGC::save_draft_license(bool to_card_too, char* status_out, size_t status_cap) {
    preburst_license lic;
    memset(&lic, 0, sizeof lic);
    if (preburst_online_normalize_serial(lic_serial_dec, lic.serial) == 0) {
        snprintf(status_out, status_cap, "Enter a 10-digit decimal Serial first.");
        return;
    }
    if (!strip_and_validate_access_key(lic_access, lic.access_key)) {
        snprintf(status_out, status_cap, "Enter a 12-character Access Key first.");
        return;
    }
    if (!validate_password_text(lic_password)) {
        snprintf(status_out, status_cap, "Enter a 1-8 character Password first.");
        return;
    }
    snprintf(lic.password, sizeof lic.password, "%s", lic_password);
    char dec[11] = "";
    preburst_online_serial_to_decimal(lic.serial, dec);
    snprintf(lic_serial_dec, sizeof lic_serial_dec, "%s", dec);
    snprintf(lic_access, sizeof lic_access, "%s", lic.access_key);

    bool saved_srv = false;
    if (lic_server_name[0] != '\0')
        saved_srv = preburst_online_set_license(lic_server_name, &lic) > 0;
    const bool saved_mc = to_card_too && preburst_memcard_set_license(&lic) != 0;

    if (saved_srv && saved_mc)
        snprintf(status_out, status_cap, "Saved to server and GC Memory Card.");
    else if (saved_mc)
        snprintf(status_out, status_cap, "Saved to GC Memory Card.");
    else if (saved_srv)
        snprintf(status_out, status_cap, "Saved Hunter's License for %s.", lic_server_name);
    else
        snprintf(status_out, status_cap, "Add a server or load a Memory Card to save.");
}

void TAdServerListGC::open_server_list(const char* notice) {
    clear_widgets();
    mode = ScreenMode::SERVER_LIST;
    chosen_index = -1;
    count = preburst_online_list(entries, list_max, &chosen_index);

    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    if (notice != NULL && notice[0] != '\0') {
        message->append_line(notice, 1);
    } else if (count != 0) {
        message->append_line("Choose a server to connect,\nor manage presets and Hunter's License.", 1);
    } else {
        message->append_line("No servers saved yet.\nSelect Add server to configure one.", 1);
    }

    const s32 extras = count > 0 ? 3 : 2;
    menu = create_titled_window_menu(&menu_pos, (s32)count + extras, "SERVER", local_client_id);
    for (uint32_t i = 0; i < count; ++i) {
        char address[sizeof entries[i].host + 8];
        snprintf(address, sizeof address, "%s:%u", entries[i].host, (unsigned)entries[i].port);
        if (strcmp(address, entries[i].name) == 0 || strchr(entries[i].name, ':') != NULL ||
            strcmp(entries[i].host, entries[i].name) == 0)
            snprintf(labels[i], sizeof labels[i], "%s", entries[i].name);
        else
            snprintf(labels[i], sizeof labels[i], "%s  %s", entries[i].name, address);
        menu->add_text_entry(labels[i], 6, (s32)i);
    }
    menu->add_text_entry("Add server", 6, val_add_server);
    if (count > 0)
        menu->add_text_entry("Edit / Delete server", 6, val_manage_servers);
    menu->add_text_entry("Hunter's License", 6, val_hunters_license);
    menu->update_layout_height(menu_width);
    if (chosen_index >= 0)
        menu->set_selected_index((s16)chosen_index);
}

void TAdServerListGC::open_manage_pick() {
    clear_widgets();
    chosen_index = -1;
    count = preburst_online_list(entries, list_max, &chosen_index);
    if (count == 0) {
        open_server_list();
        return;
    }
    if (count == 1) {
        edit_entry = entries[0];
        snprintf(edit_old_name, sizeof edit_old_name, "%s", entries[0].name);
        open_manage_actions();
        return;
    }
    mode = ScreenMode::MANAGE_PICK;
    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    message->append_line("Choose a server preset to edit or delete.", 1);
    menu = create_titled_window_menu(&menu_pos, (s32)count + 1, "EDIT SERVER", local_client_id);
    for (uint32_t i = 0; i < count; ++i) {
        snprintf(labels[i], sizeof labels[i], "%s  %s:%u", entries[i].name, entries[i].host, (unsigned)entries[i].port);
        menu->add_text_entry(labels[i], 6, (s32)i);
    }
    menu->add_text_entry("Back", 6, val_back);
    menu->update_layout_height(menu_width);
    if (chosen_index >= 0)
        menu->set_selected_index((s16)chosen_index);
}

void TAdServerListGC::open_manage_actions(const char* notice) {
    clear_widgets();
    mode = ScreenMode::MANAGE_ACTIONS;
    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    char info[256];
    const char* lic_str = edit_entry.license_mode == PREBURST_LICENSE_SAVE ? "Memory Card" : "Server File";
    if (notice != NULL && notice[0] != '\0')
        snprintf(info, sizeof info, "%s\n%s (%s:%u)", notice, edit_entry.name, edit_entry.host,
                 (unsigned)edit_entry.port);
    else
        snprintf(info, sizeof info, "Server: %s\nAddress: %s:%u   License: %s", edit_entry.name, edit_entry.host,
                 (unsigned)edit_entry.port, lic_str);
    message->append_line(info, 1);

    menu = create_titled_window_menu(&menu_pos, 5, "EDIT SERVER", local_client_id);
    menu->add_text_entry("Edit nickname", 6, val_edit_nick);
    menu->add_text_entry("Edit address (host:port)", 6, val_edit_addr);
    snprintf(labels[0], sizeof labels[0], "License source: %s", lic_str);
    menu->add_text_entry(labels[0], 6, val_toggle_lic_mode);
    menu->add_text_entry("Delete server", 6, val_delete_server);
    menu->add_text_entry("Back", 6, val_back);
    menu->update_layout_height(menu_width);
}

void TAdServerListGC::open_delete_confirm() {
    clear_widgets();
    mode = ScreenMode::DELETE_CONFIRM;
    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    char prompt[160];
    snprintf(prompt, sizeof prompt, "Delete server preset\n%s?", edit_old_name);
    message->append_line(prompt, 1);
    menu = create_titled_window_menu(&menu_pos, 2, "DELETE", local_client_id);
    menu->add_text_entry("No", 6, val_del_no);
    menu->add_text_entry("Yes", 6, val_del_yes);
    menu->update_layout_height(menu_width);
}

void TAdServerListGC::open_license_menu(const char* notice) {
    clear_widgets();
    mode = ScreenMode::LICENSE_MENU;
    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    char info[256];
    const char* target = lic_server_name[0] ? lic_server_name : "Memory Card";
    const char* ser = lic_serial_dec[0] ? lic_serial_dec : "(not set)";
    const char* ak = lic_access[0] ? lic_access : "(not set)";
    const char* pw = lic_password[0] ? lic_password : "(not set)";
    if (notice != NULL && notice[0] != '\0')
        snprintf(info, sizeof info, "%s\nSN: %s  AK: %s  PW: %s", notice, ser, ak, pw);
    else
        snprintf(info, sizeof info, "License (%s)\nSN: %s  AK: %s\nPassword: %s", target, ser, ak, pw);
    message->append_line(info, 1);

    menu = create_titled_window_menu(&menu_pos, 6, "HUNTER'S LICENSE", local_client_id);
    menu->add_text_entry("Edit Serial Number (10 digits)", 6, val_lic_edit_serial);
    menu->add_text_entry("Edit Access Key (12 chars)", 6, val_lic_edit_access);
    menu->add_text_entry("Edit Password (1-8 chars)", 6, val_lic_edit_pass);
    menu->add_text_entry("Generate random license", 6, val_lic_generate);
    menu->add_text_entry("Save to GC Memory Card", 6, val_lic_save_card);
    menu->add_text_entry("Back", 6, val_back);
    menu->update_layout_height(menu_width);
}

void TAdServerListGC::open_keyboard_input(InputPurpose purpose, const char* prompt, const char* initial, u32 max_len) {
    clear_widgets();
    mode = ScreenMode::KEYBOARD_INPUT;
    input_purpose = purpose;
    kb_valid = 0;
    kb_prev_valid = 0;

    message = create_message_window_for_size((NJS_POINT2*)kb_msg_pos, (NJS_POINT2*)kb_msg_size);
    message->append_line(prompt, 1);
    callback_window = TAdEnterSerialAccessGC::create_callback(&kb_cb_pos, &kb_cb_size, render_text_input);
    NJS_POINT2 cursor_start = {kb_cursor_pos[0].x, kb_cursor_pos[0].y};
    select_cursor = new TAdSelectCurGC(tl_clipout, &cursor_start, const_cast<NJS_POINT2*>(&kb_cursor_size));
    select_cursor->reset_entries();
    select_cursor->append_entry(const_cast<TAdEnterBaseGC::Position*>(&kb_cursor_pos[0]));
    select_cursor->lock_navigation();

    keyboard = new TKeyBoardControl(this, max_len, 0, 0, local_client_id);
    keyboard->set_sub_position((u8*)kb_sub_pos);
    if (initial != NULL && initial[0] != '\0')
        keyboard->set_text(initial);
    active_keyboard = keyboard;
    kb_text_len = initial != NULL ? (s32)strlen(initial) : 0;
}

bool TAdServerListGC::validate_input(InputPurpose purpose, const char* text) const {
    switch (purpose) {
    case InputPurpose::ADD_NICK:
    case InputPurpose::EDIT_NICK: return text[0] != '\0' && strlen(text) <= 31;
    case InputPurpose::ADD_ADDR:
    case InputPurpose::EDIT_ADDR: return preburst_online_address_valid(text) != 0;
    case InputPurpose::LIC_SERIAL: {
        char hex[9];
        return preburst_online_normalize_serial(text, hex) != 0;
    }
    case InputPurpose::LIC_ACCESS: {
        char norm[13];
        return strip_and_validate_access_key(text, norm);
    }
    case InputPurpose::LIC_PASS: return validate_password_text(text);
    default: return false;
    }
}

void TAdServerListGC::commit_input(InputPurpose purpose, const char* text) {
    switch (purpose) {
    case InputPurpose::ADD_NICK:
        snprintf(edit_entry.name, sizeof edit_entry.name, "%s", text);
        open_keyboard_input(InputPurpose::ADD_ADDR, "Enter the server address (host or IP,\nand :port if not 9103).",
                            "", 31);
        return;
    case InputPurpose::ADD_ADDR: {
        char host[256];
        uint16_t port = 9103;
        if (parse_host_port(text, host, sizeof host, &port)) {
            snprintf(edit_entry.host, sizeof edit_entry.host, "%s", host);
            edit_entry.port = port;
            edit_entry.license_mode = PREBURST_LICENSE_MADE;
            const int32_t res = preburst_online_save_entry(NULL, &edit_entry);
            if (res == 1) {
                char msg[128];
                snprintf(msg, sizeof msg, "Added server %s (%s:%u).", edit_entry.name, edit_entry.host,
                         (unsigned)edit_entry.port);
                open_server_list(msg);
                return;
            }
            if (res == -2) {
                open_server_list("A server with that nickname already exists.");
                return;
            }
        }
        open_server_list("Could not save server preset.");
        return;
    }
    case InputPurpose::EDIT_NICK: {
        preburst_online_entry updated = edit_entry;
        snprintf(updated.name, sizeof updated.name, "%s", text);
        const int32_t res = preburst_online_save_entry(edit_old_name, &updated);
        if (res == 1) {
            edit_entry = updated;
            snprintf(edit_old_name, sizeof edit_old_name, "%s", updated.name);
            open_manage_actions("Updated nickname.");
        } else if (res == -2) {
            open_manage_actions("That nickname is already used.");
        } else {
            open_manage_actions("Could not update nickname.");
        }
        return;
    }
    case InputPurpose::EDIT_ADDR: {
        char host[256];
        uint16_t port = 9103;
        if (parse_host_port(text, host, sizeof host, &port)) {
            preburst_online_entry updated = edit_entry;
            snprintf(updated.host, sizeof updated.host, "%s", host);
            updated.port = port;
            if (preburst_online_save_entry(edit_old_name, &updated) == 1) {
                edit_entry = updated;
                open_manage_actions("Updated server address.");
                return;
            }
        }
        open_manage_actions("Could not update server address.");
        return;
    }
    case InputPurpose::LIC_SERIAL: {
        char hex[9];
        if (preburst_online_normalize_serial(text, hex) != 0) {
            char dec[11] = "";
            preburst_online_serial_to_decimal(hex, dec);
            snprintf(lic_serial_dec, sizeof lic_serial_dec, "%s", dec);
            char status[128] = "Updated Serial Number.";
            if (lic_access[0] && lic_password[0])
                save_draft_license(true, status, sizeof status);
            open_license_menu(status);
            return;
        }
        open_license_menu("Invalid Serial Number.");
        return;
    }
    case InputPurpose::LIC_ACCESS: {
        char norm[13];
        if (strip_and_validate_access_key(text, norm)) {
            snprintf(lic_access, sizeof lic_access, "%s", norm);
            char status[128] = "Updated Access Key.";
            if (lic_serial_dec[0] && lic_password[0])
                save_draft_license(true, status, sizeof status);
            open_license_menu(status);
            return;
        }
        open_license_menu("Invalid Access Key.");
        return;
    }
    case InputPurpose::LIC_PASS: {
        if (validate_password_text(text)) {
            snprintf(lic_password, sizeof lic_password, "%s", text);
            char status[128] = "Updated Password.";
            if (lic_serial_dec[0] && lic_access[0])
                save_draft_license(true, status, sizeof status);
            open_license_menu(status);
            return;
        }
        open_license_menu("Invalid Password.");
        return;
    }
    default: open_server_list(); return;
    }
}

void TAdServerListGC::update_keyboard_input() {
    if (keyboard == NULL)
        return;
    password_screen_status_line_position[0].x = 320.0f - (f32)(calc_text_width(get_localized_text_entry(23, 4)) >> 1);
    password_screen_status_line_position[0].y = 250.0f;
    char* text = keyboard->realloc_buffer();
    if ((kb_text_len == 0 && pressed_b()) || keyboard->is_cancelled()) {
        delete[] text;
        const InputPurpose p = input_purpose;
        if (p == InputPurpose::EDIT_NICK || p == InputPurpose::EDIT_ADDR)
            open_manage_actions();
        else if (p == InputPurpose::LIC_SERIAL || p == InputPurpose::LIC_ACCESS || p == InputPurpose::LIC_PASS)
            open_license_menu();
        else
            open_server_list();
        return;
    }
    kb_prev_valid = kb_valid;
    if (keyboard->is_confirmed()) {
        if (pressed_b()) {
            keyboard->clear_keyboard_flag60_bit1();
            kb_valid = 0;
            if (select_cursor != NULL)
                select_cursor->lock_navigation();
        } else if (!validate_input(input_purpose, text)) {
            keyboard->clear_keyboard_flag60_bit1();
            play_sound_effect(0x53F06, 0, 0, 0);
        } else {
            kb_valid = 1;
            if (select_cursor != NULL)
                select_cursor->request_navigation_unlock();
        }
    } else {
        kb_valid = 0;
        if (select_cursor != NULL)
            select_cursor->lock_navigation();
    }
    if (kb_prev_valid != kb_valid && select_cursor != NULL) {
        select_cursor->reset_entries();
        select_cursor->append_entry(const_cast<TAdEnterBaseGC::Position*>(&kb_cursor_pos[kb_valid != 0 ? 1 : 0]));
    }
    if (select_cursor != NULL && select_cursor->confirmation_result() == 1 && keyboard->is_confirmed()) {
        char committed[64];
        snprintf(committed, sizeof committed, "%s", text);
        delete[] text;
        commit_input(input_purpose, committed);
        return;
    }
    kb_text_len = (s32)strlen(text);
    delete[] text;
}

void TAdServerListGC::run_task() {
    if (done)
        return;
    if (mode == ScreenMode::KEYBOARD_INPUT) {
        update_keyboard_input();
        return;
    }
    if (menu == NULL)
        return;

    if (menu->is_cancelled()) {
        switch (mode) {
        case ScreenMode::SERVER_LIST:
            done = true;
            clear_widgets();
            TAdMultiChgGameModeGC::open_lic_agreement_scene();
            return;
        case ScreenMode::MANAGE_PICK:
        case ScreenMode::MANAGE_ACTIONS:
        case ScreenMode::LICENSE_MENU: open_server_list(); return;
        case ScreenMode::DELETE_CONFIRM: open_manage_actions(); return;
        default: return;
        }
    }

    if (!menu->is_decided())
        return;
    const s32 value = menu->get_selected_value();

    switch (mode) {
    case ScreenMode::SERVER_LIST:
        if (value == val_add_server) {
            memset(&edit_entry, 0, sizeof edit_entry);
            edit_entry.port = 9103;
            edit_entry.license_mode = PREBURST_LICENSE_MADE;
            edit_old_name[0] = '\0';
            open_keyboard_input(InputPurpose::ADD_NICK,
                                "Enter a nickname for this server\n(e.g. Schthack or Sylverant).", "", 31);
            return;
        }
        if (value == val_manage_servers) {
            open_manage_pick();
            return;
        }
        if (value == val_hunters_license) {
            load_active_license();
            open_license_menu();
            return;
        }
        if (value >= 0 && (uint32_t)value < count)
            preburst_online_choose(entries[value].name);
        done = true;
        clear_widgets();
        connect_chosen();
        return;

    case ScreenMode::MANAGE_PICK:
        if (value == val_back) {
            open_server_list();
            return;
        }
        if (value >= 0 && (uint32_t)value < count) {
            edit_entry = entries[value];
            snprintf(edit_old_name, sizeof edit_old_name, "%s", entries[value].name);
            open_manage_actions();
        }
        return;

    case ScreenMode::MANAGE_ACTIONS:
        if (value == val_edit_nick) {
            open_keyboard_input(InputPurpose::EDIT_NICK, "Enter a new nickname for this server.", edit_entry.name, 31);
            return;
        }
        if (value == val_edit_addr) {
            char addr[300];
            snprintf(addr, sizeof addr, "%s:%u", edit_entry.host, (unsigned)edit_entry.port);
            open_keyboard_input(InputPurpose::EDIT_ADDR,
                                "Enter the server address (host or IP,\nand :port if not 9103).", addr, 31);
            return;
        }
        if (value == val_toggle_lic_mode) {
            edit_entry.license_mode =
                edit_entry.license_mode == PREBURST_LICENSE_SAVE ? PREBURST_LICENSE_MADE : PREBURST_LICENSE_SAVE;
            (void)preburst_online_save_entry(edit_old_name, &edit_entry);
            open_manage_actions("Updated license source.");
            return;
        }
        if (value == val_delete_server) {
            open_delete_confirm();
            return;
        }
        open_server_list();
        return;

    case ScreenMode::DELETE_CONFIRM:
        if (value == val_del_yes) {
            if (preburst_online_delete_entry(edit_old_name) != 0)
                open_server_list("Deleted server preset.");
            else
                open_manage_actions("Could not delete server preset.");
        } else {
            open_manage_actions();
        }
        return;

    case ScreenMode::LICENSE_MENU:
        if (value == val_lic_edit_serial) {
            open_keyboard_input(InputPurpose::LIC_SERIAL,
                                "Enter 10-digit decimal Serial Number\n(e.g. 0123456789, Schthack / GC format).",
                                lic_serial_dec, 12);
            return;
        }
        if (value == val_lic_edit_access) {
            open_keyboard_input(InputPurpose::LIC_ACCESS, "Enter 12-character Access Key\n(letters and digits).",
                                lic_access, 14);
            return;
        }
        if (value == val_lic_edit_pass) {
            open_keyboard_input(InputPurpose::LIC_PASS, "Enter login Password\n(1 to 8 letters or digits).",
                                lic_password, 8);
            return;
        }
        if (value == val_lic_generate) {
            preburst_license fresh;
            (void)preburst_online_generate_license(lic_server_name[0] ? lic_server_name : NULL, &fresh);
            char dec[11] = "";
            preburst_online_serial_to_decimal(fresh.serial, dec);
            snprintf(lic_serial_dec, sizeof lic_serial_dec, "%s", dec);
            snprintf(lic_access, sizeof lic_access, "%s", fresh.access_key);
            snprintf(lic_password, sizeof lic_password, "%s", fresh.password);
            (void)preburst_memcard_set_license(&fresh);
            open_license_menu("Generated new Hunter's License.");
            return;
        }
        if (value == val_lic_save_card) {
            char status[128];
            save_draft_license(true, status, sizeof status);
            open_license_menu(status);
            return;
        }
        open_server_list();
        return;

    default: return;
    }
}

// Legacy state 31 entry point (kept for create_mode_scene's switch): delegates straight to TAdServerListGC.
struct TAdServerAddGC : public TAdServerListGC {
    explicit TAdServerAddGC(TObject* parent) : TAdServerListGC(parent) {}
};

} // namespace

TObject* preburst_server_list_scene(TObject* parent) { return new TAdServerListGC(parent); }

TObject* preburst_server_add_scene(TObject* parent) { return new TAdServerAddGC(parent); }

extern "C" int32_t preburst_memcard_get_license(preburst_license* out) {
    if (out == NULL)
        return 0;
    memset(out, 0, sizeof(*out));
    CharacterFile* instance = TAdSinglePlyChrSelectGC::get_instance();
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

extern "C" int32_t preburst_memcard_set_license(const preburst_license* in) {
    if (in == NULL)
        return 0;
    CharacterFile* instance = TAdSinglePlyChrSelectGC::get_instance();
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
