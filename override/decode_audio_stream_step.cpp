// sonar-override: psov3 .text:0x803C0238 portability
// One step of a stream's decoding. Before it gives the decoder the next blocks, it checks the stream's data, in place
// and big-endian as the importer copied it from the disc, for an ADX footer: the 16-bit 0x8001, which ends the
// stream. That check is in feed_audio_stream_decoder, an inline function of the unit that has no address of its own
// and only this caller, so its body is here, line for line but for that read, which is big-endian, as the console
// read it. Its h is this step's, and its early returns, which went back to this step, leave the do-while instead.
// The unit's drain_audio_stream_decoder and skip_audio_stream_decoder read nothing of the data and stay its own.
#include <sonar/endian.h>

void decode_audio_stream_step(AudioStreamInputState *st) {
    AdxbDecoder *h = st->decoder;
    if (h->get_state() == 0) {
        do {
            SjRingBuffer *s = st->source;
            s32 need;
            if (st->stop_when_drained == 1 && s->interface->get_available(s, 1) == 0) {
                st->state = 3;
                break;
            }
            s->interface->get_chunk(s, 1, 0x7FFFFFFF, &st->src_chunk);
            // An ADX footer ends the stream before the next block is submitted.
            if (h->get_format() == 0 && st->src_chunk.size >= 2 && sl_load_be16(st->src_chunk.data) == 0x8001) {
                st->state = 3;
                s->interface->unget_chunk(s, 1, &st->src_chunk);
                break;
            }
            if (st->decoded_samples >= st->decoder->get_total_samples()) {
                st->state = 3;
                s->interface->unget_chunk(s, 1, &st->src_chunk);
                break;
            }
            need = st->decoder->get_block_samples();
            if (st->rings[0]->interface->get_available(st->rings[0], 0) / 2 < need) {
                s->interface->unget_chunk(s, 1, &st->src_chunk);
                break;
            }
            if (h->get_format() == 10) {
                s->interface->unget_chunk(s, 1, &st->src_chunk);
            }
            h->set_source(st->src_chunk.data, st->src_chunk.size);
            h->start();
        } while (0);
    }
    adxb_exec_handle(h);
    if (h->get_state() == 3) {
        drain_audio_stream_decoder(st);
    }
    // Format 10 also updates the counters outside the output-ring path.
    if (h->format == 10) {
        skip_audio_stream_decoder(st);
    }
}
