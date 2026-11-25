// Project OSP's Dolphin SDK (sonarlib's docs/steps/pso-6.md): the 182 SDK functions the game calls, declared by the
// decompilation's own SDK headers as the game's units include them and linked against sonarlib's kits/dolphin_sdk,
// then a short boot through them: OSInit, a heap, a thread and a message queue, a file read from a fixture disc, a
// card mounted in memory and a file written and read back, a retrace, a pad read, an ARQ copy and a matrix product.
// Core os and the runtime run deterministically; the test's own sonarlib calls only set up what a port's entry would.
#include <dolphin/os/OSAlarm.h>
#include <dolphin/os/OSAlloc.h>
#include <dolphin/os/OSArena.h>
#include <dolphin/os/OSCache.h>
#include <dolphin/os/OSContext.h>
#include <dolphin/os/OSError.h>
#include <dolphin/os/OSInterrupt.h>
#include <dolphin/os/OSLink.h>
#include <dolphin/os/OSMessage.h>
#include <dolphin/os/OSModule.h>
#include <dolphin/os/OSMutex.h>
#include <dolphin/os/OSReset.h>
#include <dolphin/os/OSResetSW.h>
#include <dolphin/os/OSRtc.h>
#include <dolphin/os/OSThread.h>
#include <dolphin/os/OSTime.h>
#include <dolphin/os/OSUtil.h>
#include <dolphin/base/PPCArch.h>
#include <dolphin/ai.h>
#include <dolphin/ar.h>
#include <dolphin/card.h>
#include <dolphin/dsp.h>
#include <dolphin/dvd.h>
#include <dolphin/exi.h>
#include <dolphin/gba.h>
#include <dolphin/gx/GXStruct.h>
#include <dolphin/mtx.h>
#include <dolphin/pad.h>
#include <dolphin/si.h>
#include <dolphin/vi.h>

#include <sonar/kit/card/card.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/fs.h>
#include <sonar/input.h>
#include <sonar/os.h>
#include <sonar/runtime.h>
#include <sonar/sonar.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

// The functions the game calls that no SDK header of the decompilation declares where the host can compile it: the
// game declares them at its call sites, which step 7 replaces. Here with the SDK's own signatures, from its sources.
extern "C" {
void ARQRemoveRequest(ARQRequest* request);
const DVDDiskID* CARDGetDiskID(s32 chan);
s32 CARDGetUniqueCode(s32 chan, u64* uniqueCode);
s32 CARDSetDiskID(s32 chan, const DVDDiskID* diskID);
void C_MTXLightFrustum(GC_Mtx m, f32 t, f32 b, f32 l, f32 r, f32 n, f32 scaleS, f32 scaleT, f32 transS,
                       f32 transT);
s32 EXIGetType(s32 chan, u32 dev, u32* type);
void OSInit(void);
void OSPanic(char* file, int line, char* msg, ...);
void OSReport(char* msg, ...);
void __OSReschedule(void);
u32 VIGetTvFormat(void);
}

