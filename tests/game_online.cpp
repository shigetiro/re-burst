// Online play's overrides in the game, without a server: with no server chosen, TProtocol::set_server_info answers the
// game's 2, "cannot resolve", and looks nothing up, its socket's address and port left as they were, so Sega's names
// never leave the host (override/TProtocol_set_server_info.cpp); and a Hunter's License the port gives for a server is
// kept out of the character's save while it is in use, the game's own copy taking the character's license otherwise
// (override/store_serial_access_key.cpp). The license is made in memory (no user mount), so no file of the player's is
// read or written.
#include "types.h"
#include "online_split.h"
#include "pso/network/TLobby.h"
#include "pso/network/TPlyJoinLobbyEntry.h"
#include "pso/network/TProtocol.h"
#include "pso/system/save/CharacterFile.h"
#include "pso/ui/frontend/CharacterSelectionRequest.h"
#include "pso/ui/frontend/TAdEnterSerialAccessGC.h"
#include "pso/ui/frontend/TAdPsoPassSaveGC.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"
#include "preburst_seam.h"

#include <sonar/fs.h>
#include <sonar/os.h>
#include <sonar/settings.h>
#include <sonar/sonar.h>

#include <cstdio>
#include <cstdlib>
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
    std::memset(static_cast<void*>(file), 0, sizeof *file);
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

