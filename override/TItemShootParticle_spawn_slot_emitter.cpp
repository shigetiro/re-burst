// sonar-override: psov3 .text:0x8011B704 portability
// The slot's emitter is reached as this + slot * 4 + 0x58, the console's pointer size as the stride and m_emitters'
// console offset; on the host the members before it hold pointers of eight bytes and an emitter is eight bytes, so
// the game would read and write other members. It is reached as m_emitters[slot]. Retired when the decomp indexes
// m_emitters by the member (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
s32 TItemShootParticle::spawn_slot_emitter(s32 effect_id, s32 slot) {
    if (slot >= 0 && slot < 2) {
        TParticleCtrl::release(m_emitters[slot]);
        m_emitters[slot] = (TParticleCtrl *)spawn_particle_effect_with_rotation(&m_pos, &rot, effect_id, (u16)(m_effect_flags | 0x40));
        return (s32)(uaddr)m_emitters[slot];
    }
    return 0;
}
