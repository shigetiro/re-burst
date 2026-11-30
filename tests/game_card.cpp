// The card's serial number in the system file, with the port's overrides, on cards the test makes in memory: the game
// writes the serial it reads from slot A's card into the file as the console laid the SDK's u64, big-endian
// (override/TAdSinglePlyChrSelectGC_reset_save_header.cpp), and check_slot_a_card_save and check_slot_b_card_save
// take a file whose bytes are those of their slot's card's serial as the card's own, and one with its bytes low byte
// first, as pre:burst's builds before 89b3ced wrote them, too, its serial then put back high byte first, and another
// card's serial in either order as not (override/check_slot_a_card_save.cpp, check_slot_b_card_save.cpp). The
// cards live in a save store in memory with no user mount, so no card or save of the player's is read or written.
#include "types.h"
#include "pso/system/save/CharacterFile.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC_CardSequence.h"
#include <dolphin/os.h>
#include <dolphin/card.h>

#include <sonar/endian.h>
#include <sonar/fs.h>
#include <sonar/kit/card/card.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/os.h>
#include <sonar/save.h>
#include <sonar/sonar.h>

#include <atomic>
#include <cstdio>
#include <cstring>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_card.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

std::atomic<uint64_t> clock_ns{0};
int attached = 0;

void on_attach(s32 chan, s32 result) {
    (void)chan;
    if (result == CARD_RESULT_READY)
        attached++;
}
void on_detach(s32, s32) {}

// Puts a newly formatted card in the slot and mounts it, as the game's loader does.
bool mount(s32 chan, const char* name) {
    static u8 work[2][CARD_WORKAREA_SIZE] ATTRIBUTE_ALIGN(32);
    sl_memcard_card_desc desc{};
    desc.name = name;
    desc.size_mbits = 0;
    if (sl_memcard_insert(static_cast<uint32_t>(chan), &desc) != SL_OK)
        return false;
    const int before = attached;
    if (CARDMountAsync(chan, work[chan], on_detach, on_attach) != CARD_RESULT_READY)
        return false;
    sl_os_irq_dispatch();
    return attached == before + 1;
}

// A character file with no character whose checksum is its CRC, as init_and_register checks it.
CharacterFile* checked_file() {
    CharacterFile* file = new CharacterFile;
    std::memset(reinterpret_cast<u8*>(file), 0, sizeof(CharacterFile));
    file->set_checksum(0);
    file->set_checksum(static_cast<s32>(calc_crc32_bitwise(reinterpret_cast<u8*>(file), sizeof(CharacterFile))));
    return file;
}

SystemSaveData system_a;
SystemSaveData system_b;

