// sonar-override: psov3 .text:0x8023FCC0 seam
// The group's push hands MusyX its project, pool and sample directory in the host's order: preburst_musyx_push converts
// them (seam/musyx.c), with each file's size from the game's own table. Everything else is the game's.
#include "preburst_seam.h"

void SoundControlState::update_sound_bank_load() {
    s32 i;
    s32 j;
    s32 pos;
    s32 active;
    s32 done;
    s32 errors;
    s32 id;
    s32 file;
    u16 crc;
    if (route == NULL) {
        return;
    }
    load_state = SOUND_LOAD_BANKS;
    pos = route_pos;
    if (pos >= 0 && route[pos] == -1) {
        return;
    }
    if (pos == -1) {
        route_pos = 0;
        start_sound_bank_load(route[route_pos]);
        return;
    }
    errors = 0;
    done = 0;
    active = 0;
    if (pos >= 0) {
        for (i = 0; i < ARRAY_COUNT(bank_file_handles); i++) {
            if (bank_file_handles[i] != NULL) {
                active++;
                switch (ADXF_GetStat(bank_file_handles[i])) {
                case 2:
                case 1:
                    break;
                case 3:
                    done++;
                    break;
                case 4:
                default:
                    flush_checked_reads();
                    errors++;
                    break;
                }
            }
        }
    }
    if (errors == 0 && active != 0 && active == done) {
        for (j = 0; j < ARRAY_COUNT(bank_file_handles); j++) {
            if (bank_file_handles[j] != NULL) {
                ADXF_Close(bank_file_handles[j]);
                bank_file_handles[j] = NULL;
            }
        }
        clear_player_slot_tables(-1);
        id = route[route_pos];
        for (i = 0; i < 4; i++) {
#if defined(__DREAMCAST__)
            if (i == 3 && ents[id].file_data[3] == 0)
                continue;
#endif
            file = ents[id].file_index[i];
            crc = calculate_crc16_ccitt((const u8 *)ents[id].file_data[i], sound_bank_file_sizes[file]);
            if (crc != sound_bank_file_crc16[file]) {
                return;
            }
        }
#if defined(__DREAMCAST__)
        if (ents[id].file_data[3] == 0) {
            preburst_musyx_push_afs_samp(ents[id].file_data[0], sound_bank_file_sizes[ents[id].file_index[0]],
                                         sound_bank_group_ids[id], ents[id].file_index[3],
                                         musyx_sdir_buffers[ents[id].file_index[2] / 4],
                                         sound_bank_file_sizes[sound_bank_file_indices[ents[id].file_index[2] / 4][2]],
                                         ents[id].file_data[1], sound_bank_file_sizes[ents[id].file_index[1]]);
        } else
#endif
            preburst_musyx_push(ents[id].file_data[0], sound_bank_file_sizes[ents[id].file_index[0]],
                                sound_bank_group_ids[id], ents[id].file_data[3],
                                musyx_sdir_buffers[ents[id].file_index[2] / 4],
                                sound_bank_file_sizes[sound_bank_file_indices[ents[id].file_index[2] / 4][2]],
                                ents[id].file_data[1], sound_bank_file_sizes[ents[id].file_index[1]]);
        stack[depth + 1] = id;
        depth++;
        if (ents[id].file_data[3] != 0) {
            xfree(ents[id].file_data[3]);
            ents[id].file_data[3] = 0;
        }
        route_pos++;
        if (route[route_pos] >= 0) {
            start_sound_bank_load(route[route_pos]);
            return;
        }
        group_state = next_group_state;
        route = NULL;
        route_pos = -1;
        load_state = SOUND_LOAD_READY;
    }
}
