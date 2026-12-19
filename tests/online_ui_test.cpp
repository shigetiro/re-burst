// SPDX-License-Identifier: GPL-3.0-or-later
// End-to-end headless RmlUi interaction test for the PSO Network & Hunter's License modal (seam/online_ui.cpp):
// verifies zero RCSS warnings, selecting/highlighting presets with mouse or keyboard without premature connecting,
// editing the selected preset with clipboard host:port auto-splitting, Hunter's License copy/paste/generate/save,
// explicit Connect CTA, Esc/B back navigation, and controller on-screen keyboard (#osk) entry.
#include "preburst_seam.h"

#include <sonar/fs.h>
#include <sonar/input.h>
#include <sonar/log.h>
#include <sonar/settings.h>
#include <sonar/sonar.h>
#include <sonar/ui.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <system_error>

namespace {

namespace fs = std::filesystem;

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("online_ui_test.cpp:%d: FAILED: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

std::mutex g_log_mutex;
std::string g_warn_logs;

void capture_log(void*, const sl_log_record* record) {
    if (record == nullptr || record->level < SL_LOG_WARN)
        return;
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (record->module != nullptr) {
        g_warn_logs += record->module;
        g_warn_logs += ": ";
    }
    if (record->message != nullptr)
        g_warn_logs += record->message;
    g_warn_logs += '\n';
}

preburst_license g_memcard_lic[4]{};
bool g_memcard_has_lic[4]{};
int32_t g_memcard_slot[4]{0, 1, 0, 0};
uint32_t g_party_size = 1;

void frame(int count = 1) {
    for (int i = 0; i < count; ++i) {
        preburst_ui_poll_main(1.0f / 60.0f);
        sl_ui_frame_desc desc = {SL_SIZE(sl_ui_frame_desc)};
        desc.delta_seconds = 1.0f / 60.0f;
        desc.width = 1280;
        desc.height = 720;
        desc.framebuffer_scale = 1.0f;
        CHECK(sl_ui_frame(&desc) == SL_OK);
    }
}

void key_press(uint32_t code, bool down) {
    sl_ui_event e{};
    e.type = SL_UI_EVENT_KEY;
    e.code = code;
    e.down = down ? 1 : 0;
    (void)sl_ui_handle_event(&e);
}

void key(uint32_t code) {
    key_press(code, true);
    key_press(code, false);
    frame();
}

void pad(uint32_t button) {
    sl_ui_event e{};
    e.type = SL_UI_EVENT_GAMEPAD_BUTTON;
    e.code = button;
    e.down = 1;
    (void)sl_ui_handle_event(&e);
    e.down = 0;
    (void)sl_ui_handle_event(&e);
    frame();
}

void mouse_click(float x, float y) {
    sl_ui_event mv{};
    mv.type = SL_UI_EVENT_MOUSE_MOVE;
    mv.x = x;
    mv.y = y;
    (void)sl_ui_handle_event(&mv);
    frame();
    sl_ui_event dn{};
    dn.type = SL_UI_EVENT_MOUSE_BUTTON;
    dn.code = 0;
    dn.down = 1;
    (void)sl_ui_handle_event(&dn);
    sl_ui_event up{};
    up.type = SL_UI_EVENT_MOUSE_BUTTON;
    up.code = 0;
    up.down = 0;
    (void)sl_ui_handle_event(&up);
    frame();
}

std::string chosen_server() {
    char buf[256] = "";
    size_t len = 0;
    (void)sl_settings_get_string(sl_settings_find("port.online.server"), buf, sizeof buf, &len);
    return std::string(buf);
}

void seed_servers() {
    preburst_online_entry a{};
    std::strcpy(a.name, "Schthack");
    std::strcpy(a.host, "pso.schthack.com");
    a.port = 9103;
    a.license_mode = PREBURST_LICENSE_MADE;
    CHECK(preburst_online_save_entry(nullptr, &a) == 1);

    preburst_online_entry b{};
    std::strcpy(b.name, "Sylverant");
    std::strcpy(b.host, "pso.sylverant.net");
    b.port = 9103;
    b.license_mode = PREBURST_LICENSE_MADE;
    CHECK(preburst_online_save_entry(nullptr, &b) == 1);

    CHECK(preburst_online_choose("Schthack") == 1);
}

} // namespace

// Stubs for game-side hooks called by seam/online_ui.cpp.
extern "C" int32_t preburst_memcard_get_seat_license(uint32_t seat, preburst_license* out) {
    if (seat >= 4 || !g_memcard_has_lic[seat] || out == nullptr)
        return 0;
    *out = g_memcard_lic[seat];
    return 1;
}

extern "C" int32_t preburst_memcard_set_seat_license(uint32_t seat, const preburst_license* in) {
    if (seat >= 4 || in == nullptr)
        return 0;
    g_memcard_lic[seat] = *in;
    g_memcard_has_lic[seat] = true;
    return 1;
}

extern "C" int32_t preburst_memcard_get_license(preburst_license* out) {
    return preburst_memcard_get_seat_license(0, out);
}

extern "C" int32_t preburst_memcard_set_license(const preburst_license* in) {
    return preburst_memcard_set_seat_license(0, in);
}

extern "C" int32_t preburst_memcard_seat_slot(uint32_t seat) { return seat < 4 ? g_memcard_slot[seat] : 0; }

extern "C" uint32_t preburst_online_party_size(void) { return g_party_size; }

extern "C" void preburst_chat_present(float) {}

int main() {
    const fs::path root = fs::path(PREBURST_ONLINE_UI_TEST_DIR);
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    sl_init_desc init = {SL_SIZE(sl_init_desc)};
    init.app_name = "preburst-online-ui-test";
    init.log_level = SL_LOG_INFO;
    init.flags = SL_INIT_NO_LOG_FILE | SL_INIT_NO_CRASH_HANDLER;
    CHECK(sl_init(&init) == SL_OK);
    sl_log_set_console(0);
    sl_log_sink sink{};
    CHECK(sl_log_add_sink(capture_log, nullptr, &sink) == SL_OK);

    const std::string root_str = root.string();
    sl_fs_desc fsd = {SL_SIZE(sl_fs_desc)};
    fsd.io_threads = 1;
    fsd.user_root = root_str.c_str();
    CHECK(sl_fs_init(&fsd) == SL_OK);
    CHECK(preburst_online_register() == SL_OK);
    CHECK(sl_ui_init(nullptr) == SL_OK);

    preburst_online_ui_register();
    CHECK(preburst_ui_available() == 1);
    seed_servers();

    // 1. Open Online Connect modal: initial focus is on Connect CTA; selecting Sylverant highlights it WITHOUT
    //    connecting, keeping the modal open so the user can inspect, edit, or manage its license.
    preburst_ui_open_online_connect();
    frame(2);
    CHECK(sl_ui_is_visible() == 1);
    CHECK(preburst_ui_online_connect_result() == 0);
    CHECK(chosen_server() == "Schthack");

    // Stops in connect_mode with 2 servers:
    // 0: btn-connect, 1: srv-0 (Schthack), 2: srv-1 (Sylverant), 3: go-edit, 4: go-license, 5: go-add.
    key(SL_INPUT_KEY_DOWN); // srv-0
    key(SL_INPUT_KEY_DOWN); // srv-1 (Sylverant)
    key(SL_INPUT_KEY_RETURN);
    CHECK(chosen_server() == "Sylverant");
    CHECK(sl_ui_is_visible() == 1);
    CHECK(preburst_ui_online_connect_result() == 0);

    // 2. Mouse click on Schthack row selects/highlights Schthack WITHOUT connecting!
    //    Scan the Saved Servers band below the Connect card (y >= 290) so we click a preset row with the mouse.
    bool clicked_schthack = false;
    for (float y = 295.0f; y <= 460.0f && !clicked_schthack; y += 14.0f) {
        mouse_click(600.0f, y);
        CHECK(preburst_ui_online_connect_result() == 0);
        CHECK(sl_ui_is_visible() == 1);
        if (chosen_server() == "Schthack")
            clicked_schthack = true;
    }
    CHECK(clicked_schthack);

    // Re-select Sylverant via keyboard so we can edit Sylverant specifically.
    key(SL_INPUT_KEY_DOWN); // from srv-0 to srv-1
    key(SL_INPUT_KEY_RETURN);
    CHECK(chosen_server() == "Sylverant");
    CHECK(preburst_ui_online_connect_result() == 0);

    // 3. Open Edit for Sylverant, paste "gc.sylverant.net:9200" via clipboard button, save, and verify persistence.
    key(SL_INPUT_KEY_DOWN); // go-edit
    key(SL_INPUT_KEY_RETURN);
    CHECK(sl_ui_set_clipboard("https://gc.sylverant.net:9200/play") == SL_OK);
    // In VIEW_EDIT, stops are: 0 fld-name, 1 fld-host, 2 fld-port, 3 btn-lic-mode, 4 btn-srv-paste, 5 btn-srv-save...
    // Move to top then step to btn-srv-paste (4) and btn-srv-save (5).
    for (int i = 0; i < 8; ++i)
        key(SL_INPUT_KEY_UP);
    for (int i = 0; i < 4; ++i)
        key(SL_INPUT_KEY_DOWN);
    key(SL_INPUT_KEY_RETURN); // Paste Address from Clipboard
    key(SL_INPUT_KEY_DOWN);   // Save Changes
    key(SL_INPUT_KEY_RETURN);

    preburst_online_entry list[8];
    int32_t sel = -1;
    CHECK(preburst_online_list(list, 8, &sel) == 2);
    CHECK(sel == 1);
    CHECK(std::strcmp(list[1].name, "Sylverant") == 0);
    CHECK(std::strcmp(list[1].host, "gc.sylverant.net") == 0);
    CHECK(list[1].port == 9200);

    // 4. Open Hunter's License for Sylverant: Generate -> Copy -> Paste -> Save -> switch to P2 -> Generate -> Save
    //    -> Esc returns to Server List without clobbering P1 OR the GC Memory Card.
    for (int i = 0; i < 8; ++i)
        key(SL_INPUT_KEY_UP);
    for (int i = 0; i < 4; ++i)
        key(SL_INPUT_KEY_DOWN); // go-license
    key(SL_INPUT_KEY_RETURN);
    // In VIEW_LICENSE (0 profiles yet, unmasked):
    // 0 btn-lic-seat, 1 btn-prof-new, 2 fld-prof-name, 3 tog-hide, 4 fld-serial, 5 fld-access, 6 fld-pass,
    // 7 btn-lic-save, 8 btn-lic-copy, 9 btn-lic-paste, 10 btn-lic-gen, 11 btn-lic-import-card, 12 back.
    for (int i = 0; i < 16; ++i)
        key(SL_INPUT_KEY_UP);
    for (int i = 0; i < 10; ++i)
        key(SL_INPUT_KEY_DOWN);
    key(SL_INPUT_KEY_RETURN); // Generate Random License (P1)
    key(SL_INPUT_KEY_UP);     // Paste
    key(SL_INPUT_KEY_UP);     // Copy
    key(SL_INPUT_KEY_RETURN); // Copy License to Clipboard
    char clip[256] = "";
    CHECK(sl_ui_get_clipboard(clip, sizeof clip) == SL_OK);
    CHECK(std::strstr(clip, "Serial: ") != nullptr);
    CHECK(std::strstr(clip, "Access Key: ") != nullptr);
    CHECK(std::strstr(clip, "Password: ") != nullptr);
    key(SL_INPUT_KEY_UP);     // Save License (P1)
    key(SL_INPUT_KEY_RETURN); // Save License (P1)
    preburst_license saved_lic{};
    CHECK(preburst_online_get_license("Sylverant", &saved_lic) == 1);
    // Saving a server-file license must NEVER clobber the player's GC Memory Card!
    CHECK(!g_memcard_has_lic[0]);

    // Switch to P2 via btn-lic-seat, generate and save P2's license, and verify P1 stayed intact.
    // With 1 saved profile present, stops are:
    // 0 btn-lic-seat, 1 btn-lic-assign, 2 prof-0, 3 btn-prof-new, 4 fld-prof-name, 5 tog-hide, 6 fld-serial,
    // 7 fld-access, 8 fld-pass, 9 btn-lic-save, 10 btn-lic-copy, 11 btn-lic-paste, 12 btn-lic-gen, ...
    for (int i = 0; i < 20; ++i)
        key(SL_INPUT_KEY_UP); // stop 0: btn-lic-seat
    key(SL_INPUT_KEY_RETURN); // P1 -> P2
    for (int i = 0; i < 12; ++i)
        key(SL_INPUT_KEY_DOWN);
    key(SL_INPUT_KEY_RETURN); // Generate Random License (P2)
    for (int i = 0; i < 3; ++i)
        key(SL_INPUT_KEY_UP);
    key(SL_INPUT_KEY_RETURN); // Save License (P2)
    preburst_license p1_after{};
    preburst_license p2_saved{};
    CHECK(preburst_online_get_seat_license("Sylverant", 0, &p1_after) == 1);
    CHECK(preburst_online_get_seat_license("Sylverant", 1, &p2_saved) == 1);
    CHECK(std::strcmp(p1_after.serial, saved_lic.serial) == 0);
    CHECK(std::strcmp(p2_saved.serial, saved_lic.serial) != 0);
    CHECK(!g_memcard_has_lic[0]);

    // Esc returns to VIEW_LIST without closing the modal.
    key(SL_INPUT_KEY_ESCAPE);
    CHECK(sl_ui_is_visible() == 1);
    CHECK(preburst_ui_online_connect_result() == 0);

    // 4b. Quick 1-click seat swap on the Connect screen (VIEW_LIST):
    //     With 2 saved accounts (Player 1 & Player 2), activating seat-quick-0 swaps P1 and P2 in place without
    //     overwriting either account's credentials!
    g_party_size = 2;
    frame();
    for (int i = 0; i < 12; ++i)
        key(SL_INPUT_KEY_UP); // stop 0: btn-connect
    key(SL_INPUT_KEY_DOWN);   // stop 1: seat-quick-0 (P1 Account)
    key(SL_INPUT_KEY_RETURN); // swaps P1 <-> P2!
    preburst_license p1_swapped{};
    preburst_license p2_swapped{};
    CHECK(preburst_online_get_seat_license("Sylverant", 0, &p1_swapped) == 1);
    CHECK(preburst_online_get_seat_license("Sylverant", 1, &p2_swapped) == 1);
    CHECK(std::strcmp(p1_swapped.serial, p2_saved.serial) == 0);
    CHECK(std::strcmp(p2_swapped.serial, saved_lic.serial) == 0);
    // Swap back so P1 = saved_lic, P2 = p2_saved.
    key(SL_INPUT_KEY_RETURN);
    CHECK(preburst_online_get_seat_license("Sylverant", 0, &p1_swapped) == 1);
    CHECK(std::strcmp(p1_swapped.serial, saved_lic.serial) == 0);

    // 4c. Pre-connect duplicate serial check when 2P split-screen party is queued: refuse connect if P2 == P1.
    CHECK(preburst_online_set_seat_license("Sylverant", 1, &saved_lic) == 1);
    for (int i = 0; i < 12; ++i)
        key(SL_INPUT_KEY_UP); // stop 0: btn-connect
    key(SL_INPUT_KEY_RETURN);
    CHECK(preburst_ui_online_connect_result() == 0);
    CHECK(sl_ui_is_visible() == 1);
    CHECK(preburst_online_set_seat_license("Sylverant", 1, &p2_saved) == 1);
    g_party_size = 1;

    // 4d. Pre-registered ("fixed") server refuses 1P connect when P1 has no account configured; Memory Card ("save")
    //     mode writes strictly to the active seat's Memory Card slot (Slot A vs Slot B).
    {
        preburst_online_entry fixed_srv{};
        std::strcpy(fixed_srv.name, "FixedOne");
        std::strcpy(fixed_srv.host, "fixed.example.org");
        fixed_srv.port = 9103;
        fixed_srv.license_mode = PREBURST_LICENSE_FIXED;
        CHECK(preburst_online_save_entry(nullptr, &fixed_srv) == 1);
        preburst_ui_open_online_connect();
        frame(2);
        // FixedOne is now chosen; try connecting without a configured license -> blocked cleanly.
        for (int i = 0; i < 12; ++i)
            key(SL_INPUT_KEY_UP); // stop 0: btn-connect
        key(SL_INPUT_KEY_RETURN);
        CHECK(preburst_ui_online_connect_result() == 0);
        CHECK(sl_ui_is_visible() == 1);

        // Memory Card ("save") server: open Hunter's License, switch to P2 (Slot B), generate & save -> writes ONLY
        // Slot B (seat 1) and leaves Slot A (seat 0) untouched.
        preburst_online_entry save_srv{};
        std::strcpy(save_srv.name, "CardMode");
        std::strcpy(save_srv.host, "card.example.org");
        save_srv.port = 9103;
        save_srv.license_mode = PREBURST_LICENSE_SAVE;
        CHECK(preburst_online_save_entry(nullptr, &save_srv) == 1);
        preburst_ui_open_online_connect();
        frame(2);
        // Stops in connect_mode with 4 servers (Schthack, Sylverant, FixedOne, CardMode):
        // 0 btn-connect, 1..4 srv-0..3, 5 go-edit, 6 go-license, 7 go-add.
        for (int i = 0; i < 12; ++i)
            key(SL_INPUT_KEY_UP);
        for (int i = 0; i < 6; ++i)
            key(SL_INPUT_KEY_DOWN); // go-license
        key(SL_INPUT_KEY_RETURN);
        // In SAVE mode VIEW_LICENSE:
        // 0 btn-lic-seat, 1 tog-hide, 2 fld-serial, 3 fld-access, 4 fld-pass, 5 btn-lic-save, 6 btn-lic-copy,
        // 7 btn-lic-paste, 8 btn-lic-gen, 9 back.
        for (int i = 0; i < 12; ++i)
            key(SL_INPUT_KEY_UP); // btn-lic-seat
        key(SL_INPUT_KEY_RETURN); // P1 (Slot A) -> P2 (Slot B)
        for (int i = 0; i < 8; ++i)
            key(SL_INPUT_KEY_DOWN); // btn-lic-gen
        key(SL_INPUT_KEY_RETURN);
        for (int i = 0; i < 3; ++i)
            key(SL_INPUT_KEY_UP); // btn-lic-save
        key(SL_INPUT_KEY_RETURN);
        CHECK(!g_memcard_has_lic[0]);
        CHECK(g_memcard_has_lic[1]);

        CHECK(preburst_online_delete_entry("CardMode") == 1);
        CHECK(preburst_online_delete_entry("FixedOne") == 1);
        CHECK(preburst_online_choose("Sylverant") == 1);
        preburst_ui_open_online_connect();
        frame(2);
    }

    // 5. Explicit Connect CTA connects to Sylverant and hides the modal.
    for (int i = 0; i < 12; ++i)
        key(SL_INPUT_KEY_UP); // stop 0: btn-connect
    key(SL_INPUT_KEY_RETURN);
    CHECK(preburst_ui_online_connect_result() == 1);
    CHECK(sl_ui_is_visible() == 0);
    CHECK(chosen_server() == "Sylverant");

    // 6. Re-open Connect modal and cancel with controller East (B).
    preburst_ui_open_online_connect();
    frame(2);
    CHECK(sl_ui_is_visible() == 1);
    pad(SL_INPUT_GAMEPAD_EAST);
    CHECK(sl_ui_is_visible() == 0);
    CHECK(preburst_ui_online_connect_result() == -1);

    // 7. Controller-only flow with #osk: open Manage modal, Add New Server, type nickname "Qw" with OSK, paste host,
    //    and save.
    preburst_ui_open_online_manage();
    frame(2);
    CHECK(sl_ui_is_visible() == 1);
    // Manage mode stops: 0 srv-0, 1 srv-1, 2 go-edit, 3 go-license, 4 go-add.
    for (int i = 0; i < 4; ++i)
        pad(SL_INPUT_GAMEPAD_DPAD_DOWN);
    pad(SL_INPUT_GAMEPAD_SOUTH); // go-add -> VIEW_EDIT
    for (int i = 0; i < 8; ++i)
        pad(SL_INPUT_GAMEPAD_DPAD_UP); // fld-name
    pad(SL_INPUT_GAMEPAD_SOUTH);       // opens #osk at row 1 col 0 ('q')
    pad(SL_INPUT_GAMEPAD_NORTH);       // uppercase ('Q')
    pad(SL_INPUT_GAMEPAD_SOUTH);       // types 'Q'
    pad(SL_INPUT_GAMEPAD_NORTH);       // symbols
    pad(SL_INPUT_GAMEPAD_NORTH);       // lowercase ('q')
    pad(SL_INPUT_GAMEPAD_DPAD_RIGHT);  // 'w'
    pad(SL_INPUT_GAMEPAD_SOUTH);       // types 'w'
    pad(SL_INPUT_GAMEPAD_START);       // commit "Qw"

    CHECK(sl_ui_set_clipboard("127.0.0.1:9400") == SL_OK);
    for (int i = 0; i < 4; ++i)
        pad(SL_INPUT_GAMEPAD_DPAD_DOWN); // btn-srv-paste
    pad(SL_INPUT_GAMEPAD_SOUTH);
    pad(SL_INPUT_GAMEPAD_DPAD_DOWN); // btn-srv-save
    pad(SL_INPUT_GAMEPAD_SOUTH);

    CHECK(preburst_online_list(list, 8, &sel) == 3);
    CHECK(sel == 2);
    CHECK(std::strcmp(list[2].name, "Qw") == 0);
    CHECK(std::strcmp(list[2].host, "127.0.0.1") == 0);
    CHECK(list[2].port == 9400);
    pad(SL_INPUT_GAMEPAD_EAST);
    CHECK(sl_ui_is_visible() == 0);

    // 8. Open compact Players & Controllers sheet (Title Options / Pause Options -> Players & Controllers),
    //    render with two controllers, and close cleanly with controller East (B).
    CHECK(sl_input_init(nullptr) == SL_OK);
    sl_input_device_desc pad1 = {SL_SIZE(sl_input_device_desc)};
    pad1.kind = SL_INPUT_DEVICE_GAMEPAD;
    pad1.caps = SL_INPUT_DEVICE_CAN_RUMBLE;
    pad1.backend_id = 1;
    pad1.persistent_id = 0x101u;
    pad1.name = "DualSense Wireless Controller";
    pad1.product = "030000004c050000e60c000000016800";
    sl_input_device_desc pad2 = pad1;
    pad2.backend_id = 2;
    pad2.persistent_id = 0x202u;
    CHECK(sl_input_device_add(&pad1, 0).id != 0);
    CHECK(sl_input_device_add(&pad2, 0).id != 0);
    preburst_ui_open_players();
    frame(2);
    CHECK(sl_ui_is_visible() == 1);
    pad(SL_INPUT_GAMEPAD_EAST);
    CHECK(sl_ui_is_visible() == 0);
    sl_input_shutdown();

    // Confirm zero RmlUi/stylesheet warnings during the entire interaction flow.
    {
        std::lock_guard<std::mutex> lock(g_log_mutex);
        if (!g_warn_logs.empty()) {
            std::printf("Unexpected warnings:\n%s", g_warn_logs.c_str());
            CHECK(false);
        }
    }

    sl_ui_shutdown();
    sl_fs_shutdown();
    sl_log_remove_sink(sink);
    sl_shutdown();
    fs::remove_all(root, ec);

    if (failures != 0) {
        std::printf("preburst_online_ui: %d failed\n", failures);
        return 1;
    }
    std::printf("preburst_online_ui: ok\n");
    return 0;
}
