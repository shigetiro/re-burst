// sonar-override: psov3 .text:0x8032E770 portability
// The part's emitter is reached as this + index * 4 + offsetof(emitters), the console's pointer size as the stride;
// on the host the emitters are pointers of eight bytes, so an index past 0 would read half of one emitter and half
// of the next. It is reached as emitters[index]. Retired when the decomp indexes emitters by the member
// (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TBoss6Mag::destroy_part_object(s32 index) {
    TParticleCtrl *emitter = emitters[index];
    if (emitter != NULL) {
        TParticleCtrl::release(emitter);
        emitters[index] = NULL;
    }
}
