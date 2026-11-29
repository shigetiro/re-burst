// sonar-override: psov3 .text:0x803A4FC4 portability
// The decompilation reaches seqInstance through a SynthSeqBss laid over seqNote: a structure that holds seqNote,
// seqInstance and seqMIDIPriority in the order the console's linker placed the three globals. The host's linker
// places them apart, so the write lands past seqNote and misses the sequence's tracks. seqInstance is named here.
// Retired by the decompilation naming seqInstance directly, if the function still matches.
void seqMute(s32 seqId, s32 mask1, s32 mask2) {
    seqId = seqGetPrivateIdInline(seqId);
    if (seqId == 0xFFFFFFFF) {
        return;
    }

    if ((seqId & 0x80000000) == 0) {
        seqInstance[seqId].trackMute[0] = mask1;
        seqInstance[seqId].trackMute[1] = mask2;
    } else {
        seqId &= ~0x80000000;
        seqInstance[seqId].syncCrossInfo.flags |= 0x10;
        seqInstance[seqId].syncCrossInfo.trackMute2[0] = mask1;
        seqInstance[seqId].syncCrossInfo.trackMute2[1] = mask2;
    }
}
