// sonar-override: psov3 .text:0x803A5A78 portability
// The decompilation reaches seqMIDIPriority through a SynthSeqBss laid over seqNote: a structure that holds seqNote,
// seqInstance and seqMIDIPriority in the order the console's linker placed the three globals. The host's linker
// places them apart, so the write lands past seqNote and misses the channels' priorities. seqMIDIPriority is named
// here, and DoPrgChange, the file's program change on the globals, stands for DoPrgChangeBss, the same through the
// SynthSeqBss. Retired by the decompilation naming seqMIDIPriority directly, if the function still matches.
SynthSeqEvent *HandleEvent(SynthSeqEvent *event, u8 secIndex, u32 *loopFlag) {
    SynthSeqPatternState *pa;
    SynthSeqNoteData *pe;
    s32 velocity;
    s32 key;
    u8 midi;
    u16 macId;
    SynthSeqNote *note;
    SynthSeqTrackEntry *tEntry;
    SynthSeqPatternState *pattern;
    u32 *pTab;
    SynthSeqPattern *pptr;

    switch (event->type) {
    case 4:
        tEntry = event->info.trackAddr;
        pattern = &seqCurrent->pattern[event->trackId];
        pTab = (u32 *)ARR_PTR(seqCurrent->arrbase, seqCurrent->arrbase->pTab);
        pptr = (SynthSeqPattern *)ARR_PTR(seqCurrent->arrbase, pTab[tEntry->pattern]);
        pattern->addr = (SynthSeqNoteData *)&pptr->noteData;
        pattern->lTime = 0;
        pattern->baseTime = tEntry->time;
        pattern->patternInfo = tEntry;
        InitStream(&pattern->pitchBend, pptr->pitchBend);
        pattern->pitchBend.value = 0x2000;
        InitStream(&pattern->modulation, pptr->modulation);
        pattern->modulation.value = 0;
        pattern->midi = ((u8 *)ARR_PTR(seqCurrent->arrbase, seqCurrent->arrbase->tmTab))[event->trackId];
        if (tEntry->prgChange != 0xff) {
            DoPrgChange(seqCurrent, tEntry->prgChange, pattern->midi);
        }
        if (tEntry->velocity != 0xff) {
            inpSetMidiCtrl(7, pattern->midi, seqCurrentId, tEntry->velocity);
        }
        break;

    case 0:
        pe = event->info.pattern.addr;
        pa = event->info.pattern.base;
        key = pe->key;
        velocity = pe->velocity;
        midi = pa->midi;

        if ((key & 0x80) != 0) {
            switch (velocity) {
            case 0:
                DoPrgChange(seqCurrent, key & 0x7f, midi);
                break;
            case 1:
                inpSetMidiCtrl(0x82, midi, seqCurrentId, key & 0x7f);
                break;
            default:
                if ((velocity & 0x80) != 0x80) {
                    break;
                }
                switch (velocity & 0x7f) {
                case 0x68:
                    if (seqCurrent->syncActive) {
                        seqCrossFade(&seqCurrent->syncCrossInfo, seqCurrent->syncSeqIdPtr, 1);
                        seqCurrent->syncActive = 0;
                    }
                    break;
                case 0x69:
                    seqMIDIPriority[seqCurrentId][midi] = key & 0x7f;
                    break;
                case 0x6a:
                    seqMIDIPriority[seqCurrentId][midi] = (key & 0x7f) + 0x80;
                    break;
                case 0x79:
                    inpResetMidiCtrl(midi, seqCurrentId, 0);
                    break;
                case 0x7b:
                    KeyOffNotes();
                    break;
                default:
                    inpSetMidiCtrl(velocity & 0x7f, midi, seqCurrentId, key & 0x7f);
                    break;
                }
            }
            break;
        }

        if ((seqCurrent->trackMute[event->trackId / 32] & (1 << (event->trackId & 0x1f))) != 0) {
            if ((macId = seqCurrent->prgState[midi].macId) != 0xffff) {
                key += pa->patternInfo->data.note.transpose;
                key = key > 0x7f ? 0x7f : key < 0 ? 0 : key;

                velocity += pa->patternInfo->data.note.velocityAdd;
                velocity = velocity > 0x7f ? 0x7f : velocity < 0 ? 0 : velocity;

                if ((note = AllocateNote(event->time + pe->length, secIndex)) != NULL) {
                    if ((note->id = synthStartSound(
                             macId, seqCurrent->prgState[midi].priority, seqCurrent->prgState[midi].maxVoices,
                             key, velocity, 64, midi, seqCurrentId, secIndex, 0, event->trackId,
                             seqCurrent->trackVolGroup[event->trackId], seqFadeOutActive ? -1 : 0,
                             seqCurrent->defStudio, synthITDDefault[seqCurrent->defStudio].music)) == 0xFFFFFFFF) {
                        FreeNote(note);
                    }
                }
            }
        }
        break;

    case 2:
        pa = event->info.pattern.base;
        inpSetMidiCtrl14(0x80, pa->midi, seqCurrentId, HandleStream(&pa->pitchBend));
        break;

    case 1:
        pa = event->info.pattern.base;
        inpSetMidiCtrl14(1, pa->midi, seqCurrentId, HandleStream(&pa->modulation));
        break;

    case 3:
        *loopFlag |= 1;
        return NULL;
    }

    return GenerateNextTrackEvent(event->trackId);
}
