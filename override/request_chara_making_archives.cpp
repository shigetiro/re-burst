// sonar-override: psov3 .text:0x8028E6B4 portability
// ADXF keeps an archive's partition record, AdxfPartitionInfo, in the buffer its loader is given, for as long as the
// game runs (afs_archive_toc_table), and the record starts with a pointer, next: on a 64-bit host its sector counts
// start at byte 0x11A, not the console's 0x116. The character maker's buffers, player_class_texture_buffer_00 to _18
// and chara_making_load_buffer, are sized for the console's record, so ADXF_GetPtStat would write 4 bytes past each
// class's and 2 past plZsmpnj.afs's. Each archive's record is host memory here of the host's size for the game's own
// counts, player_class_texture_archive_length and plZsmpnj.afs's 0x17A files, taken once and kept, as the console's
// buffers are. Everything else is the game's.
#include "pso/audio/Adxf.h"

#include <cstddef>
#include <cstdlib>

namespace {

// The bytes of a partition record of `files` files on this host, up to the record's alignment, so that the next
// record starts aligned.
constexpr size_t host_partition_record_size(s32 files) {
    return (offsetof(AdxfPartitionInfo, sector_counts) + static_cast<size_t>(files) * sizeof(u16) +
            alignof(AdxfPartitionInfo) - 1) /
           alignof(AdxfPartitionInfo) * alignof(AdxfPartitionInfo);
}

// plZsmpnj.afs's files, the count the game gives its load.
constexpr s32 shared_model_files = 0x17A;

static_assert(alignof(AdxfPartitionInfo) <= alignof(std::max_align_t), "calloc aligns the first record");

// The record of the textures of class archive `archive`, or of plZsmpnj.afs for 0x13: every record one after the
// other, in player_class_texture_archive_table's order and then plZsmpnj.afs's, in zeroed memory taken at the first
// call.
u8 *host_partition_record(s32 archive) {
    static u8 *const records = [] {
        size_t size = host_partition_record_size(shared_model_files);
        for (s32 files : player_class_texture_archive_length)
            size += host_partition_record_size(files);
        void *memory = std::calloc(size, 1);
        // The console's buffers are static storage, which a run always has.
        if (memory == NULL)
            std::abort();
        return static_cast<u8 *>(memory);
    }();
    size_t at = 0;
    for (s32 i = 0; i < archive; i++)
        at += host_partition_record_size(player_class_texture_archive_length[i]);
    return records + at;
}

} // namespace

void request_chara_making_archives(void) {
    s32 i;
    if (is_ready() != 0) {
        return;
    }
    for (i = 0; i < 0x13; i++) {
        if (is_ready() != 0) {
            return;
        }
        if (open_afs_file_wait_render(player_class_texture_archive_table[i].archiveId, player_class_texture_archive_table[i].archiveName, host_partition_record(i), player_class_texture_archive_length[i]) != 0) {
            if (is_ready() == 0) {
                return;
            }
            return;
        }
    }
    if (is_ready() != 0) {
        return;
    }
    if (open_afs_file_wait_render(0xDB, "PLZSMPNJ.AFS", host_partition_record(0x13), 0x17A) != 0) {
        if (is_ready() == 0) {
            return;
        }
    }
}
