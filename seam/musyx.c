// SPDX-License-Identifier: GPL-3.0-or-later
// MusyX's sound groups through sonarlib's kits/newsyx. NewSyX parses the console big-endian .proj, .pool, and .sdir
// buffers directly in place without mutating them and without allocating host-converted shadow copies. On Dreamcast,
// .samp blobs stream directly from game:files/sound.bin into AICA aux RAM or LRU-cached VFS reads with zero Main RAM
// staging.
#include "preburst_seam.h"

#include <sonar/fs.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/kit/newsyx/newsyx.h>
#include <sonar/log.h>

#include <stddef.h>

uint32_t preburst_musyx_push(void* project, uint32_t project_size, uint16_t gid, void* samples, void* sdir,
                             uint32_t sdir_size, void* pool, uint32_t pool_size) {
    const size_t pool_bytes = pool != NULL ? (size_t)pool_size : 0u;
    const uint32_t taken = sl_newsyx_push_group(project, (size_t)project_size, gid, samples, 0u, sdir,
                                                (size_t)sdir_size, pool, pool_bytes);
    if (!taken)
        SL_ERROR("preburst.musyx", "group %u not pushed", (unsigned)gid);
    return taken;
}

uint32_t preburst_musyx_pop(void) { return sl_newsyx_pop_group(); }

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
    const size_t pool_bytes = pool != NULL ? (size_t)pool_size : 0u;
    const uint32_t taken = sl_newsyx_push_group_vfs(project, (size_t)project_size, gid, sound_afs, (uint64_t)off, sz,
                                                    sdir, (size_t)sdir_size, pool, pool_bytes);
    if (!taken)
        SL_ERROR("preburst.musyx", "group %u (AFS %d) not pushed", (unsigned)gid, (int)afs_index);
    return taken;
}
#endif
