// sonar-override: psov3 .text:0x801BE09C portability
// Player shared init: identical to TObjPlayer.cpp on desktop, and streams PlyMotionData.rlc into ARAM in 32 KiB chunks
// on Dreamcast instead of allocating a temporary 1.42 MiB Main-RAM buffer to stage the archive.
#if defined(__DREAMCAST__)
#include "pso/system/AramPool.h"
#include "pso/system/RlcArchive.h"
#include "pso/system/TGStream.h"
#include "pso/ui/window/TWindowSnapShot.h"
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#endif

void init_player_shared() {
    TObjPlayer::alloc_shared_buffers();
    TLobby::set_player_count(0);
    TObjPlayer::set_shared_count(1);
    TObjPlayer::set_shared_flag(0);
    lbl_805D5D7C = 0;
    alloc_player_motion_directory();
#if defined(__DREAMCAST__)
    {
        const char *path = get_player_motion_filename();
        const s32 total_size = TGStream::get_resource_file_size(path);
        const u32 chunk_bytes = 32768u;
        u8 *chunk = (u8 *)memalign(32, chunk_bytes);
        if (total_size > 0 && chunk != NULL && player_motion_aram_addr != 0) {
            TGStream stream(path, 0);
            s32 off = 0;
            while (off < total_size) {
                const s32 want = (total_size - off) < (s32)chunk_bytes ? (total_size - off) : (s32)chunk_bytes;
                const s32 got = stream.read_data(chunk, want);
                if (got <= 0)
                    break;
                if (player_motion_directory != NULL && off < player_motion_directory_size) {
                    const s32 dir_rem = player_motion_directory_size - off;
                    const s32 copy_n = got < dir_rem ? got : dir_rem;
                    memcpy((u8 *)player_motion_directory + off, chunk, (size_t)copy_n);
                }
                const s32 aligned = (got + 31) & ~31;
                if (aligned > got)
                    memset(chunk + got, 0, (size_t)(aligned - got));
                aram_transfer_sync(1, chunk, player_motion_aram_addr + off, aligned);
                off += got;
            }
        }
        free(chunk);
    }
#else
    load_player_motion_data();
    copy_player_motion_directory();
    upload_player_motion_data();
    free_player_motion_archive();
#endif
    load_target_cursor_models();
    load_player_footstamp();
    reset_client_quest_slot_table();
    shared_state_flags[0] = 0;
}