namespace {

namespace fs = std::filesystem;

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("sdk_calls.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

using Fn = void (*)();
template <typename T> Fn fn(T* function) { return reinterpret_cast<Fn>(function); }

// Each function the game calls, so that the link fails for any the glue does not define.
const Fn called[] = {
    fn(&AIInit),
    fn(&AIInitDMA),
    fn(&AIRegisterDMACallback),
    fn(&AIStartDMA),
    fn(&ARAlloc),
    fn(&ARGetBaseAddress),
    fn(&ARGetSize),
    fn(&ARInit),
    fn(&ARQInit),
    fn(&ARQPostRequest),
    fn(&ARQRemoveRequest),
    fn(&CARDCheck),
    fn(&CARDCheckAsync),
    fn(&CARDClose),
    fn(&CARDCreate),
    fn(&CARDCreateAsync),
    fn(&CARDDelete),
    fn(&CARDDeleteAsync),
    fn(&CARDFormatAsync),
    fn(&CARDFreeBlocks),
    fn(&CARDGetDiskID),
    fn(&CARDGetResultCode),
    fn(&CARDGetSectorSize),
    fn(&CARDGetSerialNo),
    fn(&CARDGetStatus),
    fn(&CARDGetUniqueCode),
    fn(&CARDInit),
    fn(&CARDMountAsync),
    fn(&CARDOpen),
    fn(&CARDProbe),
    fn(&CARDProbeEx),
    fn(&CARDReadAsync),
    fn(&CARDRenameAsync),
    fn(&CARDSetAttributes),
    fn(&CARDSetAttributesAsync),
    fn(&CARDSetDiskID),
    fn(&CARDSetStatus),
    fn(&CARDSetStatusAsync),
    fn(&CARDUnmount),
    fn(&CARDWriteAsync),
    fn(&C_MTXFrustum),
    fn(&C_MTXLightFrustum),
    fn(&C_MTXLightPerspective),
    fn(&C_MTXLookAt),
    fn(&C_MTXOrtho),
    fn(&C_MTXPerspective),
    fn(&DCFlushRange),
    fn(&DCFlushRangeNoSync),
    fn(&DCInvalidateRange),
    fn(&DCStoreRange),
    fn(&DCStoreRangeNoSync),
    fn(&DSPAddTask),
    fn(&DSPCheckMailToDSP),
    fn(&DSPInit),
    fn(&DSPSendMailToDSP),
    fn(&DVDCancel),
    fn(&DVDChangeDir),
    fn(&DVDCheckDisk),
    fn(&DVDClose),
    fn(&DVDGetCommandBlockStatus),
    fn(&DVDGetCurrentDiskID),
    fn(&DVDGetDriveStatus),
    fn(&DVDGetTransferredSize),
    fn(&DVDInit),
    fn(&DVDOpen),
    fn(&DVDReadAsyncPrio),
    fn(&DVDReadPrio),
    fn(&EXIDeselect),
    fn(&EXIDma),
    fn(&EXIGetType),
    fn(&EXIImm),
    fn(&EXIImmEx),
    fn(&EXILock),
    fn(&EXISelect),
    fn(&EXISetExiCallback),
    fn(&EXISync),
    fn(&EXIUnlock),
    fn(&GBAGetProcessStatus),
    fn(&GBAInit),
    fn(&GBAJoyBootAsync),
    fn(&ICInvalidateRange),
    fn(&LCEnable),
    fn(&OSAllocFromHeap),
    fn(&OSCancelAlarm),
    fn(&OSCancelThread),
    fn(&OSClearContext),
    fn(&OSCreateAlarm),
    fn(&OSCreateHeap),
    fn(&OSCreateThread),
    fn(&OSDisableInterrupts),
    fn(&OSDisableScheduler),
    fn(&OSEnableInterrupts),
    fn(&OSEnableScheduler),
    fn(&OSFreeToHeap),
    fn(&OSGetArenaHi),
    fn(&OSGetArenaLo),
    fn(&OSGetCurrentContext),
    fn(&OSGetCurrentThread),
    fn(&OSGetProgressiveMode),
    fn(&OSGetResetButtonState),
    fn(&OSGetSoundMode),
    fn(&OSGetThreadPriority),
    fn(&OSGetTick),
    fn(&OSGetTime),
    fn(&OSInit),
    fn(&OSInitAlloc),
    fn(&OSInitMessageQueue),
    fn(&OSInitMutex),
    fn(&OSInitThreadQueue),
    fn(&OSIsThreadSuspended),
    fn(&OSIsThreadTerminated),
    fn(&OSLink),
    fn(&OSLockMutex),
    fn(&OSPanic),
    fn(&OSReceiveMessage),
    fn(&OSRegisterResetFunction),
    fn(&OSReport),
    fn(&__OSReschedule),
    fn(&OSResetSystem),
    fn(&OSRestoreInterrupts),
    fn(&OSResumeThread),
    fn(&OSSendMessage),
    fn(&OSSetAlarm),
    fn(&OSSetArenaLo),
    fn(&OSSetCurrentContext),
    fn(&OSSetCurrentHeap),
    fn(&OSSetProgressiveMode),
    fn(&OSSetSoundMode),
    fn(&OSSetThreadPriority),
    fn(&OSSleepThread),
    fn(&OSSuspendThread),
    fn(&OSTicksToCalendarTime),
    fn(&OSUnlink),
    fn(&OSUnlockMutex),
    fn(&OSWakeupThread),
    fn(&OSYieldThread),
    fn(&PADControlMotor),
    fn(&PADInit),
    fn(&PADRead),
    fn(&PADRecalibrate),
    fn(&PADReset),
    fn(&PADSetSpec),
    fn(&PPCSync),
    fn(&PSMTXConcat),
    fn(&PSMTXCopy),
    fn(&PSMTXIdentity),
    fn(&PSMTXInverse),
    fn(&PSMTXMultVec),
    fn(&PSMTXMultVecArray),
    fn(&PSMTXMultVecArraySR),
    fn(&PSMTXMultVecSR),
    fn(&PSMTXQuat),
    fn(&PSMTXRotAxisRad),
    fn(&PSMTXRotRad),
    fn(&PSMTXScale),
    fn(&PSMTXTrans),
    fn(&PSMTXTranspose),
    fn(&PSVECDistance),
    fn(&SIDisablePolling),
    fn(&SIEnablePolling),
    fn(&SIGetResponse),
    fn(&SIGetStatus),
    fn(&SIGetTypeAsync),
    fn(&SIIsChanBusy),
    fn(&SIProbe),
    fn(&SIRefreshSamplingRate),
    fn(&SIRegisterPollingHandler),
    fn(&SISetCommand),
    fn(&SITransfer),
    fn(&SIUnregisterPollingHandler),
    fn(&VIConfigure),
    fn(&VIFlush),
    fn(&VIGetDTVStatus),
    fn(&VIGetNextField),
    fn(&VIGetRetraceCount),
    fn(&VIGetTvFormat),
    fn(&VIInit),
    fn(&VISetBlack),
    fn(&VISetNextFrameBuffer),
    fn(&VISetPostRetraceCallback),
    fn(&VISetPreRetraceCallback),
    fn(&VIWaitForRetrace),
};

void write_file(const fs::path& path, const std::vector<u8>& bytes) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    CHECK(out.good());
}

std::atomic<uint64_t> clock_ns{0};

// The thread the test starts: one message to the queue it is given.
int token;
void* send_token(void* queue) {
    OSSendMessage(static_cast<OSMessageQueue*>(queue), &token, OS_MESSAGE_NOBLOCK);
    return nullptr;
}
alignas(32) u8 thread_stack[16 * 1024];

s32 card_result = 1;
int card_callbacks = 0;
void on_card(s32, s32 result) {
    card_result = result;
    card_callbacks++;
}

int arq_callbacks = 0;
void on_arq(uaddr) { arq_callbacks++; }

void heap() {
    void* lo = OSGetArenaLo();
    void* hi = OSGetArenaHi();
    CHECK(lo != nullptr && hi > lo);
    lo = OSInitAlloc(lo, hi, 1);
    const int handle = OSCreateHeap(lo, hi);
    CHECK(handle == 0);
    OSSetCurrentHeap(handle);
    void* block = OSAllocFromHeap(handle, 256);
    CHECK(block != nullptr && (reinterpret_cast<uintptr_t>(block) & 31) == 0);
    OSFreeToHeap(handle, block);
}

void thread_and_queue() {
    OSMessageQueue queue;
    OSMessage slots[1];
    OSInitMessageQueue(&queue, slots, 1);
    OSThread thread;
    CHECK(OSCreateThread(&thread, send_token, &queue, thread_stack + sizeof thread_stack, sizeof thread_stack, 10, 0));
    OSResumeThread(&thread);
    OSMessage message = nullptr;
    CHECK(OSReceiveMessage(&queue, &message, OS_MESSAGE_BLOCK));
    CHECK(message == &token);
    CHECK(OSIsThreadTerminated(&thread));
}

void file_read() {
    DVDInit();
    const DVDDiskID* id = DVDGetCurrentDiskID();
    CHECK(id != nullptr && std::memcmp(id->gameName, "GPOE", 4) == 0 && std::memcmp(id->company, "8P", 2) == 0);
    DVDFileInfo file;
    CHECK(DVDOpen(const_cast<char*>("a.bin"), &file));
    CHECK(file.length == 64);
    alignas(32) u8 bytes[64] = {};
    CHECK(DVDReadPrio(&file, bytes, 64, 0, 2) == 64);
    bool same = true;
    for (int i = 0; i < 64; i++)
        same = same && bytes[i] == static_cast<u8>(i * 3 + 1);
    CHECK(same);
    CHECK(DVDClose(&file));
}

void card() {
    CARDInit();
    const sl_memcard_card_desc desc{.name = "osp-calls", .size_mbits = 0};
    CHECK(sl_memcard_insert(0, &desc) == SL_OK);
    static u8 work[CARD_WORKAREA_SIZE];
    CHECK(CARDMountAsync(0, work, on_card, on_card) == CARD_RESULT_READY);
    sl_os_irq_dispatch();
    CHECK(card_callbacks == 1 && card_result == CARD_RESULT_READY);

    CARDFileInfo file;
    CHECK(CARDCreate(0, "osp_sdk_calls", 8192, &file) == CARD_RESULT_READY);
    // The SDK writes whole sectors.
    alignas(32) static u8 data[8192];
    for (int i = 0; i < 8192; i++)
        data[i] = static_cast<u8>(i * 5 + 7);
    CHECK(CARDWriteAsync(&file, data, sizeof data, 0, on_card) == CARD_RESULT_READY);
    sl_os_irq_dispatch();
    CHECK(card_callbacks == 2 && card_result == CARD_RESULT_READY);
    alignas(32) static u8 back[8192];
    CHECK(CARDReadAsync(&file, back, sizeof back, 0, on_card) == CARD_RESULT_READY);
    sl_os_irq_dispatch();
    CHECK(card_callbacks == 3 && card_result == CARD_RESULT_READY);
    CHECK(std::memcmp(data, back, sizeof data) == 0);
    CHECK(CARDClose(&file) == CARD_RESULT_READY);
    CHECK(CARDUnmount(0) == CARD_RESULT_READY);
}

void retrace() {
    VIInit();
    const u32 before = VIGetRetraceCount();
    VIWaitForRetrace();
    CHECK(VIGetRetraceCount() == before + 1);
}

void pad() {
    CHECK(PADInit());
    PADStatus status[4];
    CHECK((PADRead(status) & 0x80000000u) != 0);
    CHECK(status[0].err == PAD_ERR_NONE);
    CHECK((status[0].button & PAD_BUTTON_A) != 0);
}

void arq_copy() {
    u32 blocks[2];
    ARInit(blocks, 2);
    ARQInit();
    const u32 at = ARAlloc(0x40);
    alignas(32) u8 source[0x40];
    alignas(32) u8 back[0x40] = {};
    for (int i = 0; i < 0x40; i++)
        source[i] = static_cast<u8>(i * 7 + 1);
    ARQRequest up;
    ARQRequest down;
    ARQPostRequest(&up, 0x2A, 0, 0, reinterpret_cast<uaddr>(source), at, sizeof source, on_arq);
    ARQPostRequest(&down, 0x2A, 1, 0, at, reinterpret_cast<uaddr>(back), sizeof back, on_arq);
    sl_os_irq_dispatch();
    CHECK(arq_callbacks == 2);
    CHECK(std::memcmp(source, back, sizeof back) == 0);
}

void matrix_product() {
    GC_Mtx move;
    GC_Mtx scale;
    GC_Mtx both;
    PSMTXTrans(move, 1.0f, 2.0f, 3.0f);
    PSMTXScale(scale, 2.0f, 2.0f, 2.0f);
    PSMTXConcat(move, scale, both);
    const f32 want[3][4] = {{2, 0, 0, 1}, {0, 2, 0, 2}, {0, 0, 2, 3}};
    CHECK(std::memcmp(both, want, sizeof want) == 0);
}

} // namespace

