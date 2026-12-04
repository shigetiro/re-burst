// sonar-override: psov3 .text:0x8003688C portability
// The joint's two materials lie in the shell's chunk polygon lists, which the importer puts in the host's order as
// 16-bit words (sl_ninja_chunk_list_to_host); the game views them as TBoss2JointMaterial and stores and masks each
// diffuse colour as one u32. The console's u32 has the chunk's first word as its high half; on the little-endian host
// a u32 there has the halves the other way round, so the stores would swap them and the rim's 0xFF00 mask would reach
// the other half's byte. Each diffuse colour is read and stored as the chunk's two 16-bit words, high first, and
// masked as the console's value. The 16-bit strip head and the s16 before the material are the chunk's words already.
// Retired when the decomp reads and writes the colours as the chunk's 16-bit words (pso-decomp-puns-e8000a1d.md).
// Everything else is the game's.
void TBoss2Joint::apply_flash_color() {
    u32 c;
    u32 rim;
    u16 *words;
    TBoss2JointMaterial *mat;
    u32 low_mask = ~0xFF000000;
    if (joint_flags & SHELL_BROKEN) {
        c = color;
        mat = body_material;
        c = ((((c >> 16) & low_mask) | ((c << 16) & 0xFF000000)) & ~0xFF0000) | ((c << 16) & 0xFF0000);
        words = (u16 *)&mat->diffuse;
        words[0] = (u16)(c >> 16);
        words[1] = (u16)c;
        mat->strip_head |= NJD_FST_UA;
        ((s16 *)mat)[-2] = 0x2517;
        words = (u16 *)&rim_material->diffuse;
        rim = ((u32)words[0] << 16) | words[1];
        rim = (rim & ~0xFF00) | ((color >> 16) & 0xFF00);
        words[0] = (u16)(rim >> 16);
        words[1] = (u16)rim;
        return;
    }
    c = color;
    mat = body_material;
    c = ((((c >> 16) & low_mask) | ((c << 16) & 0xFF000000)) & ~0xFF0000) | ((c << 16) & 0xFF0000);
    words = (u16 *)&mat->diffuse;
    words[0] = (u16)(c >> 16);
    words[1] = (u16)c;
    mat->strip_head &= ~NJD_FST_UA;
    ((s16 *)mat)[-2] = 0x2517;
    words = (u16 *)&rim_material->diffuse;
    rim = ((u32)words[0] << 16) | words[1];
    rim |= 0xFF00;
    words[0] = (u16)(rim >> 16);
    words[1] = (u16)rim;
}
