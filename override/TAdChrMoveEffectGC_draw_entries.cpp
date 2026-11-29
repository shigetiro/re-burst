// sonar-override: psov3 .text:0x80348E34 portability
// The multi-player character select's slot-move highlight. The decompilation reaches each entry through a view at the
// console's offsets cast from this (ChrMoveEffectSlot: entry i at i * 0x38 + 0x24, where CodeWarrior puts entries[i]);
// on the host TObject is larger and entries starts at 0x40, so the view read other bytes. Here each entry is named,
// entries[i], the same address on the console. Its color is the entry's RGBA bytes as the console's word, built by
// value with the entry's alpha in the low byte: the game copied the bytes into the word whole and set its fourth byte,
// which on the host reverse the bytes and put the alpha in red. Everything else is the game's.
void TAdChrMoveEffectGC::draw_entries() {
    NJS_POINT2 pos[4];
    NJS_POINT2COL desc;
    NJS_COLOR col[4];
    ChrMoveEffectEntry *e;
    s32 i;
    u8 *src;
    u32 word;
    if (this->active != 0) {
        for (i = 0; i < 16; i++) {
            e = &this->entries[i];
            if (e->flags & 1) {
                desc.p = pos;
                desc.col = col;
                desc.tex = NULL;
                desc.num = 4;
                copy_vec2(pos, &e->current);
                src = e->current_color;
                word = ((u32)src[0] << 24) | ((u32)src[1] << 16) | ((u32)src[2] << 8) | e->alpha;
                desc.col[0].color = word;
                desc.p[1].x = e->current.x;
                desc.p[1].y = e->current.y + e->size.y;
                desc.col[1].color = word;
                desc.p[2].x = e->current.x + e->size.x;
                desc.p[2].y = e->current.y + e->size.y;
                desc.col[2].color = word;
                desc.p[3].x = e->current.x + e->size.x;
                desc.p[3].y = e->current.y;
                desc.col[3].color = word;
                draw_polygon_2d(&desc, 4, 7, 1e-05f * (f32)i + (-1.01f));
            }
        }
    }
}
