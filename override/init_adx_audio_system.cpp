// sonar-override: psov3 .text:0x8022780C portability
// ADX and MusyX boot: identical to MusicControl.cpp on desktop, and sized to the available ARAM budget on Dreamcast
// so MusyX and subsequent ARAlloc pools (floor sets, player motions, warnings) stay inside the allocated ARAM.
#include <dolphin/os.h>
#if defined(__DREAMCAST__)
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#endif
#include "preburst_seam.h"

void init_adx_audio_system(void) {
    s32 i;
    u32 musyx_aram = 0xC00000;

    const s32 bgm_buf_sizes[2] = {
        0x2D1E4,
#if defined(__DREAMCAST__)
        // Secondary ADX BGM player only streams (never receives .acx bulk loads like slot 0): 32.4 KiB stereo PCM +
        // 40 KiB (~1.0s) ADX compressed input ring saves 108 KiB of permanent Main RAM without audio underruns.
        0x121E4,
#else
        0x2D1E4,
#endif
    };
    bgm_stream_buffers[0] = xmalloc(bgm_buf_sizes[0]);
    bgm_stream_buffers[1] = xmalloc(bgm_buf_sizes[1]);
    se_stream_buffer = xmalloc(0xA924);
    adx_rna_work_buffer = static_cast<u8 *>(xmalloc(0xA000));
    gcrna_bridge_init_buffers(adx_rna_work_buffer, 0xA000, 5);
    adxt_init();
    setup_adx_file_systems(NULL);
    init_runtime_threads(NULL);
    SND_HOOKS hooks = snd_hooks;
    ARInit(ar_stack_index, 6);
    ARQInit();
    AIInit(NULL);
    VISetPostRetraceCallback(post_retrace_callback);
    VISetPreRetraceCallback(pre_retrace_callback);
    adxt_set_error_callback(adxt_error_callback_stub, 0);
#if defined(__DREAMCAST__)
    {
        void *direct_ptr = NULL;
        u32 direct_size = 0;
        const u32 total = ARGetSize();
        const u32 base = ARGetBaseAddress();
        if (sl_dolphin_sdk_get_aram(&direct_ptr, &direct_size) == SL_OK && direct_size > base && direct_size < total) {
            // Split ARAM mode (direct Main RAM base + SPU/paged upper DMA region): align MusyX to the direct region so
            // subsequent ARAlloc pools (TSetManager, PlyMotionData.rlc, warning, keyboard) land in the DMA region.
            musyx_aram = (direct_size - base) & ~0x1Fu;
        } else {
            const u32 usable = total > base ? (total - base) : 0u;
            if (usable < 0xF00000u) {
                if (usable > 0x480000u)
                    musyx_aram = (usable - 0x3A0000u) & ~0x1Fu;
                else
                    musyx_aram = (usable / 2u) & ~0x1Fu;
            }
        }
    }
#endif
    ARAlloc(musyx_aram);
    sndSetHooks(&hooks);
    sndInit(48, 48, 48, 4, 1, musyx_aram);
    adxt_set_error_callback(adxt_error_callback_stub, 0);
    for (i = 0; i < 2; i++) {
        adxt_players[i] = adx_create_stream_player(2, bgm_stream_buffers[i], bgm_buf_sizes[i]);
        if (adxt_players[i] == NULL) {
            file_debug_printf("can't create ADXT-BGM #%d", i);
        } else {
            set_auto_repeat(adxt_players[i], 2);
        }
    }
    for (i = 0; i < 1; i++) {
        adxt_players[2 + i] = adx_create_stream_player(1, (&se_stream_buffer)[i], 0xA924);
        if (adxt_players[2 + i] == NULL) {
            file_debug_printf("can't create ADXT-SE #%d", i);
        }
    }
    bgm_stream_buffer_total_size = bgm_buf_sizes[0] + bgm_buf_sizes[1];
    se_stream_buffer_size = 0xA924;
    music_active = 0;
    music_state = 0;
    lbl_805D62EC = NULL;
    music_fade_frames_remaining = 0;
    music_slot_entries[1][0] = 0;
    music_slot_entries[0][0] = 0;
    bgm_stream_active = 0;
}
