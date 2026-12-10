// sonar-override: psov3 .text:0x8024034C portability
// MusyX aux effects & SDIR bank setup: identical to SoundControlState.cpp on desktop; skips ReverbHI/Chorus delay
// buffers on Dreamcast (2-channel AICA output does not run 3-channel aux callbacks), reclaiming ~120 KiB of Main RAM.

s32 SoundControlState::init_sound_aux_effects() {
    s32 i;
    s32 result;
    u32 size;

    for (i = 0; i < ARRAY_COUNT(sound_request_voices); i++) {
        sound_request_voices[i].set_owner(this);
    }
    tick = OSGetTick();
    elapsed = 0;
    voice_volume_adjustment = 0;
    route_pos = -1;
    route = NULL;
    group_state = -1;
    stack[0] = 0;
    depth = 0;
    set_output_mode(1);
    memset(sound_bin_data, 0, sizeof(sound_bin_data));
    result = open_afs_file_wait_render(0, "SOUND.BIN", sound_bin_data, 160);
    if (result != 0) {
        return 1;
    }
    reverb_level = 0.0f;
    reverb.disabled = 0;
    reverb.parameterTime = 2.0f;
    reverb.parameterPreDelay = 0.1f;
    reverb.parameterDamping = 0.6f;
    reverb.parameterColoration = 0.9f;
    reverb.parameterCrossTalk = 0.0f;
    reverb.parameterMix = 1.0f;
    chorus.baseDelay = 15;
    chorus.variation = 0;
    chorus.period = 500;
#if !defined(__DREAMCAST__)
    sndAuxCallbackPrepareReverbHI(&reverb);
    sndAuxCallbackPrepareChorus(&chorus);
    sndSetAuxProcessingCallbacks(0, sndAuxCallbackReverbHI, &reverb, 0xFF, 0, sndAuxCallbackChorus, &chorus, 0xFF,
                                 0);
#endif
    memset(musyx_sdir_buffers, 0, 38 * sizeof(void *));
    for (i = 0; i < ARRAY_COUNT(sound_bank_file_indices); i++) {
        size = (sound_bank_file_sizes[sound_bank_file_indices[i][2]] + 0x7FF) & ~0x7FF;
        musyx_sdir_buffers[i] = xmalloc(size);
        if (musyx_sdir_buffers[i] == NULL) {
            return 3;
        }
        memset(musyx_sdir_buffers[i], 0, size);
        AdxfHandle *handle = ADXF_OpenAfs(0, sound_bank_file_indices[i][2]);
        if (handle != NULL) {
            ADXF_ReadNw(handle, (s32)size / 0x800, musyx_sdir_buffers[i]);
            set_read_params(&handle, (s32)size / 0x800, musyx_sdir_buffers[i]);
            do {
                draw_loading_compass();
                run_disk_error_check();
                render_tick();
            } while (ADXF_GetStat(handle) != 3);
            reset_read_state();
            ADXF_Close(handle);
        } else {
            return 2;
        }
    }
    load_state = 1;
    return result;
}
