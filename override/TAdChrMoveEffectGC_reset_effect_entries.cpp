// sonar-override: psov3 .text:0x80349038 portability
// The slot-move highlight's reset. The decompilation reaches each entry through a view at the console's offsets cast
// from this (ChrMoveEffectSlot: entry i at i * 0x38 + 0x24, where CodeWarrior puts entries[i]); on the host TObject is
// larger and entries starts at 0x40, so the reset copied other bytes into the entries' fields. Here each entry is named,
// entries[i], the same address on the console. Everything else is the game's.
void TAdChrMoveEffectGC::reset_effect_entries() {
    ChrMoveEffectEntry *e;
    s32 i;
    this->step = 0;
    for (i = 0; i < 16; i++) {
        e = &this->entries[i];
        copy_vec2(&e->current, &e->start);
        copy4(e->current_color, e->start_color);
        e->alpha = e->start_color[3];
        e->flags = 0;
        e->frame = 0;
    }
}
