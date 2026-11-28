// sonar-override: psov3 .text:0x803CA774 portability
// Starts a stream from an ACX file in memory: a table of 32-bit numbers, big-endian, in place in the file's data as
// the importer copied it from the disc. The second number is the count of streams, and from byte 8 each stream has
// its offset from the table's start and its length. The count and the offset are read big-endian here, as the
// console read them.
#include <sonar/endian.h>

void ADXT_StartMemIdx(AdxtPlayer *player, u8 *table_data, s32 entry_index) {
    SjRingBuffer *ring_handle;
    stop_audio_stream(player);
    if (entry_index >= (s32)sl_load_be32(&((AdxtMemTableEntry *)table_data)[0].length) || entry_index < 0) {
        return;
    }
    adx_lock();
    ring_handle = (SjRingBuffer *)sj_memory_buffer_create(
        table_data + (s32)sl_load_be32(table_data + (entry_index + 1) * 8), 0x40000000);
    if (ring_handle == 0) {
        adx_unlock();
        adxerr_report("E8101207: can't create sj (ADXT_StartMemIdx)");
        return;
    }
    start_stream_playback(player, ring_handle);
    player->source_type = 2;
    player->sync_mode_flag = 0;
    adx_unlock();
}
