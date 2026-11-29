// sonar-override: psov3 .text:0x802405B0 seam
// Each group's pop frees the host's copies its push made (seam/musyx.c). Everything else is the game's.
#include "preburst_seam.h"

s32 SoundControlState::pop_sound_groups(s32 pop_all) {
    s32 idx;
    s32 n;
    fade_voice_channels(0);
    reset_sound_group_fade();
    if (group_state == -1) {
        return 8;
    }
    if (pop_all == 0) {
        while ((n = depth) > 0) {
            idx = stack[n];
            if (idx < 4) {
                break;
            }
            preburst_musyx_pop();
            if (ents[idx].file_data[3] != NULL) {
                xfree(ents[idx].file_data[3]);
                ents[idx].file_data[3] = NULL;
            }
            if (ents[idx].file_data[2] != NULL) {
                xfree(ents[idx].file_data[2]);
                ents[idx].file_data[2] = NULL;
            }
            if (ents[idx].file_data[1] != NULL) {
                xfree(ents[idx].file_data[1]);
                ents[idx].file_data[1] = NULL;
            }
            if (ents[idx].file_data[0] != NULL) {
                xfree(ents[idx].file_data[0]);
                ents[idx].file_data[0] = NULL;
            }
            depth--;
        }
        group_state = 0;
    } else {
        while ((n = depth) > 0) {
            idx = stack[n];
            preburst_musyx_pop();
            if (ents[idx].file_data[3] != NULL) {
                xfree(ents[idx].file_data[3]);
                ents[idx].file_data[3] = NULL;
            }
            if (ents[idx].file_data[2] != NULL) {
                xfree(ents[idx].file_data[2]);
                ents[idx].file_data[2] = NULL;
            }
            if (ents[idx].file_data[1] != NULL) {
                xfree(ents[idx].file_data[1]);
                ents[idx].file_data[1] = NULL;
            }
            if (ents[idx].file_data[0] != NULL) {
                xfree(ents[idx].file_data[0]);
                ents[idx].file_data[0] = NULL;
            }
            depth--;
        }
        group_state = -1;
    }
    return 0;
}
