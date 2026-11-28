// sonar-override: psov3 .text:0x802401D0 portability
// The console's boot left the bus clock at 0x800000F8, where the SDK's headers declare __OSBusClock. A host maps
// nothing there, so this reads the SDK's global, which the SDK kit defines and OSInit sets. Everything else is the
// game's.
extern "C" u32 __OSBusClock;

s32 SoundControlState::update_sound_frame() {
    s32 t;
    s32 i;
    s32 j;
    s32 n;
    t = OSGetTick();
    elapsed = t - tick;
    tick = t;
    ms = elapsed / ((__OSBusClock >> 2) / 1000);
    update_sound_bank_load();
    advance_rng();
    for (i = 0; i < 40; i++) {
        tick_sound_voice(&sound_request_voices[i]);
    }
    n = 0;
    for (i = 0; i < 40; i++) {
        if (sound_request_voices[i].state != 3 && sound_request_voices[i].index == 6 && sound_request_voices[i].index == 0x19) {
            n++;
        }
    }
    for (i = 0; i < 40; i++) {
        if (sound_request_voices[i].state != 3 && !(sound_request_voices[i].index == 6 && sound_request_voices[i].index == 0x19)) {
            for (j = 0; j < n; j++) {
            }
        }
    }
    age++;
    return 0;
}
