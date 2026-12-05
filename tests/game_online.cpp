// Online play's overrides in the game, without a server: with no server chosen, TProtocol::set_server_info answers the
// game's 2, "cannot resolve", and looks nothing up, its socket's address and port left as they were, so Sega's names
// never leave the host (override/TProtocol_set_server_info.cpp); and a Hunter's License the port gives for a server is
// kept out of the character's save while it is in use, the game's own copy taking the character's license otherwise
// (override/store_serial_access_key.cpp). The license is made in memory (no user mount), so no file of the player's is
// read or written.
#include "types.h"
#include "pso/network/TProtocol.h"
#include "pso/system/save/CharacterFile.h"
#include "pso/ui/frontend/TAdEnterSerialAccessGC.h"
#include "pso/ui/frontend/TAdPsoPassSaveGC.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"
#include "preburst_seam.h"

#include <sonar/fs.h>
#include <sonar/os.h>
#include <sonar/settings.h>
#include <sonar/sonar.h>

#include <cstdio>
#include <cstring>
#include <new>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_online.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

void choose(const char* server) {
    CHECK(sl_settings_set_string(sl_settings_find("port.online.server"), server) == SL_OK);
}

void no_server_no_lookup() {
    char serial[16] = "";
    char access_key[16] = "";
    char password[16] = "";
    // The game's own new takes the object heap, which this check has not made: global storage holds it instead.
    void* storage = ::operator new(sizeof(TProtocol));
    TProtocol* protocol = ::new (storage) TProtocol(nullptr, 0, 0, serial, access_key, password);
    preburst_online_counts before{};
    preburst_online_counts after{};
    choose("");
    preburst_online_get_counts(&before);
    CHECK(protocol->set_server_info("", "", "", "", "game04.st-pso.games.sega.net", 9103) == 2);
    preburst_online_get_counts(&after);
    CHECK(after.refused == before.refused + 1);
    CHECK(after.connects == before.connects && after.last_result == before.last_result);
    CHECK(protocol->m_dst_addr.addr_bytes[0] == 0 && protocol->m_dst_addr.addr_bytes[1] == 0 &&
          protocol->m_dst_addr.addr_bytes[2] == 0 && protocol->m_dst_addr.addr_bytes[3] == 0);
    CHECK(protocol->m_dst_port == 0);
    CHECK(protocol->m_sock_fd == -1);
    protocol->~TProtocol();
    ::operator delete(storage);
}

void license_kept_out() {
    CharacterFile* file = new CharacterFile();
    std::memset(file, 0, sizeof *file);
    std::strcpy(file->serial_number, "1234ABCD");
    std::strcpy(file->access_key, "111122223333");
    std::strcpy(file->password, "Own1");
    card_character_save_buffer = file;
    pso_pass_save_accepted = 1;
    preburst_license license{};

    // A server's made license in use: the character keeps its own.
    choose("127.0.0.1:9103");
    CHECK(preburst_online_license(&license) == 1);
    CHECK(preburst_online_license_in_use() == 1);
    store_serial_access_key(license.serial, license.access_key, license.password);
    CHECK(std::strcmp(file->serial_number, "1234ABCD") == 0);
    CHECK(std::strcmp(file->access_key, "111122223333") == 0);
    CHECK(std::strcmp(file->password, "Own1") == 0);

    // The character's own ("save", or none chosen): the game's copy, as on the console.
    choose("");
    CHECK(preburst_online_license(&license) == 0);
    CHECK(preburst_online_license_in_use() == 0);
    store_serial_access_key("0BADC0DE", "444455556666", "Typed2");
    CHECK(std::strcmp(file->serial_number, "0BADC0DE") == 0);
    CHECK(std::strcmp(file->access_key, "444455556666") == 0);
    CHECK(std::strcmp(file->password, "Typed2") == 0);

    pso_pass_save_accepted = 0;
    card_character_save_buffer = nullptr;
    delete file;
}

} // namespace

int preburst_check_online_overrides() {
    sl_init_desc init{};
    init.log_level = SL_LOG_OFF;
    init.flags = SL_INIT_NO_LOG_FILE;
    CHECK(sl_init(&init) == SL_OK);
    sl_os_desc os{};
    CHECK(sl_os_start(&os) == SL_OK);
    sl_os_thread_desc main_thread{};
    main_thread.name = "main";
    sl_os_thread self{};
    CHECK(sl_os_thread_attach(&main_thread, &self) == SL_OK);
    // No user mount: a made license is kept in memory, and no file of the player's is reached.
    sl_fs_desc fs{};
    fs.io_threads = 1;
    fs.flags = SL_FS_INIT_NO_USER_MOUNT;
    CHECK(sl_fs_init(&fs) == SL_OK);
    CHECK(preburst_online_register() == SL_OK);
    if (failures == 0) {
        no_server_no_lookup();
        license_kept_out();
    }
    sl_fs_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    sl_shutdown();
    if (failures != 0)
        std::printf("preburst_online_overrides: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
