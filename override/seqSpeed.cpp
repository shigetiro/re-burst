// sonar-override: psov3 .text:0x803A4DDC portability
// The decompilation reaches seqInstance through a SynthSeqBss laid over seqNote: a structure that holds seqNote,
// seqInstance and seqMIDIPriority in the order the console's linker placed the three globals. The host's linker
// places them apart, so the write lands past seqNote and misses the sequence's sections. seqInstance is named here.
// Retired by the decompilation naming seqInstance directly, if the function still matches.
void seqSpeed(u32 id, s16 v) {
    SynthSeqInstance *n;
    u32 key = id & 0x7FFFFFFF;
    s32 h;

    for (n = seqActiveList; n != NULL; n = n->next) {
        if (n->publicId == key) {
            h = (n->index & 0x7FFFFFFF) | (id & 0x80000000);
            goto found;
        }
    }
    for (n = seqPausedList; n != NULL; n = n->next) {
        if (n->publicId == key) {
            h = (n->index & 0x7FFFFFFF) | (id & 0x80000000);
            goto found;
        }
    }
    h = -1;
found:
    if (!(h & 0x80000000)) {
        seqInstance[h].section[0].speed = v;
        seqInstance[h].section[1].speed = v;
        seqInstance[h].section[2].speed = v;
        seqInstance[h].section[3].speed = v;
        seqInstance[h].section[4].speed = v;
        seqInstance[h].section[5].speed = v;
        seqInstance[h].section[6].speed = v;
        seqInstance[h].section[7].speed = v;
        seqInstance[h].section[8].speed = v;
        seqInstance[h].section[9].speed = v;
        seqInstance[h].section[10].speed = v;
        seqInstance[h].section[11].speed = v;
        seqInstance[h].section[12].speed = v;
        seqInstance[h].section[13].speed = v;
        seqInstance[h].section[14].speed = v;
        seqInstance[h].section[15].speed = v;
    } else {
        seqInstance[h & 0x7FFFFFFF].syncCrossInfo.flags |= 0x20;
        seqInstance[h & 0x7FFFFFFF].syncCrossInfo.speed2 = v;
    }
}
