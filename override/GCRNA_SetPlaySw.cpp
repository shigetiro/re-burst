// sonar-override: psov3 .text:0x803D4CA0 portability
// The console's boot left the core clock at 0x800000FC, which the unit's OS_CORE_CLOCK reads. A host maps nothing
// there, so this reads the SDK's global, __OSCoreClock in the SDK's headers, which the SDK kit defines and OSInit sets.
// Everything else is the game's.
extern "C" u32 __OSCoreClock;

void GCRNA_SetPlaySw(GcrnaStream *stream, s32 enabled) {
    s32 i;
    if (stream == 0) {
        return;
    }
    if (enabled == gcrna_get_play_switch(stream)) {
        return;
    }
    if (enabled == 1) {
        stream->samples_ready = 0;
        stream->callback_phase = 0;
        for (i = 0; i < stream->stream_count; i++) {
            sndStreamMixParameterEx(stream->stream_ids[i], gcrna_volume_table[-stream->output_volume],
                                    gcrna_pan_table[stream->pan[i] + 15], 127 - stream->surround_pan,
                                    (u32)(gcrna_volume_table[-stream->volume] * gcrna_volume_table[-stream->aux_a_send]) >> 7,
                                    (u32)(gcrna_volume_table[-stream->volume] * gcrna_volume_table[-stream->aux_b_send]) >> 7);
        }
        gcrna_interrupt_lock_enter();
        for (i = 0; i < stream->stream_count; i++) {
            if (sndStreamActivate(stream->stream_ids[i]) == 0) {
                gcrna_report_error("E1080502:sndStreamActivate fail.(GCRNA_SetPlaySw)\n");
                return;
            }
            stream->stream_started[i] = 0;
        }
        stream->flags |= 2;
        gcrna_interrupt_lock_leave();
    } else if (enabled == 0) {
        u32 wait;
        for (wait = 0; wait < __OSCoreClock; wait++) {
            if (gcrna_is_playback_settled(stream) == 1) {
                break;
            }
        }
        gcrna_interrupt_lock_enter();
        for (i = 0; i < stream->stream_count; i++) {
            if (stream->stream_ids[i] != 0xFFFFFFFF) {
                if (stream->stream_started[i] == 1) {
                    sndStreamDeactivate(stream->stream_ids[i]);
                    stream->stream_started[i] = 0;
                } else {
                    gcrna_report_error("E2011101:Illigal timing of STOP.(GCRNA_SetPlaySw)\n");
                }
            }
        }
        for (i = 0; i < stream->allocated_channels; i++) {
            SjRingBuffer *ring = stream->ring_buffers[i];
            ring->interface->reset(ring);
            memset(stream->buffers[i], 0, stream->buffer_size);
        }
        stream->flags &= 1;
        gcrna_interrupt_lock_leave();
    } else {
        gcrna_report_error("E1042603:Illigal prameter 'sw'.(GCRNA_SetPlaySw)\n");
    }
}
