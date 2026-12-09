// sonar-override: psov3 .text:0x8023FFB8 portability
// Sound bank load start: identical to SoundControlState.cpp on desktop; on Dreamcast skips staging the multi-megabyte
// `.samp` file (index 3) in Main RAM because update_sound_bank_load streams/maps it directly from game:files/sound.bin
// into AICA SPU RAM or VFS-backed ARAM.
s32 SoundControlState::start_sound_bank_load(int id) {
    s32 i;
    s32 ret;
    if (ents[id].file_data[3] != 0) {
        xfree(ents[id].file_data[3]);
        ents[id].file_data[3] = 0;
    }
    if (ents[id].file_data[2] != 0) {
        xfree(ents[id].file_data[2]);
        ents[id].file_data[2] = 0;
    }
    if (ents[id].file_data[1] != 0) {
        xfree(ents[id].file_data[1]);
        ents[id].file_data[1] = 0;
    }
    if (ents[id].file_data[0] != 0) {
        xfree(ents[id].file_data[0]);
        ents[id].file_data[0] = 0;
    }
    for (i = 0; i < ARRAY_COUNT(bank_file_sizes); i++) {
        ents[id].file_index[i] = sound_bank_file_indices[id][i];
#if defined(__DREAMCAST__)
        if (i == 3) {
            bank_file_sizes[i] = 0;
            ents[id].file_data[i] = 0;
            bank_file_handles[i] = NULL;
            continue;
        }
#endif
        bank_file_sizes[i] = sound_bank_file_sizes[sound_bank_file_indices[id][i]];
        bank_file_sizes[i] = (bank_file_sizes[i] + 0x7FF) & ~0x7FF;
        ents[id].file_data[i] = xmalloc(bank_file_sizes[i]);
        if (ents[id].file_data[i] == 0) {
            ret = 3;
            goto fail;
        }
        bank_file_handles[i] = ADXF_OpenAfs(0, sound_bank_file_indices[id][i]);
        if (bank_file_handles[i] == NULL) {
            ret = 2;
            goto fail;
        }
    }
    for (i = 0; i < ARRAY_COUNT(bank_file_handles); i++) {
        if (bank_file_handles[i] == NULL)
            continue;
        ADXF_ReadNw(bank_file_handles[i], (s32)(bank_file_sizes[i] / 0x800), ents[id].file_data[i]);
        set_entry_params(&bank_file_handles[i], i, bank_file_sizes[i] / 0x800, ents[id].file_data[i]);
    }
    return 0;
fail:
    if (ents[id].file_data[3] != 0) {
        xfree(ents[id].file_data[3]);
        ents[id].file_data[3] = 0;
    }
    if (ents[id].file_data[2] != 0) {
        xfree(ents[id].file_data[2]);
        ents[id].file_data[2] = 0;
    }
    if (ents[id].file_data[1] != 0) {
        xfree(ents[id].file_data[1]);
        ents[id].file_data[1] = 0;
    }
    if (ents[id].file_data[0] != 0) {
        xfree(ents[id].file_data[0]);
        ents[id].file_data[0] = 0;
    }
    return ret;
}
