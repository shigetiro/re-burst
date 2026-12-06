// SPDX-License-Identifier: GPL-3.0-or-later
// Online game server selection scene (docs/architecture.md, Online play):
// Keeps PSO's live animated blue holographic grid/code backdrop (TAdBackGC + TAdBackTxtGC) running behind the screen.
// - In windowed play (preburst_ui_available() != 0), opens the PSO-themed RmlUi Network & Hunter's License modal
//   (seam/online_ui.cpp) with full mouse, keyboard, copy/paste, and controller + OSK support.
// - In headless / deterministic runs without RmlUi (tests/online_test.py with online_input.txt), falls back to a lean
//   native PSO TWindowMenu server list so scripted controller presses connect identically.
#include "online_scenes.h"

#include <stdio.h>
#include <string.h>

#include "preburst_seam.h"

#include "pso/network/client_id.h"
#include "pso/system/MainPhase.h"
#include "pso/system/SoundEffect.h"
#include "pso/system/save/CharacterFile.h"
#include "pso/ui/keyboard/SystemBootInit.h"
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

const f32 msg_pos[2] = {46.0f, 110.0f};
const f32 msg_size[2] = {548.0f, 90.0f};
const NJS_POINT2 menu_pos = {85.0f, 220.0f};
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
    explicit TAdServerListGC(TObject* parent);
    ~TAdServerListGC() override;
    void run_task() override;

    void open_native_list();
    void clear_native();

    bool use_rmlui;
    bool done;
    TWindowMessage* message;
    TWindowMenu* menu;
    uint32_t count;
    int32_t chosen_index;
    preburst_online_choice servers[list_max];
    char labels[list_max][label_max + 1];
};

TAdServerListGC::TAdServerListGC(TObject* parent)
    : TObject(parent), use_rmlui(preburst_ui_available() != 0), done(false), message(NULL), menu(NULL), count(0),
      chosen_index(-1) {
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
    if (menu != NULL) {
        menu->queue_destruction();
        menu = NULL;
    }
    if (message != NULL) {
        message->queue_destruction();
        message = NULL;
    }
}

void TAdServerListGC::open_native_list() {
    clear_native();
    chosen_index = -1;
    count = preburst_online_servers(servers, list_max, &chosen_index);

    message = create_message_window_for_size((NJS_POINT2*)msg_pos, (NJS_POINT2*)msg_size);
    if (count != 0)
        message->append_line("Choose the server to connect to.", 1);
    else
        message->append_line("No servers are configured in servers.toml.", 1);

    menu = create_titled_window_menu(&menu_pos, (s32)(count > 0 ? count : 1), "SERVER", local_client_id);
    if (count == 0) {
        menu->add_text_entry("Back", 6, -1);
    } else {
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
    }
    menu->update_layout_height(menu_width);
    if (chosen_index >= 0)
        menu->set_selected_index((s16)chosen_index);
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

    if (menu == NULL)
        return;
    if (menu->is_cancelled()) {
        done = true;
        clear_native();
        TAdMultiChgGameModeGC::open_lic_agreement_scene();
        return;
    }
    if (!menu->is_decided())
        return;
    const s32 value = menu->get_selected_value();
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
