// SPDX-License-Identifier: GPL-3.0-or-later
// Online game server selection scene (docs/architecture.md, Online play):
// Keeps PSO's live animated blue holographic grid/code backdrop (TAdBackGC + TAdBackTxtGC) running behind the screen.
// - In desktop windowed play (preburst_ui_available() != 0), opens the PSO-themed RmlUi Network & Hunter's License
//   modal (seam/online_ui.cpp) with full mouse, keyboard, copy/paste, and controller + OSK support.
// - When RmlUi is disabled (console builds such as Dreamcast with SONAR_WITH_UI=OFF, or headless runs), presents a
//   complete native PSO TWindowMenu / TWindowMessage / TKeyBoardControl server manager supporting server selection,
//   adding new host:port entries, deleting servers, and viewing/regenerating Hunter's Licenses with zero RmlUi RAM.
#include "online_scenes.h"

#include <stdio.h>
#include <string.h>

#include "preburst_seam.h"

#include "pso/network/client_id.h"
#include "pso/system/MainPhase.h"
#include "pso/system/SoundEffect.h"
#include "pso/system/save/CharacterFile.h"
#include "pso/ui/keyboard/SystemBootInit.h"
#include "pso/ui/keyboard/TKeyBoardControl.h"
#include "pso/ui/frontend/TAdBackGC.h"
#include "pso/ui/frontend/TAdBackTxtGC.h"
#include "pso/ui/frontend/TAdEnterPasswordGC.h"
#include "pso/ui/frontend/TAdEnterSerialAccessGC.h"
#include "pso/ui/frontend/TAdMultiChgGameModeGC.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"
#include "pso/ui/window/TWindowMenu.h"
#include "pso/ui/window/TWindowMessage.h"

extern s32 multi_chg_game_mode_state;
extern s32 game_mode_scene_change_state;

