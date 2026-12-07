// sonar-override: psov3 .text:0x803BEEFC portability
// Typed-float C implementation of HandleReverb using exact single-precision helpers (sonar/legacy/fp.h). Keeps the
// console's arithmetic and predelay bug (preDelayCurrent[k] never advances, giving a one-sample predelay) bit for bit,
// while guarding the stray 0x1b8 write (float index 110) so short predelay buffers (<= 110 frames) cannot overflow.
#include <sonar/legacy/fp.h>

#include <stdint.h>
#include <string.h>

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

    uint32_t cw0 = (uint32_t)comb[0].writeOffset >> 2;
    uint32_t cr0 = (uint32_t)comb[0].readOffset >> 2;
    const uint32_t clen0 = (uint32_t)comb[0].byteLength >> 2;
    f32 *const cs0 = comb[0].samples;
    f32 cl0 = comb[0].last;

    uint32_t cw1 = (uint32_t)comb[1].writeOffset >> 2;
    uint32_t cr1 = (uint32_t)comb[1].readOffset >> 2;
    const uint32_t clen1 = (uint32_t)comb[1].byteLength >> 2;
    f32 *const cs1 = comb[1].samples;
    f32 cl1 = comb[1].last;

    uint32_t cw2 = (uint32_t)comb[2].writeOffset >> 2;
    uint32_t cr2 = (uint32_t)comb[2].readOffset >> 2;
    const uint32_t clen2 = (uint32_t)comb[2].byteLength >> 2;
    f32 *const cs2 = comb[2].samples;
    f32 cl2 = comb[2].last;

    uint32_t aw0 = (uint32_t)allPass[0].writeOffset >> 2;
    uint32_t ar0 = (uint32_t)allPass[0].readOffset >> 2;
    const uint32_t alen0 = (uint32_t)allPass[0].byteLength >> 2;
    f32 *const as0 = allPass[0].samples;
    f32 al0 = allPass[0].last;

    uint32_t aw1 = (uint32_t)allPass[1].writeOffset >> 2;
    uint32_t ar1 = (uint32_t)allPass[1].readOffset >> 2;
    const uint32_t alen1 = (uint32_t)allPass[1].byteLength >> 2;
    f32 *const as1 = allPass[1].samples;
    f32 al1 = allPass[1].last;

    uint32_t aw2 = (uint32_t)allPass[2].writeOffset >> 2;
    uint32_t ar2 = (uint32_t)allPass[2].readOffset >> 2;
    const uint32_t alen2 = (uint32_t)allPass[2].byteLength >> 2;
    f32 *const as2 = allPass[2].samples;
    f32 al2 = allPass[2].last;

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

    for (int i = 0; i < 160; ++i) {
        const f32 x = (f32)sptr[i];
        f32 in = x;
        if (preDelayFrames != 0) {
            in = *pdCur;
            *pdCur = x;
            if (pdOverlap)
                memcpy(pdBase + 110, &pdWord, sizeof pdWord);
        }

        const f32 c0 = sl_fp_madds_f(fb0, cl0, in);
        const f32 c1 = sl_fp_madds_f(fb1, cl1, in);
        cs0[cw0] = c0;
        if (++cw0 == clen0)
            cw0 = 0;
        cs1[cw1] = c1;
        if (++cw1 == clen1)
            cw1 = 0;
        cl0 = cs0[cr0];
        if (++cr0 == clen0)
            cr0 = 0;
        cl1 = cs1[cr1];
        if (++cr1 == clen1)
            cr1 = 0;
        f32 acc = sl_fp_adds_f(cl0, cl1);

        const f32 c2 = sl_fp_madds_f(fb2, cl2, in);
        cs2[cw2] = c2;
        if (++cw2 == clen2)
            cw2 = 0;
        cl2 = cs2[cr2];
        if (++cr2 == clen2)
            cr2 = 0;
        acc = sl_fp_adds_f(acc, cl2);

        const f32 ap0 = sl_fp_madds_f(coloration, al0, acc);
        as0[aw0] = ap0;
        if (++aw0 == alen0)
            aw0 = 0;
        acc = sl_fp_nmsubs_f(coloration, ap0, al0);
        al0 = as0[ar0];
        if (++ar0 == alen0)
            ar0 = 0;

        const f32 ap1 = sl_fp_madds_f(coloration, al1, acc);
        as1[aw1] = ap1;
        if (++aw1 == alen1)
            aw1 = 0;
        acc = sl_fp_nmsubs_f(coloration, ap1, al1);
        al1 = as1[ar1];
        if (++ar1 == alen1)
            ar1 = 0;

        acc = sl_fp_muls_f(acc, c0_3);
        acc = sl_fp_madds_f(damping, lpLast, acc);
        lpLast = acc;

        const f32 ap2 = sl_fp_madds_f(coloration, al2, acc);
        as2[aw2] = ap2;
        if (++aw2 == alen2)
            aw2 = 0;
        acc = sl_fp_nmsubs_f(coloration, ap2, al2);
        al2 = as2[ar2];
        if (++ar2 == alen2)
            ar2 = 0;

        const f32 dryPart = sl_fp_muls_f(dry, x);
        const f32 out = sl_fp_madds_f(wet, acc, dryPart);
        sptr[i] = sl_fp_fctiwz_i32((double)out);
    }

    if (pdWriteBug)
        memcpy(pdBase + 110, &pdWord, sizeof pdWord);

    comb[0].writeOffset = (s32)(cw0 << 2);
    comb[0].readOffset = (s32)(cr0 << 2);
    comb[0].last = cl0;
    comb[1].writeOffset = (s32)(cw1 << 2);
    comb[1].readOffset = (s32)(cr1 << 2);
    comb[1].last = cl1;
    comb[2].writeOffset = (s32)(cw2 << 2);
    comb[2].readOffset = (s32)(cr2 << 2);
    comb[2].last = cl2;

    allPass[0].writeOffset = (s32)(aw0 << 2);
    allPass[0].readOffset = (s32)(ar0 << 2);
    allPass[0].last = al0;
    allPass[1].writeOffset = (s32)(aw1 << 2);
    allPass[1].readOffset = (s32)(ar1 << 2);
    allPass[1].last = al1;
    allPass[2].writeOffset = (s32)(aw2 << 2);
    allPass[2].readOffset = (s32)(ar2 << 2);
    allPass[2].last = al2;

    rv->lowPassLast[k] = lpLast;
}