void split_capacity_guards() {
    char serial[16] = "";
    char access_key[16] = "";
    char password[16] = "";
    void* storage = ::operator new(sizeof(TProtocol));
    TProtocol* protocol = ::new (storage) TProtocol(nullptr, 0, 0, serial, access_key, password);
    protocol->m_guildcard_tag.m_guildcard_number = 1001;
    protocol->m_lobby_list_count = 15;
    for (int i = 0; i < 15; ++i) {
        protocol->m_lobby_entries[i].tag.m_guildcard_number = static_cast<u32>(i);
        protocol->m_lobby_entries[i].smth = 0;
    }

    TProtocol* prev_proto = TLobby::protocol_instance;
    const s32 prev_lobby = TLobby::lobby_number;
    const s32 prev_block = TLobby::block_number;
    TLobby::protocol_instance = protocol;
    TLobby::lobby_number = 0;
    TLobby::block_number = 1;

    auto set_party = [](int n) {
        for (int i = 0; i < 4; ++i) {
            chr_select_request_buffer.card_slots[i] = i < n ? i : -1;
            chr_select_request_buffer.player_ids[i] = i < n ? i : -1;
        }
        chr_select_request_buffer.count = static_cast<u32>(n);
        online_split_prepare_party_from_select();
    };

    char err[192] = "";
    preburst_online_split_state st{};

    // 1. Game room capacity checks (2P, 3P, 4P) and Solo Mode refusal (episode & 0x10).
    set_party(2);
    CHECK(online_split_is_active() == 1 && online_split_seat_count() == 2);
    GameListEntry room{};
    std::strcpy(room.name, "TEST");
    room.episode = 1;
    room.num_players = 2;
    CHECK(online_split_check_room_capacity(&room, err, sizeof err) == 1);
    room.num_players = 3;
    CHECK(online_split_check_room_capacity(&room, err, sizeof err) == 0);
    CHECK(std::strstr(err, "3/4") != nullptr);
    room.num_players = 1;
    room.episode = 0x10 | 1; // Solo Mode (max 1 player)
    CHECK(online_split_check_room_capacity(&room, err, sizeof err) == 0);
    CHECK(std::strstr(err, "Solo Mode") != nullptr);

    set_party(3);
    room.episode = 1;
    room.num_players = 1;
    CHECK(online_split_check_room_capacity(&room, err, sizeof err) == 1);
    room.num_players = 2;
    CHECK(online_split_check_room_capacity(&room, err, sizeof err) == 0);

    set_party(4);
    room.num_players = 0;
    CHECK(online_split_check_room_capacity(&room, err, sizeof err) == 1);
    room.num_players = 1;
    CHECK(online_split_check_room_capacity(&room, err, sizeof err) == 0);

    // 2. Visual Lobby 12-player capacity guard (Layer 1: 0x83 m_lobby_entries[].smth pre-flight).
    set_party(2);
    protocol->m_lobby_entries[0].smth = 12; // current lobby: never self-refuse
    protocol->m_lobby_entries[1].smth = 10; // 10/12 -> 2 open slots: OK for 2P
    protocol->m_lobby_entries[2].smth = 11; // 11/12 -> 1 open slot: refuse 2P
    protocol->m_lobby_entries[3].smth = 12; // 12/12 -> 0 open slots: refuse 2P
    CHECK(online_split_check_lobby_capacity(0, err, sizeof err) == 1);
    CHECK(online_split_check_lobby_capacity(1, err, sizeof err) == 1);
    CHECK(online_split_check_lobby_capacity(2, err, sizeof err) == 0);
    CHECK(std::strstr(err, "11/12") != nullptr);
    CHECK(online_split_check_lobby_capacity(3, err, sizeof err) == 0);

    set_party(3);
    protocol->m_lobby_entries[1].smth = 9;  // 9/12 -> 3 open slots: OK for 3P
    protocol->m_lobby_entries[2].smth = 10; // 10/12 -> 2 open slots: refuse 3P
    CHECK(online_split_check_lobby_capacity(1, err, sizeof err) == 1);
    CHECK(online_split_check_lobby_capacity(2, err, sizeof err) == 0);

    set_party(4);
    protocol->m_lobby_entries[1].smth = 8; // 8/12 -> 4 open slots: OK for 4P
    protocol->m_lobby_entries[2].smth = 9; // 9/12 -> 3 open slots: refuse 4P
    CHECK(online_split_check_lobby_capacity(1, err, sizeof err) == 1);
    CHECK(online_split_check_lobby_capacity(2, err, sizeof err) == 0);

    // 3. Layer 2: Stale 0x83 cache followed by authoritative 0x67 showing 11 remote players + P1 = 12/12 ->
    //    must increment capacity_refusals, refresh m_lobby_entries[4].smth = 12, and refuse subsequent pre-flight!
    set_party(2);
    protocol->m_lobby_entries[4].smth = 0; // stale 0x83
    CHECK(online_split_check_lobby_capacity(4, err, sizeof err) == 1);
    online_split_on_p1_room_change(4);
    preburst_online_split_get_state(&st);
    const int refusals_before = st.capacity_refusals;
    TPlyJoinLobbyEntry* ents = static_cast<TPlyJoinLobbyEntry*>(std::calloc(12, sizeof(TPlyJoinLobbyEntry)));
    CHECK(ents != nullptr);
    for (int i = 0; i < 11; ++i) {
        ents[i].tag.m_guildcard_number = static_cast<u32>(2000 + i);
        ents[i].client_id = static_cast<u32>(i);
    }
    ents[11].tag = protocol->m_guildcard_tag;
    ents[11].client_id = 11;
    online_split_on_p1_lobby_enter(ents, 12, 4, 1);
    std::free(ents);
    preburst_online_split_get_state(&st);
    CHECK(st.capacity_refusals == refusals_before + 1);
    CHECK(protocol->m_lobby_entries[4].smth == 12);
    CHECK(online_split_check_lobby_capacity(4, err, sizeof err) == 0);

    // Clean up coordinator and protocol globals.
    online_split_reset_party();
    TLobby::protocol_instance = prev_proto;
    TLobby::lobby_number = prev_lobby;
    TLobby::block_number = prev_block;
    protocol->~TProtocol();
    ::operator delete(storage);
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
        split_capacity_guards();
    }
    sl_fs_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    sl_shutdown();
    if (failures != 0)
        std::printf("preburst_online_overrides: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