int main() {
    for (Fn function : called)
        CHECK(function != nullptr);

    // A disc of game GPOE, maker 8P, with one file, and the card kit's cards kept in memory (no user mount).
    const fs::path dir = fs::path(OSP_SDK_CALLS_DIR);
    std::error_code ec;
    fs::remove_all(dir, ec);
    std::vector<u8> boot(0x440, 0);
    std::memcpy(boot.data(), "GPOE8P", 6);
    write_file(dir / "sys" / "boot.bin", boot);
    std::vector<u8> file(64);
    for (int i = 0; i < 64; i++)
        file[i] = static_cast<u8>(i * 3 + 1);
    write_file(dir / "files" / "a.bin", file);

    sl_init_desc init{};
    init.log_level = SL_LOG_OFF;
    init.flags = SL_INIT_NO_LOG_FILE;
    CHECK(sl_init(&init) == SL_OK);
    sl_os_desc os{};
    sl_os_calendar start{};
    os.deterministic = 1;
    os.time_fn = [](void*) { return clock_ns.load(); };
    start.year = 2000;
    start.month = 1;
    start.day = 1;
    os.start_calendar = &start;
    CHECK(sl_os_start(&os) == SL_OK);
    sl_os_thread_desc main_thread{};
    main_thread.name = "osp-main";
    sl_os_thread self{};
    CHECK(sl_os_thread_attach(&main_thread, &self) == SL_OK);
    sl_fs_desc fs_desc{};
    fs_desc.io_threads = 1;
    fs_desc.flags = SL_FS_INIT_NO_USER_MOUNT;
    CHECK(sl_fs_init(&fs_desc) == SL_OK);
    const std::string root = dir.string();
    const sl_mount_desc mount{
        .name = "osptest", .host_path = root.c_str(), .flags = 0, .importer = nullptr, .importer_version = 0};
    sl_mount mounted{};
    CHECK(sl_fs_mount(&mount, &mounted) == SL_OK);

    // One gamepad on port 0 holding A, which the retrace reads.
    sl_input_desc input{};
    CHECK(sl_input_init(&input) == SL_OK);
    sl_input_device_desc device{};
    device.kind = SL_INPUT_DEVICE_GAMEPAD;
    device.backend_id = 1;
    device.persistent_id = 1;
    const sl_input_device gamepad = sl_input_device_add(&device, 0);
    const sl_input_event press{10, SL_INPUT_EVENT_GAMEPAD_BUTTON, SL_INPUT_GAMEPAD_SOUTH, 1};
    CHECK(gamepad.id != 0 && sl_input_device_event(gamepad, &press) == SL_OK);
    sl_runtime_desc runtime{};
    runtime.deterministic = 1;
    CHECK(sl_runtime_start(&runtime) == SL_OK);

    sl_dolphin_sdk_desc sdk{};
    sdk.disc = "osptest:";
    CHECK(sl_dolphin_sdk_init(&sdk) == SL_OK);
    if (failures == 0) {
        OSInit();
        heap();
        thread_and_queue();
        file_read();
        card();
        retrace();
        pad();
        arq_copy();
        matrix_product();
    }

    sl_dolphin_sdk_shutdown();
    sl_runtime_stop();
    sl_input_shutdown();
    sl_fs_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    sl_shutdown();
    fs::remove_all(dir, ec);
    if (failures != 0)
        std::printf("osp_sdk_calls: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