namespace {

constexpr uint32_t list_max = 8;
constexpr size_t label_max = 72;

constexpr s32 action_add_server = 1000;
constexpr s32 action_manage_server = 1001;
constexpr s32 action_back = -1;

constexpr s32 manage_connect = 1;
constexpr s32 manage_license = 2;
constexpr s32 manage_delete = 3;
constexpr s32 manage_back = 4;

constexpr s32 license_generate = 1;
constexpr s32 license_back = 2;

const f32 msg_pos[2] = {46.0f, 84.0f};
const f32 msg_size[2] = {548.0f, 110.0f};
const NJS_POINT2 menu_pos = {85.0f, 208.0f};
const NJS_POINT2 kb_pos = {96.0f, 212.0f};
constexpr f32 menu_width = 470.0f;

void open_mode_scene(s32 state) {
    TAdMultiChgGameModeGC::sync_mode_state();
    multi_chg_game_mode_state = state;
    game_mode_scene_change_state = 1;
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

struct TAdServerListGC : public TObject {
    enum Mode { mode_list = 0, mode_add = 1, mode_manage = 2, mode_license = 3 };

    explicit TAdServerListGC(TObject* parent);
    ~TAdServerListGC() override;
    void run_task() override;

    void open_native_list(const char* status = NULL);
    void open_native_add(const char* status = NULL);
    void open_native_manage(uint32_t index);
    void open_native_license(const char* status = NULL);
    void clear_native();

    bool use_rmlui;
    bool done;
    Mode mode;
    TWindowMessage* message;
    TWindowMenu* menu;
    TKeyBoardControl* keyboard;
    uint32_t count;
    int32_t chosen_index;
    uint32_t managed_index;
    preburst_online_choice servers[list_max];
    char labels[list_max][label_max + 1];
};

TAdServerListGC::TAdServerListGC(TObject* parent)
    : TObject(parent), use_rmlui(preburst_ui_available() != 0), done(false), mode(mode_list), message(NULL), menu(NULL),
      keyboard(NULL), count(0), chosen_index(-1), managed_index(0) {
    m_name = "TAdServerListGC";
    memset(servers, 0, sizeof servers);
    new TAdBackGC(this);
    new TAdBackTxtGC(this);
    if (use_rmlui) {
        preburst_ui_open_online_connect();
    } else {
        open_native_list();
    }
}

TAdServerListGC::~TAdServerListGC() { clear_native(); }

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

void TAdServerListGC::open_native_list(const char* status) {
    clear_native();
    mode = mode_list;
    chosen_index = -1;
    count = preburst_online_servers(servers, list_max, &chosen_index);

    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    if (status != NULL && status[0] != '\0')
        message->append_line(status, 1);
    else if (count != 0)
        message->append_line("Choose a server to connect, or add/manage servers.", 1);
    else
        message->append_line("No servers configured. Select Add Server to enter host:port.", 1);

    const s32 extras = count > 0 ? 3 : 2;
    menu = create_titled_window_menu(&menu_pos, (s32)count + extras, "SERVER", local_client_id);
    for (uint32_t i = 0; i < count; ++i) {
        char address[sizeof servers[i].host + 8];
        snprintf(address, sizeof address, "%s:%u", servers[i].host, (unsigned)servers[i].port);
        if (strcmp(address, servers[i].name) == 0 || strchr(servers[i].name, ':') != NULL ||
            strcmp(servers[i].host, servers[i].name) == 0)
            snprintf(labels[i], sizeof labels[i], "%s", servers[i].name);
        else
            snprintf(labels[i], sizeof labels[i], "%s  %s", servers[i].name, address);
        menu->add_text_entry(labels[i], 6, (s32)i);
    }
    menu->add_text_entry("Add Server...", 6, action_add_server);
    if (count > 0)
        menu->add_text_entry("Manage / Hunter's License...", 6, action_manage_server);
    menu->add_text_entry("Back", 6, action_back);
    menu->update_layout_height(menu_width);
    if (chosen_index >= 0 && (uint32_t)chosen_index < count)
        menu->set_selected_index((s16)chosen_index);
}

void TAdServerListGC::open_native_add(const char* status) {
    clear_native();
    mode = mode_add;
    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    message->append_line("Enter server address (host or host:port).", 1);
    if (status != NULL && status[0] != '\0')
        message->append_line(status, 1);
    keyboard = new TKeyBoardControl(this, 64, 1, 2, local_client_id);
    if (keyboard != NULL) {
        NJS_POINT2 pos = kb_pos;
        keyboard->set_position(&pos);
    }
}

void TAdServerListGC::open_native_manage(uint32_t index) {
    clear_native();
    if (index >= count) {
        open_native_list();
        return;
    }
    mode = mode_manage;
    managed_index = index;
    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    char line[128];
    snprintf(line, sizeof line, "Server: %s (%s:%u)", servers[index].name, servers[index].host,
             (unsigned)servers[index].port);
    message->append_line(line, 1);

    menu = create_titled_window_menu(&menu_pos, 4, "SERVER OPTIONS", local_client_id);
    menu->add_text_entry("Connect", 6, manage_connect);
    menu->add_text_entry("Hunter's License", 6, manage_license);
    menu->add_text_entry("Delete Server", 6, manage_delete);
    menu->add_text_entry("Back", 6, manage_back);
    menu->update_layout_height(menu_width);
}

void TAdServerListGC::open_native_license(const char* status) {
    clear_native();
    if (managed_index >= count) {
        open_native_list();
        return;
    }
    mode = mode_license;
    preburst_license lic;
    memset(&lic, 0, sizeof lic);
    const int32_t has_lic = preburst_online_get_license(servers[managed_index].name, &lic);
    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    if (status != NULL && status[0] != '\0')
        message->append_line(status, 1);
    if (has_lic != 0) {
        char dec[11];
        char line1[96];
        char line2[96];
        preburst_online_serial_to_decimal(lic.serial, dec);
        snprintf(line1, sizeof line1, "SN: %s (%s)  AK: %s", dec, lic.serial, lic.access_key);
        snprintf(line2, sizeof line2, "Server: %s  PW: %s", servers[managed_index].name,
                 lic.password[0] ? lic.password : "(none)");
        message->append_line(line1, 1);
        message->append_line(line2, 1);
    } else {
        message->append_line("No Hunter's License stored for this server.", 1);
        message->append_line("Select Generate New to create one.", 1);
    }
    memset(&lic, 0, sizeof lic);

    menu = create_titled_window_menu(&menu_pos, 2, "HUNTER'S LICENSE", local_client_id);
    menu->add_text_entry("Generate New License", 6, license_generate);
    menu->add_text_entry("Back", 6, license_back);
    menu->update_layout_height(menu_width);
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

    if (mode == mode_add) {
        if (keyboard == NULL) {
            open_native_list();
            return;
        }
        if (keyboard->is_cancelled()) {
            open_native_list();
            return;
        }
        if (!keyboard->is_confirmed())
            return;
        char* text = keyboard->realloc_buffer();
        const int32_t valid = text != NULL && preburst_online_address_valid(text) != 0;
        if (valid) {
            if (preburst_online_add(text) != 0) {
                delete[] text;
                open_native_list("Server added.");
            } else {
                delete[] text;
                open_native_add("Could not save server.");
            }
        } else {
            delete[] text;
            play_sound_effect(0x53F06, 0, 0, 0);
            open_native_add("Invalid address. Use host or host:port.");
        }
        return;
    }

    if (menu == NULL)
        return;

    if (mode == mode_license) {
        if (menu->is_cancelled()) {
            open_native_manage(managed_index);
            return;
        }
        if (!menu->is_decided())
            return;
        if (menu->get_selected_value() == license_generate) {
            preburst_license lic;
            memset(&lic, 0, sizeof lic);
            if (preburst_online_generate_license(servers[managed_index].name, &lic) != 0)
                open_native_license("Generated new Hunter's License.");
            else
                open_native_license("Could not generate license.");
            memset(&lic, 0, sizeof lic);
            return;
        }
        open_native_manage(managed_index);
        return;
    }

    if (mode == mode_manage) {
        if (menu->is_cancelled()) {
            open_native_list();
            return;
        }
        if (!menu->is_decided())
            return;
        const s32 value = menu->get_selected_value();
        if (value == manage_connect) {
            preburst_online_choose(servers[managed_index].name);
            done = true;
            clear_native();
            connect_chosen();
        } else if (value == manage_license) {
            open_native_license();
        } else if (value == manage_delete) {
            preburst_online_delete_entry(servers[managed_index].name);
            open_native_list("Server deleted.");
        } else {
            open_native_list();
        }
        return;
    }

    if (menu->is_cancelled()) {
        done = true;
        clear_native();
        TAdMultiChgGameModeGC::open_lic_agreement_scene();
        return;
    }
    if (!menu->is_decided())
        return;
    const s32 value = menu->get_selected_value();
    if (value == action_add_server) {
        open_native_add();
        return;
    }
    if (value == action_manage_server) {
        const uint32_t target = (chosen_index >= 0 && (uint32_t)chosen_index < count) ? (uint32_t)chosen_index : 0u;
        open_native_manage(target);
        return;
    }
    if (value < 0 || (uint32_t)value >= count) {
        done = true;
        clear_native();
        TAdMultiChgGameModeGC::open_lic_agreement_scene();
        return;
    }
    preburst_online_choose(servers[value].name);
    done = true;
    clear_native();
    connect_chosen();
}

struct TAdServerAddGC : public TAdServerListGC {
    explicit TAdServerAddGC(TObject* parent) : TAdServerListGC(parent) {
        if (!use_rmlui)
            open_native_add();
    }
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
