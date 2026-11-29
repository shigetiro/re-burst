// sonar-override: psov3 .text:0x801D6B3C portability
// validate_ctrl is a member of a particle handle, two words: a timer and, at 4, the address of a TParticleCtrl or 0.
// Only destroy_particle calls it, and only PlayerBattleScore calls that, on its timer and pad_4
// (PlayerBattleScore.cpp:16-23). The decompilation reads the second word through TObject's m_flags, TObject's field at
// 4 on the console; on the host the vtable pointer and a pointer's 8 bytes put m_flags at 16, so the function read the
// battle score's kill weights as an object's address and TObjPlayer's constructor crashed in check_value_equals. The
// word at 4 is read here, as the console's code reads it (lwz 0x4(r3)). On the host the slot is an s32 and holds no
// address, and the game gives it none: the decompilation stores to pad_4 only its 0 in PlayerBattleScore's
// constructor, and none of the console's player code stores at TObjPlayer + 0x758. So a word not 0 is cleared and 0
// given, as the console does for a word that is not a live TParticleCtrl. destroy_particle reads the word only when
// this gives it not 0, so it needs no override. Retired by the decompilation reading the handle through a type of its
// own, its second word the particle's address, if the function still matches.
uaddr TParticleCtrl::validate_ctrl() {
    u32 *particle = (u32 *)((u8 *)this + 4);
    if (*particle != 0U) {
        *particle = 0U;
    }
    return 0;
}
