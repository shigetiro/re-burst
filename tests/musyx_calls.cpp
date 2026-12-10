// pre:burst's MusyX on sonarlib's kits/newsyx (sonarlib's docs/kits-and-formats.md, "NewSyX"): PSO's init order,
// 16-bit PCM stream as PSO plays its music (GcrnaStream.cpp: flags 0x30000, sndStreamARAMUpdate, sndStreamActivate),
// ADPCM stream (flags 0x10001), and the 80-frame custom Aux A delay round-trip regression check.
#include "musyx/musyx.h"
#include <dolphin/ai.h>
#include <dolphin/ar.h>

#include <sonar/audio.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/kit/newsyx/newsyx.h>
#include <sonar/os.h>
#include <sonar/sonar.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("musyx_calls.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

constexpr uint32_t kFrame = 160;
constexpr uint32_t kSamples = 0x1000; // PSO's stream buffer, 0x2000 bytes

std::vector<float> left;
std::vector<float> right;

void on_capture(void*, const float* samples, uint32_t frames, uint32_t channels, uint32_t) {
    for (uint32_t i = 0; i < frames; i++) {
        left.push_back(samples[i * channels]);
        right.push_back(samples[i * channels + 1]);
    }
}

u32 on_update(void*, u32, void*, u32, u32) { return 0; }

void* hook_malloc(u32 bytes) { return std::malloc(bytes); }
void hook_free(void* p) { std::free(p); }

float magnitude(float x) { return x < 0.0f ? -x : x; }

float level_at(uint32_t frame) {
    const size_t at = frame * kFrame + kFrame / 2;
    return at < left.size() ? left[at] : 0.0f;
}

} // namespace

