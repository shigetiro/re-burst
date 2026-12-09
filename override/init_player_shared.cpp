// sonar-override: psov3 .text:0x801BE09C portability
// Player shared init: identical to TObjPlayer.cpp on desktop; on Dreamcast maps PlyMotionData.rlc directly from the
// VFS package onto player_motion_aram_addr (0 bytes of Main RAM) and reads only the compact motion directory header.
#if defined(__DREAMCAST__)
#include "preburst_seam.h"
#include "pso/system/RlcArchive.h"
#include "pso/system/TGStream.h"
#include "pso/ui/window/TWindowSnapShot.h"
#include <stdio.h>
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
        if (total_size > 0 && player_motion_aram_addr != 0) {
            char vfs_path[128];
            snprintf(vfs_path, sizeof vfs_path, "game:files/%s", path);
            (void)preburst_aram_map_file((uint32_t)player_motion_aram_addr, (uint32_t)total_size, vfs_path, 0);
            if (player_motion_directory != NULL && player_motion_directory_size > 0) {
                TGStream stream(path, 0);
                (void)stream.read_data(player_motion_directory, player_motion_directory_size);
            }
        }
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
