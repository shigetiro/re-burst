// sonar-override: psov3 .text:0x8005A4E0 portability
// copy_pair copies a ModelFadeEntry, a pointer and a float, into the one this points at: draw_faded_models calls it on
// its locals, cast to TBoss4Type3, to swap the two fades. The decompilation writes the two through TObject's m_name
// and m_flags, TObject's fields at 0 and 4 on the console; on the host the vtable pointer comes first and a pointer is
// 8 bytes, so the copy writes past the entry and keeps half the pointer. The entry is copied as a ModelFadeEntry here.
// Retired by the decompilation writing it as a ModelFadeEntry, if the function still matches.
void TBoss4Type3::copy_pair(void *q) {
    ModelFadeEntry *to = (ModelFadeEntry *)this;
    const ModelFadeEntry *from = (const ModelFadeEntry *)q;
    to->p = from->p;
    to->f = from->f;
}
