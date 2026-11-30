// sonar-override: psov3 .text:0x802AC1D8 portability
// Each strip is reached as items + i * 4, the console's pointer size as the stride; on the host the strips are pointers
// of eight bytes, so a strip past the first was read as half of one pointer and half of the next, and Olga Flow's
// appearance faulted in StripBufferPair::scroll_uvs (step 16d). It is reached as items[i]. Retired when pso-decomp
// indexes the strips by the member (reports/pso-decomp-16d-e8000a1d.md). Everything else is the game's.
void Boss6ScrollStrips::scroll_strips_uv(s32 dx, s32 dy) {
    s32 i;
    u += dx;
    v += dy;
    for (i = 0; i < count; i++) {
        StripBufferPair *e = items[i];
        if (e != NULL) {
            e->scroll_uvs(u, v);
        }
    }
}
