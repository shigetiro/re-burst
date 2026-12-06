// SPDX-License-Identifier: GPL-3.0-or-later
// The server list of the game's online flow (docs/architecture.md, Online play): after the license agreement, where
// the console asked for the network's password and then the Hunter's License, the port lists the servers to connect
// to, servers.toml's and the chosen one (preburst_online_servers), with "Add a server" last. A picks one: it is
// chosen (port.online.server, which the port's settings save) and the game connects with its license, as
// open_enter_serial_access_scene's override did before (preburst_online_license; the game's own screens when its entry
// takes the character's license). "Add a server" opens the game's own keyboard for an address, as its PPP password's
// screen does (TAdEnterPPPPassGC), unmasked and checked as an address: confirmed, it is saved to servers.toml and
// chosen, and the list opens again with it. B goes back: from the list to the license agreement, as the PPP
// password's screen does, and from an empty address to the list. The scenes are the game's own pieces (TAdBackGC,
// TAdBackTxtGC, a message window, a titled TWindowMenu, TAdEnterBaseGC's cursor and callback window, TKeyBoardControl)
// in the console's layout; create_mode_scene's override makes them as its states 30 and 31.
//
// The game's keyboard takes the pad, as on the console: a host's keyboard reaches the game only as the pad's
// (override/poll_keyboard_port.c has no keyboard on the serial bus). It reads the game's data, so it links only with
// the game.
#include "online_scenes.h"

#include <stdio.h>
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

// TAdMultiChgGameModeGC_Scenes.cpp's scene state, which its open_*_scene functions set.
extern s32 multi_chg_game_mode_state;
extern s32 game_mode_scene_change_state;