void serials() {
    u64 serial_a = 0;
    u64 serial_b = 0;
    CHECK(CARDGetSerialNo(0, &serial_a) == CARD_RESULT_READY);
    CHECK(CARDGetSerialNo(1, &serial_b) == CARD_RESULT_READY);
    // Each serial differs from its bytes reversed and from the other card's, so a wrong order or card shows.
    CHECK(serial_a != 0 && serial_a != sl_bswap64(serial_a));
    CHECK(serial_b != 0 && serial_b != sl_bswap64(serial_b) && serial_b != serial_a);

    CharacterFile* file = checked_file();
    CHECK(TAdSinglePlyChrSelectGC::init_and_register(file) == 1);
    card_character_save_buffer = file;
    secondary_card_character_save_buffer = file;
    system_save_payload = &system_a;
    secondary_card_system_save_payload = &system_b;

    // The game's new system file holds slot A's serial as the console's bytes, high byte first.
    TAdSinglePlyChrSelectGC::reset_save_header();
    bool high_first = true;
    for (int i = 0; i < 8; ++i)
        high_first = high_first && system_a.serial_number[i] == static_cast<u8>(serial_a >> (56 - 8 * i));
    CHECK(high_first);
    const s32 own_a = check_slot_a_card_save();
    CHECK(own_a == 5 || own_a == 7);

    // An earlier build's file, the serial low byte first, is this card's, and its serial is put back high byte first.
    sl_store_le64(system_a.serial_number, serial_a);
    CHECK(check_slot_a_card_save() == own_a);
    CHECK(sl_load_be64(system_a.serial_number) == serial_a);
    // The other card's serial is not this card's, in either order.
    sl_store_be64(system_a.serial_number, serial_b);
    CHECK(check_slot_a_card_save() == 1);
    sl_store_le64(system_a.serial_number, serial_b);
    CHECK(check_slot_a_card_save() == 1);

    // Slot B's file, with slot B's serial high byte first, then low byte first, then slot A's in either order.
    sl_store_be64(system_b.serial_number, serial_b);
    const s32 own_b = check_slot_b_card_save();
    CHECK(own_b == 5 || own_b == 7);
    sl_store_le64(system_b.serial_number, serial_b);
    CHECK(check_slot_b_card_save() == own_b);
    CHECK(sl_load_be64(system_b.serial_number) == serial_b);
    sl_store_be64(system_b.serial_number, serial_a);
    CHECK(check_slot_b_card_save() == 1);
    sl_store_le64(system_b.serial_number, serial_a);
    CHECK(check_slot_b_card_save() == 1);

    card_character_save_buffer = nullptr;
    secondary_card_character_save_buffer = nullptr;
    system_save_payload = nullptr;
    secondary_card_system_save_payload = nullptr;
    delete file;
}

} // namespace

int preburst_check_card_serial() {
    sl_init_desc init{};
    init.log_level = SL_LOG_OFF;
    init.flags = SL_INIT_NO_LOG_FILE;
    CHECK(sl_init(&init) == SL_OK);
    sl_os_desc os{};
    sl_os_calendar start{};
    os.deterministic = 1;
    os.time_fn = [](void* user) { return static_cast<std::atomic<uint64_t>*>(user)->load(); };
    os.time_user = &clock_ns;
    start.year = 2001;
    start.month = 1;
    start.day = 1;
    os.start_calendar = &start;
    CHECK(sl_os_start(&os) == SL_OK);
    sl_os_thread_desc main_thread{};
    main_thread.name = "main";
    sl_os_thread self{};
    CHECK(sl_os_thread_attach(&main_thread, &self) == SL_OK);
    // No user mount, so no store can reach the player's saves; the cards are the memory store's alone.
    sl_fs_desc fs{};
    fs.io_threads = 1;
    fs.flags = SL_FS_INIT_NO_USER_MOUNT;
    CHECK(sl_fs_init(&fs) == SL_OK);
    sl_save_store_desc store_desc{};
    store_desc.flags = SL_SAVE_STORE_MEMORY | SL_SAVE_STORE_NO_BACKUPS;
    sl_save_store store{};
    CHECK(sl_save_store_open(&store_desc, &store) == SL_OK);
    sl_memcard_desc card{};
    card.store = store;
    std::memcpy(card.game_code, "GPOE", 4);
    std::memcpy(card.maker_code, "8P", 2);
    CHECK(sl_memcard_init(&card) == SL_OK);
    sl_dolphin_sdk_desc sdk{};
    CHECK(sl_dolphin_sdk_init(&sdk) == SL_OK);
    if (failures == 0) {
        OSInit();
        CARDInit();
        clock_ns.store(3000000000u);
        CHECK(mount(0, "preburst-card-serial-a"));
        clock_ns.store(5000000000u);
        CHECK(mount(1, "preburst-card-serial-b"));
        if (failures == 0)
            serials();
    }
    sl_dolphin_sdk_shutdown();
    sl_memcard_shutdown();
    if (store.id != 0)
        sl_save_store_close(store);
    sl_fs_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    sl_shutdown();
    if (failures != 0)
        std::printf("preburst_card_serial: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
