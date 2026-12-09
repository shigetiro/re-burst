// SPDX-License-Identifier: GPL-3.0-or-later
// MusyX's sound groups in the host's order. A group's project, pool and sample directory are the console's bytes,
// which MusyX's runtime read in place as big-endian records. The game's push and pop (SoundControlState's
// update_sound_bank_load and pop_sound_groups) call these instead of sndPushGroup and sndPopGroup, with the sizes the
// game keeps for each file. A push converts the group through kits/musyx and gives MusyX the kit's copies, which the
// runtime then reads and writes as it did the console's buffers. The copies are kept on a stack beside MusyX's own
// and freed when their group is popped.
#include "preburst_seam.h"

#include <sonar/fs.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/kit/musyx/musyx.h>
#include <sonar/log.h>

#include <stddef.h>

// MusyX's own push and pop (middleware/musyx/src/runtime/s_data.c), at the console's widths, as the game's types.h
// gives them.
uint32_t sndPushGroup(void* prj_data, uint16_t gid, void* samples, void* sdir, void* pool);
uint32_t sndPopGroup(void);

// As deep as MusyX's own stack of groups.
#define PUSHES_KEPT 128

// One push of the game's: the copies MusyX was given, NULL when MusyX refused them, and whether the push reached MusyX
// at all. A group the kit could not convert never reaches it, and neither does its pop.
typedef struct push {
    sl_musyx_group* group;
    int reached;
} push;

// The game's pushes not yet popped, in order. Only the game's thread pushes and pops.
static push pushes[PUSHES_KEPT];
static uint32_t depth;

uint32_t preburst_musyx_push(void* project, uint32_t project_size, uint16_t gid, void* samples, void* sdir,
                             uint32_t sdir_size, void* pool, uint32_t pool_size) {
    if (depth == PUSHES_KEPT) {
        SL_ERROR("preburst.musyx", "group %u not pushed: %u groups are pushed already", (unsigned)gid, (unsigned)depth);
        return 0;
    }
    sl_musyx_group* group = NULL;
    uint32_t pool_bytes = pool != NULL ? pool_size : 0;
    sl_result result =
        sl_musyx_group_to_host(project, project_size, gid, samples, sdir, sdir_size, pool, pool_bytes, &group);
    push* entry = &pushes[depth++];
    if (result != SL_OK) {
        SL_ERROR("preburst.musyx", "group %u not pushed: its data does not convert (%s)", (unsigned)gid,
                 sl_result_string(result));
        entry->group = NULL;
        entry->reached = 0;
        return 0;
    }
    entry->reached = 1;
    uint32_t taken = sndPushGroup(group->project, gid, (void*)group->samples, group->sdir, group->pool);
    if (!taken) {
        // MusyX did not take it, as the console's would not have: nothing of MusyX's points into the copies.
        sl_musyx_group_release(group);
        group = NULL;
    }
    entry->group = group;
    return taken;
}

uint32_t preburst_musyx_pop(void) {
    if (depth == 0)
        return sndPopGroup();
    push* entry = &pushes[--depth];
    if (!entry->reached)
        return 0;
    uint32_t popped = sndPopGroup();
    sl_musyx_group_release(entry->group);
    entry->group = NULL;
    return popped;
}

#if defined(__DREAMCAST__)
static uint32_t read_le32(const uint8_t b[4]) {
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

int32_t preburst_aram_map_file(uint32_t ar_addr, uint32_t size, const char* vfs_path, uint64_t file_offset) {
    return sl_dolphin_sdk_aram_map_file(ar_addr, size, vfs_path, file_offset) == SL_OK ? 1 : 0;
}

uint32_t preburst_musyx_push_afs_samp(void* project, uint32_t project_size, uint16_t gid, int32_t afs_index, void* sdir,
                                      uint32_t sdir_size, void* pool, uint32_t pool_size) {
    static const char* const sound_afs = "game:files/sound.bin";
    if (afs_index < 0)
        return 0;
    sl_file f = {0};
    if (sl_fs_open(sound_afs, 0, &f) != SL_OK) {
        SL_ERROR("preburst.musyx", "could not open %s for AFS entry %d", sound_afs, (int)afs_index);
        return 0;
    }
    uint8_t hdr[8];
    size_t got = 0;
    uint32_t off = 0, sz = 0;
    if (sl_fs_read(f, 0, hdr, 8, &got) == SL_OK && got == 8 && hdr[0] == 'A' && hdr[1] == 'F' && hdr[2] == 'S') {
        const uint32_t count = read_le32(hdr + 4);
        if ((uint32_t)afs_index < count) {
            uint8_t ent[8];
            if (sl_fs_read(f, 8u + (uint64_t)(uint32_t)afs_index * 8u, ent, 8, &got) == SL_OK && got == 8) {
                off = read_le32(ent);
                sz = read_le32(ent + 4);
            }
        }
    }
    (void)sl_fs_close(f);
    if (sz == 0) {
        SL_ERROR("preburst.musyx", "AFS entry %d not found in %s", (int)afs_index, sound_afs);
        return 0;
    }
    sl_musyx_bind_samp_file(sound_afs, off, sz);
    const uint32_t taken = preburst_musyx_push(project, project_size, gid, (void*)SL_MUSYX_SAMP_VFS_SENTINEL, sdir,
                                               sdir_size, pool, pool_size);
    sl_musyx_bind_samp_file(NULL, 0, 0);
    return taken;
}
#endif