namespace {

// The servers the list shows, and the value of its last entry, "Add a server".
constexpr uint32_t list_max = 8;
constexpr s32 add_value = 0x100;
// A label: the name, and the address when the name is not it.
constexpr size_t label_max = 72;

// The layout: the message window where the console's network screens put theirs (TAdEnterBaseGC's 46,110), less
// tall, and the menu below it.
const f32 list_message_position[2] = {46.0f, 110.0f};
const f32 list_message_size[2] = {548.0f, 90.0f};
const NJS_POINT2 list_menu_position = {85.0f, 220.0f};
constexpr f32 list_menu_width = 470.0f;

// The address's screen: TAdEnterBaseGC's message window, callback window and field (its mode 3, the PPP password's),
// and the keyboard where the PPP password's sits.
const f32 add_message_position[2] = {46.0f, 110.0f};
const f32 add_message_size[2] = {548.0f, 120.0f};
const NJS_POINT2 add_callback_position = {73.0f, 220.0f};
const NJS_POINT2 add_callback_size = {494.0f, 60.0f};
const TAdEnterBaseGC::Position add_cursor_positions[2] = {{87.0f, 231.0f}, {87.0f, 251.0f}};
const f32 add_keyboard_position[2] = {87.0f, 500.0f};
const NJS_POINT2 add_field_position = {87.0f, 230.0f};
const f32 add_field_size[2] = {466.0f, 18.0f};
constexpr u32 add_field_width = 31; // the host the game takes, with its port (preburst_online_server)

void open_mode_scene(s32 state) {
    TAdMultiChgGameModeGC::sync_mode_state();
    multi_chg_game_mode_state = state;
    game_mode_scene_change_state = 1;
}

bool pressed_b() {
    return test_pressed_buttons_packed(&controller_physical_port_bank.controllers[0], 2) ||
           test_controller_flag_4c_color(&controller_input_state.keyboard, 2);
}

// The chosen server's Hunter's License, filled as the game's serial, access key and password screens fill the
// character's, and the online phase asked for as the password's screen asks for it; with none (an entry that takes
// the character's own license, or one that cannot be read or made), the game's serial and access key screen opens.
void connect_chosen() {
    preburst_license license;
    if (preburst_online_license(&license) != 0) {
        TAdEnterSerialAccessGC::initialize_serial_input(license.serial);
        TAdEnterSerialAccessGC::set_access_key(license.access_key);
        TAdEnterPasswordGC::set_password(license.password);
        // Populate an empty GC Memory Card character record with the active license while preserving any imported
        // console license already on the card.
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
    void close_windows();

    TWindowMessage* message;
    TWindowMenu* menu;
    uint32_t count;
    bool done;
    bool using_overlay;
    preburst_online_choice choices[list_max];
    char labels[list_max][label_max + 1];
};

TAdServerListGC::TAdServerListGC(TObject* parent)
    : TObject(parent), message(NULL), menu(NULL), count(0), done(false), using_overlay(false) {
    m_name = "TAdServerListGC";
    new TAdBackGC(this);
    new TAdBackTxtGC(this);
    if (preburst_ui_available() != 0) {
        using_overlay = true;
        preburst_ui_open_online_connect();
        return;
    }
    int32_t chosen = -1;
    count = preburst_online_servers(choices, list_max, &chosen);
    message = create_message_window_for_size((NJS_POINT2*)list_message_position, (NJS_POINT2*)list_message_size);
    // Each message is one line added, broken by '\n' as the console's own texts are: flag 1 scrolls the window to the
    // line added last (TWindowMessage::append_line_colored), so a second line added would hide the first.
    if (count != 0) {
        message->append_line("Choose the server to connect to,\n"
                             "or add one by its address.",
                             1);
    } else {
        message->append_line("Add the server to connect to,\n"
                             "by its address.",
                             1);
    }
    menu = create_titled_window_menu(&list_menu_position, (s32)count + 1, "SERVER", local_client_id);
    for (uint32_t i = 0; i < count; i++) {
        char address[sizeof choices[i].host + 8];
        snprintf(address, sizeof address, "%s:%u", choices[i].host, (unsigned)choices[i].port);
        if (strcmp(address, choices[i].name) == 0 || strchr(choices[i].name, ':') != NULL ||
            strcmp(choices[i].host, choices[i].name) == 0)
            snprintf(labels[i], sizeof labels[i], "%s", choices[i].name);
        else
            snprintf(labels[i], sizeof labels[i], "%s  %s", choices[i].name, address);
        menu->add_text_entry(labels[i], 6, (s32)i);
    }
    menu->add_text_entry("Add a server", 6, add_value);
    menu->update_layout_height(list_menu_width);
    if (chosen >= 0)
        menu->set_selected_index((s16)chosen);
}

TAdServerListGC::~TAdServerListGC() {
    if (menu != NULL)
        menu->queue_destruction();
    if (message != NULL)
        message->queue_destruction();
}

void TAdServerListGC::close_windows() {
    if (menu != NULL) {
        menu->close();
        menu = NULL;
    }
    if (message != NULL) {
        message->close();
        message = NULL;
    }
}

void TAdServerListGC::run_task() {
    if (done)
        return;
    if (using_overlay) {
        const int32_t outcome = preburst_ui_online_connect_result();
        if (outcome == 0)
            return;
        done = true;
        if (outcome > 0)
            connect_chosen();
        else
            TAdMultiChgGameModeGC::open_lic_agreement_scene();
        return;
    }
    if (menu == NULL)
        return;
    if (menu->is_cancelled()) {
        done = true;
        close_windows();
        TAdMultiChgGameModeGC::open_lic_agreement_scene();
        return;
    }
    if (!menu->is_decided())
        return;
    const s32 value = menu->get_selected_value();
    done = true;
    close_windows();
    if (value == add_value) {
        open_mode_scene(preburst_server_add_state);
        return;
    }
    if (value >= 0 && (uint32_t)value < count)
        preburst_online_choose(choices[value].name);
    connect_chosen();
}

// The address's keyboard, which the callback window's drawing reads.
TKeyBoardControl* add_keyboard;

// TAdEnterBaseGC's render_entry_window for its mode 3, the address unmasked: the frame, the confirm line, the field,
// the text and its cursor.
void render_address(void* window, void* context) {
    WindowDrawContext* draw_context = (WindowDrawContext*)context;
    ((TWindowBase*)window)->draw_window_frame(draw_context);
    draw_menu_text_scaled(password_screen_status_line_position[0].x, password_screen_status_line_position[0].y, 0.8f,
                          get_localized_text_entry(23, 4), -1);
    if (add_keyboard == NULL)
        return;
    ChrSelPlateLayout layout;
    layout.width = add_field_size[0];
    layout.height = add_field_size[1];
    TAdPlyChrSelPlateGC plate(tl_clipout, &layout);
    NJS_COLOR white = {0xFF};
    draw_selection_plate(&plate, const_cast<NJS_POINT2*>(&add_field_position), white, 0);
    char* text = add_keyboard->realloc_buffer();
    char shown[64];
    snprintf(shown, sizeof shown, "%s", text);
    delete[] text;
    draw_menu_font_string_white(shown, add_field_position.x, add_field_position.y);
    s32 cursor = add_keyboard->get_cursor_position();
    const s32 length = (s32)strlen(shown);
    if (cursor < 0)
        cursor = 0;
    if (cursor > length)
        cursor = length;
    shown[cursor] = '\0';
    NJS_POINT2 at;
    at.x = add_field_position.x + (f32)calc_text_width(shown);
    at.y = add_field_position.y;
    draw_text_cursor(draw_context, &at);
}

// The address's screen, TAdEnterPPPPassGC's flow: open the windows and the keyboard, take the text until it is
// confirmed as an address and the cursor's confirm line is chosen, then close and go back to the list.
struct TAdServerAddGC : public TAdEnterBaseGC {
    explicit TAdServerAddGC(TObject* parent);
    ~TAdServerAddGC() override;
    void run_task() override;
    void open_keyboard();
    void update_input();
    void close_and_return();

    s32 state; // 0 open, 1 typing, 2 closing
    s32 text_length;
};

TAdServerAddGC::TAdServerAddGC(TObject* parent) : TAdEnterBaseGC(parent), state(0), text_length(0) {
    m_name = "TAdServerAddGC";
    reset(3);
    add_keyboard = NULL;
    create_parts();
}

TAdServerAddGC::~TAdServerAddGC() {
    if (add_keyboard != NULL) {
        add_keyboard->queue_destruction();
        add_keyboard = NULL;
    }
}

void TAdServerAddGC::open_keyboard() {
    TWindowMessage* window =
        create_message_window_for_size((NJS_POINT2*)add_message_position, (NJS_POINT2*)add_message_size);
    window->append_line("Enter the server's address: its host name\n"
                        "or IP address, and :port when it is not 9103.",
                        1);
    prompt_window = window;
    callback_window =
        TAdEnterSerialAccessGC::create_callback(&add_callback_position, &add_callback_size, render_address);
    if (select_cursor != NULL) {
        select_cursor->reset_entries();
        select_cursor->append_entry(&add_cursor_positions[0]);
        select_cursor->lock_navigation();
    }
    add_keyboard = new TKeyBoardControl(this, add_field_width, 0, 0, local_client_id);
    add_keyboard->set_sub_position((u8*)add_keyboard_position);
    state = 1;
}

void TAdServerAddGC::update_input() {
    char* text = add_keyboard->realloc_buffer();
    if (text_length == 0 && pressed_b()) {
        delete[] text;
        state = 2;
        return;
    }
    prev_input_valid = input_valid;
    if (add_keyboard->is_confirmed()) {
        if (pressed_b()) {
            add_keyboard->clear_keyboard_flag60_bit1();
            input_valid = 0;
            if (select_cursor != NULL)
                select_cursor->lock_navigation();
        } else if (preburst_online_address_valid(text) == 0) {
            add_keyboard->clear_keyboard_flag60_bit1();
            play_sound_effect(0x53F06, 0, 0, 0);
        } else {
            input_valid = 1;
            if (select_cursor != NULL)
                select_cursor->request_navigation_unlock();
        }
    } else {
        input_valid = 0;
        if (select_cursor != NULL)
            select_cursor->lock_navigation();
    }
    if (prev_input_valid != input_valid && select_cursor != NULL) {
        select_cursor->reset_entries();
        select_cursor->append_entry(&add_cursor_positions[input_valid != 0 ? 1 : 0]);
    }
    if (select_cursor != NULL && select_cursor->confirmation_result() == 1 && add_keyboard->is_confirmed()) {
        if (preburst_online_add(text) < 0)
            play_sound_effect(0x53F06, 0, 0, 0);
        state = 2;
    }
    text_length = (s32)strlen(text);
    delete[] text;
}

void TAdServerAddGC::close_and_return() {
    if (prompt_window != NULL) {
        prompt_window->close();
        prompt_window = NULL;
    }
    if (callback_window != NULL) {
        callback_window->close();
        callback_window = NULL;
    }
    if (add_keyboard != NULL) {
        add_keyboard->queue_destruction();
        add_keyboard = NULL;
    }
    close_delay_ticks++;
    if ((f32)close_delay_ticks > 5.5f) {
        state = 3;
        open_mode_scene(preburst_server_list_state);
    }
}

void TAdServerAddGC::run_task() {
    get_title_position(password_screen_status_line_position);
    switch (state) {
    case 0: open_keyboard(); break;
    case 1:
        update_input();
        if (state != 1)
            close_delay_ticks = 0;
        break;
    case 2: close_and_return(); break;
    default: break;
    }
}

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
