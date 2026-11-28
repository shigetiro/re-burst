// sonar-override: psov3 .text:0x803AE60C portability
// The curve's address read whole, as dataGetMacro reads its macro's (sonarlib's porting model, 64-bit and endianness):
// the game read the entry through an s32 *, which on the console is all of its data pointer and on a 64-bit host only
// the low half. Its callers, the ADSR and curve macro commands, take the result back as a pointer. The search is the
// game's.
saddr dataGetCurve(s16 cid) {
    static SynthDataTab key;
    static SynthDataTab *result;

    key.id = cid;
    if ((result = (SynthDataTab *)sndBSearch(&key, dataCurveTab, dataCurveNum, sizeof(SynthDataTab), curvecmp)) !=
        NULL) {
        return (saddr)result->data;
    }
    return 0;
}