int main() {
    sl_init_desc init{};
    init.log_level = SL_LOG_OFF;
    init.flags = SL_INIT_NO_LOG_FILE;
    CHECK(sl_init(&init) == SL_OK);
    sl_os_desc os{};
    os.deterministic = 1;
    CHECK(sl_os_start(&os) == SL_OK);
    sl_os_thread_desc main_thread{};
    main_thread.name = "preburst-main";
    sl_os_thread self{};
    CHECK(sl_os_thread_attach(&main_thread, &self) == SL_OK);
    sl_dolphin_sdk_desc sdk{};
    CHECK(sl_dolphin_sdk_init(&sdk) == SL_OK);

    sl_audio_desc audio{};
    audio.sink = SL_AUDIO_SINK_NULL;
    audio.pacing = SL_AUDIO_PACE_MANUAL;
    audio.frame_samples = kFrame;
    audio.frame_fn = [](void*, uint64_t) { sl_newsyx_frame(); };
    audio.capture_fn = on_capture;
    CHECK(sl_audio_init(&audio) == SL_OK);
    sl_newsyx_desc newsyx{};
    newsyx.struct_size = sizeof newsyx;
    CHECK(sl_newsyx_init(&newsyx) == SL_OK);

    // init_adx_audio_system's order.
    static u32 ar_stack[6];
    ARInit(ar_stack, 6);
    ARQInit();
    AIInit(nullptr);
    ARAlloc(0xC00000);
    SND_HOOKS hooks = {hook_malloc, hook_free};
    sndSetHooks(&hooks);
    CHECK(sndInit(48, 48, 48, 4, 1, 0xC00000) == 0);

    // GcrnaStream.cpp's stream, at 32000 Hz, MusyX's mix rate, host-endian PCM16: 384 then 768.
    static s16 buffer[kSamples];
    for (uint32_t i = 0; i < kSamples; i++)
        buffer[i] = i < kSamples / 2 ? 384 : 768;
    const u32 stream =
        sndStreamAllocEx(255, buffer, kSamples, 32000, 127, 64, 0, 0, 0, 0, 0x30000, on_update, 0, nullptr);
    CHECK(stream != 0xFFFFFFFFu);
    sndStreamARAMUpdate(stream, 0, kSamples, 0, 0);
    CHECK(sndStreamActivate(stream) == 1);

    CHECK(sl_audio_step(20) == SL_OK);
    CHECK(left.size() == 20u * kFrame);
    const float first = level_at(8);
    const float second = level_at(19);
    CHECK(first > 0.0f);
    CHECK(magnitude(second / first - 2.0f) < 0.02f);
    CHECK(left.size() == right.size() && magnitude(right[19 * kFrame] - left[19 * kFrame]) < 1e-6f);

    // ADPCM stream (flags bit 0).
    constexpr u32 kAdpcmSamples = 14 * 64;
    static u8 adpcm_buf[8 * 64 + 32];
    for (u32 i = 0; i < 64; ++i) {
        adpcm_buf[i * 8] = 0x05;
        for (u32 j = 1; j < 8; ++j)
            adpcm_buf[i * 8 + j] = 0x11;
    }
    SND_ADPCMSTREAM_INFO adpcm_info{};
    const u32 adpcm_stream =
        sndStreamAllocEx(255, adpcm_buf, kAdpcmSamples, 32000, 127, 64, 0, 0, 0, 0, 0x10001, on_update, 0, &adpcm_info);
    CHECK(adpcm_stream != 0xFFFFFFFFu);
    CHECK(sndStreamActivate(adpcm_stream) == 1);
    sndStreamARAMUpdate(adpcm_stream, 0, kAdpcmSamples, 0, 0);
    CHECK(sl_audio_step(4) == SL_OK);
    sndStreamFree(adpcm_stream);

    // Menu SFX + long-delay Aux A round-trip regression check (80 frames = 400 ms).
    struct LongAux {
        enum : u32 { kDelayFrames = 80 };
        std::vector<s32> ring = std::vector<s32>(kDelayFrames * kFrame, 0);
        u32 pos = 0;
        u32 calls = 0;
        static void fn(u8 reason, SND_AUX_INFO* info, void* user) {
            auto* self = static_cast<LongAux*>(user);
            if (reason != 0)
                return;
            ++self->calls;
            s32* l = info->data.bufferUpdate.left;
            s32* r = info->data.bufferUpdate.right;
            s32* s = info->data.bufferUpdate.surround;
            for (u32 i = 0; i < kFrame; ++i) {
                const s32 out = self->ring[self->pos];
                self->ring[self->pos] = l[i];
                self->pos = (self->pos + 1u) % static_cast<u32>(self->ring.size());
                l[i] = out;
                r[i] = out;
                s[i] = 0;
            }
        }
    };
    sndStreamFree(stream);
    CHECK(sl_audio_step(10) == SL_OK);
    LongAux aux{};
    sndSetAuxProcessingCallbacks(0, LongAux::fn, &aux, 0xFF, 0xFFFFFFFFu, nullptr, nullptr, 0xFF, 0xFFFFFFFFu);
    static s16 blip[kFrame * 4];
    for (u32 i = 0; i < kFrame * 4; ++i)
        blip[i] = 10000;
    const u32 blip_stream =
        sndStreamAllocEx(255, blip, kFrame * 4, 32000, 127, 64, 0, 127, 0, 0, 0x30000, on_update, 0, nullptr);
    CHECK(blip_stream != 0xFFFFFFFFu);
    sndStreamARAMUpdate(blip_stream, 0, kFrame * 4, 0, 0);
    CHECK(sndStreamActivate(blip_stream) == 1);
    const size_t aux_base = left.size();
    CHECK(sl_audio_step(6) == SL_OK);
    sndStreamFree(blip_stream);
    CHECK(sl_audio_step(130) == SL_OK);
    CHECK(aux.calls >= 120u);
    const float dc = left[aux_base + 30 * kFrame];
    float mid_ac = 0.0f;
    for (size_t i = aux_base + 30 * kFrame; i < aux_base + 72 * kFrame; ++i) {
        const float d = magnitude(left[i] - dc);
        if (d > mid_ac)
            mid_ac = d;
    }
    float echo_ac = 0.0f;
    for (size_t i = aux_base + 78 * kFrame; i < aux_base + 106 * kFrame; ++i) {
        const float d = magnitude(left[i] - dc);
        if (d > echo_ac)
            echo_ac = d;
    }
    const float end_dc = left[aux_base + 116 * kFrame];
    float end_ac = 0.0f;
    for (size_t i = aux_base + 116 * kFrame; i < left.size(); ++i) {
        const float d = magnitude(left[i] - end_dc);
        if (d > end_ac)
            end_ac = d;
    }
    CHECK(mid_ac == 0.0f);
    CHECK(echo_ac > 0.05f);
    CHECK(magnitude(end_dc - dc) < 160.0f / 32768.0f);
    CHECK(end_ac == 0.0f);
    sndSetAuxProcessingCallbacks(0, nullptr, nullptr, 0xFF, 0xFFFFFFFFu, nullptr, nullptr, 0xFF, 0xFFFFFFFFu);

    sl_newsyx_stats stats{};
    stats.struct_size = sizeof stats;
    CHECK(sl_newsyx_get_stats(&stats) == SL_OK);
    CHECK(stats.frames >= 20);
    CHECK(stats.voice_errors == 0);

    std::printf("musyx_calls: levels %g then %g\n", first, second);
    sl_newsyx_shutdown();
    sl_audio_shutdown();
    sl_dolphin_sdk_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    sl_shutdown();
    if (failures != 0) {
        std::printf("musyx_calls: %d failed\n", failures);
        return 1;
    }
    std::printf("musyx_calls: all passed\n");
    return 0;
}
