// sonar-override: psov3 .text:0x803A5214 portability
// The decompilation reaches seqInstance through a SynthSeqBss laid over seqNote: a structure that holds seqNote,
// seqInstance and seqMIDIPriority in the order the console's linker placed the three globals. The host's linker
// places them apart, so the write lands past seqNote and misses the sequence. seqInstance is named here, and seqMute
// and seqSpeed stand for seqMuteCrossfade and seqSpeedCrossfade, which do the same through the SynthSeqBss.
// Retired by the decompilation naming seqInstance directly, in this function and its two helpers, if they still match.
void seqCrossFade(SynthCrossfade *ci, u32 *new_seqId, u8 irq_call) {
    SynthPlayPara pp;
    u32 seqId;
    u16 time;

    seqId = seqGetPrivateIdInline(ci->seqId1);

    if ((ci->flags & 4) != 0) {
        seqInstance[seqId].syncCrossInfo = *ci;
        seqInstance[seqId].syncActive = 1;
        seqInstance[seqId].syncSeqIdPtr = new_seqId;
        seqInstance[seqId].syncCrossInfo.flags &= ~4;
        *new_seqId = ci->seqId1 | 0x80000000;
        return;
    }

    if (irq_call) {
        time = ci->time1 < 5 ? 5 : ci->time1;
        if ((ci->flags & 1) != 0) {
            seqVolume(0, time, ci->seqId1, 2);
        } else if ((ci->flags & 0x40) != 0) {
            seqVolume(0, time, ci->seqId1, 3);
        } else {
            seqVolume(0, time, ci->seqId1, 1);
        }
    } else {
        if ((ci->flags & 1) != 0) {
            sndSeqVolume(0, ci->time1, ci->seqId1, 2);
        } else if ((ci->flags & 0x40) != 0) {
            sndSeqVolume(0, ci->time1, ci->seqId1, 3);
        } else {
            sndSeqVolume(0, ci->time1, ci->seqId1, 1);
        }
    }

    if (new_seqId == NULL) {
        return;
    }

    if ((ci->flags & 2) != 0) {
        if (seqGetPrivateIdInline(ci->seqId2) != 0xFFFFFFFF) {
            if (irq_call) {
                seqContinue(ci->seqId2);
                seqVolume(ci->vol2, ci->time2, ci->seqId2, 0);
                if ((ci->flags & 0x10) != 0) {
                    seqMute(ci->seqId2, ci->trackMute2[0], ci->trackMute2[1]);
                }
                if ((ci->flags & 0x20) != 0) {
                    seqSpeed(ci->seqId2, ci->speed2);
                }
            } else {
                sndSeqContinue(ci->seqId2);
                sndSeqVolume(ci->vol2, ci->time2, ci->seqId2, 0);
                if ((ci->flags & 0x10) != 0) {
                    sndSeqMute(ci->seqId2, ci->trackMute2[0], ci->trackMute2[1]);
                }
                if ((ci->flags & 0x20) != 0) {
                    sndSeqSpeed(ci->seqId2, ci->speed2);
                }
            }
            *new_seqId = ci->seqId2;
        } else {
            *new_seqId = 0xFFFFFFFF;
        }
    } else {
        pp.flags = 4;
        if ((ci->flags & 8) != 0) {
            pp.flags |= 0x10;
        }
        if ((ci->flags & 0x20) != 0) {
            pp.flags |= 2;
            pp.speed = ci->speed2;
        }
        if ((ci->flags & 0x10) != 0) {
            pp.flags |= 1;
            pp.trackMute[0] = ci->trackMute2[0];
            pp.trackMute[1] = ci->trackMute2[1];
        }
        pp.volume.time = ci->time2;
        pp.volume.target = ci->vol2;
        pp.numFaded = 0;
        if (irq_call != 0) {
            if ((*new_seqId = seqPlaySong(ci->gid2, ci->sid2, ci->arr2, &pp, 1, ci->studio2)) !=
                    0xFFFFFFFF &&
                (ci->flags & 0x80) != 0) {
                seqMute(*new_seqId, 0, 0);
            }
        } else {
            if ((*new_seqId = sndSeqPlayEx(ci->gid2, ci->sid2, ci->arr2, &pp, ci->studio2)) !=
                    0xFFFFFFFF &&
                (ci->flags & 0x80) != 0) {
                sndSeqMute(*new_seqId, 0, 0);
            }
        }
    }
}
