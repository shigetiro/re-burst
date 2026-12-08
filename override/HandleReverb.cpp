// sonar-override: psov3 .text:0x803BEEFC portability
// Typed-float C implementation of HandleReverb using exact single-precision helpers (sonar/legacy/fp.h). Keeps the
// console's arithmetic and predelay bug (preDelayCurrent[k] never advances, giving a one-sample predelay) bit for bit,
// while guarding the stray 0x1b8 write (float index 110) so short predelay buffers (<= 110 frames) cannot overflow.
#include <sonar/legacy/fp.h>

#include <stdint.h>
#include <string.h>

static void reverb_comb_stage(SoundReverbDelay *d, f32 fb, const f32 *in, f32 *out, int add) {
    uint32_t w = (uint32_t)d->writeOffset >> 2;
    uint32_t r = (uint32_t)d->readOffset >> 2;
    const uint32_t len = (uint32_t)d->byteLength >> 2;
    f32 *const s = d->samples;
    f32 last = d->last;
    uint32_t i = 0;
    while (i < 160u) {
        if (w < len && r < len) {
            uint32_t chunk = 160u - i;
            const uint32_t tw = len - w;
            const uint32_t tr = len - r;
            if (tw < chunk)
                chunk = tw;
            if (tr < chunk)
                chunk = tr;
            const uint32_t end = i + chunk;
            if (add) {
                for (; i < end; ++i, ++w, ++r) {
                    s[w] = sl_fp_madds_f(fb, last, in[i]);
                    last = s[r];
                    out[i] = sl_fp_adds_f(out[i], last);
                }
            } else {
                for (; i < end; ++i, ++w, ++r) {
                    s[w] = sl_fp_madds_f(fb, last, in[i]);
                    last = s[r];
                    out[i] = last;
                }
            }
            if (w == len)
                w = 0;
            if (r == len)
                r = 0;
        } else {
            s[w] = sl_fp_madds_f(fb, last, in[i]);
            if (++w == len)
                w = 0;
            last = s[r];
            if (++r == len)
                r = 0;
            out[i] = add ? sl_fp_adds_f(out[i], last) : last;
            ++i;
        }
    }
    d->writeOffset = (s32)(w << 2);
    d->readOffset = (s32)(r << 2);
    d->last = last;
}

static void reverb_allpass_stage(SoundReverbDelay *d, f32 coloration, f32 *buf) {
    uint32_t w = (uint32_t)d->writeOffset >> 2;
    uint32_t r = (uint32_t)d->readOffset >> 2;
    const uint32_t len = (uint32_t)d->byteLength >> 2;
    f32 *const s = d->samples;
    f32 last = d->last;
    uint32_t i = 0;
    while (i < 160u) {
        if (w < len && r < len) {
            uint32_t chunk = 160u - i;
            const uint32_t tw = len - w;
            const uint32_t tr = len - r;
            if (tw < chunk)
                chunk = tw;
            if (tr < chunk)
                chunk = tr;
            const uint32_t end = i + chunk;
            for (; i < end; ++i, ++w, ++r) {
                const f32 ap = sl_fp_madds_f(coloration, last, buf[i]);
                s[w] = ap;
                buf[i] = sl_fp_nmsubs_f(coloration, ap, last);
                last = s[r];
            }
            if (w == len)
                w = 0;
            if (r == len)
                r = 0;
        } else {
            const f32 ap = sl_fp_madds_f(coloration, last, buf[i]);
            s[w] = ap;
            if (++w == len)
                w = 0;
            buf[i] = sl_fp_nmsubs_f(coloration, ap, last);
            last = s[r];
            if (++r == len)
                r = 0;
            ++i;
        }
    }
    d->writeOffset = (s32)(w << 2);
    d->readOffset = (s32)(r << 2);
    d->last = last;
}

void HandleReverb(s32 *sptr, SoundReverb *rv, s32 k) {
    const f32 c0_3 = value0_3;
    const f32 c0_6 = value0_6;
    const f32 coloration = rv->coloration;
    const f32 damping = rv->damping;
    const f32 wet = sl_fp_muls_f(rv->mix, c0_6);
    const f32 dry = sl_fp_subs_f(c0_6, wet);

    SoundReverbDelay *const comb = &rv->comb[k * 3];
    SoundReverbDelay *const allPass = &rv->allPass[k * 3];
    const f32 fb0 = rv->feedback[k * 3 + 0];
    const f32 fb1 = rv->feedback[k * 3 + 1];
    const f32 fb2 = rv->feedback[k * 3 + 2];
    f32 lpLast = rv->lowPassLast[k];

    const int32_t preDelayFrames = rv->preDelayFrames;
    f32 *const pdBase = rv->preDelay[k];
    f32 *const pdCur = rv->preDelayCurrent[k];
    uint32_t pdWord = 0;
    const int pdWriteBug = preDelayFrames > 110;
    const int pdOverlap = pdWriteBug && (pdCur == pdBase + 110);
    if (preDelayFrames != 0) {
        f32 *pdNext = pdCur + 1;
        if (pdNext == pdBase + (preDelayFrames - 1))
            pdNext = pdBase;
        pdWord = (uint32_t)(uintptr_t)pdNext;
    }

    f32 xBuf[160];
    f32 inBuf[160];
    f32 accBuf[160];

    // Stage 0: convert samples and apply the original one-sample predelay behavior bit-for-bit.
    if (preDelayFrames == 0) {
        for (int i = 0; i < 160; ++i) {
            const f32 x = (f32)sptr[i];
            xBuf[i] = x;
            inBuf[i] = x;
        }
    } else if (!pdOverlap) {
        f32 prev = *pdCur;
        for (int i = 0; i < 160; ++i) {
            const f32 x = (f32)sptr[i];
            xBuf[i] = x;
            inBuf[i] = prev;
            prev = x;
        }
        *pdCur = prev;
    } else {
        for (int i = 0; i < 160; ++i) {
            const f32 x = (f32)sptr[i];
            xBuf[i] = x;
            inBuf[i] = *pdCur;
            *pdCur = x;
            memcpy(pdBase + 110, &pdWord, sizeof pdWord);
        }
    }

    // Stages 1-3: parallel comb filters (disjoint delay lines), preserving exact sl_fp_adds_f((c0 + c1) + c2) order.
    reverb_comb_stage(&comb[0], fb0, inBuf, accBuf, 0);
    reverb_comb_stage(&comb[1], fb1, inBuf, accBuf, 1);
    reverb_comb_stage(&comb[2], fb2, inBuf, accBuf, 1);

    // Stages 4-5: first two series all-pass filters.
    reverb_allpass_stage(&allPass[0], coloration, accBuf);
    reverb_allpass_stage(&allPass[1], coloration, accBuf);

    // Stage 6: low-pass damping filter.
    for (int i = 0; i < 160; ++i) {
        const f32 scaled = sl_fp_muls_f(accBuf[i], c0_3);
        lpLast = sl_fp_madds_f(damping, lpLast, scaled);
        accBuf[i] = lpLast;
    }

    // Stage 7: final all-pass filter.
    reverb_allpass_stage(&allPass[2], coloration, accBuf);

    // Stage 8: wet/dry mix and float-to-i32 truncation.
    for (int i = 0; i < 160; ++i) {
        const f32 dryPart = sl_fp_muls_f(dry, xBuf[i]);
        const f32 out = sl_fp_madds_f(wet, accBuf[i], dryPart);
        sptr[i] = sl_fp_fctiwz_i32((double)out);
    }

    if (pdWriteBug)
        memcpy(pdBase + 110, &pdWord, sizeof pdWord);

    rv->lowPassLast[k] = lpLast;
}
