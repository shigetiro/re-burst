// sonar-override: psov3 .text:0x801E915C portability
// The opcode's six arguments are qst_args[0] to [5], QuestValue unions that the argument loader writes one by one,
// which the decompilation reads as a ComputeBezierCurvePointGlobals laid over them, a word each: the console's
// layout, where a QuestValue is 4 bytes. On the host a QuestValue holds a pointer and is 8 bytes, so the record's
// words 1 to 5 were the halves of arguments 0 to 2. Its result, a vector and a count written to the registers out to
// out + 3 as one Vec and the word after it, met the same: on the host they were the halves of registers out and
// out + 1. Each argument is read as its element's member and each result written to its register; no rewrite names
// them, as the record is read through the local g, whose reads name no element (layout pass,
// pso-decomp-layout2-e8000a1d.md). Retired when the decomp reads qst_args[n] and writes qst_registers[out + n]
// element by element. Everything else is the game's.
void qst_op_compute_bezier_curve_point() {
    Vec v;
    s32 count = qst_args[0].i;
    f32 scale = qst_args[1].f;
    f32 step = qst_args[2].f;
    s32 closed = qst_args[3].i;
    s32 out = qst_args[4].i;
    CurvePathPoint *pts;
    s32 i;
    s32 ret;
    s32 j;
    pts = (CurvePathPoint *)qst_label_address((u16)qst_args[5].i);
    if (pts == NULL) {
        return;
    }
    for (i = 0; i < count; i++) {
        pts[i].bswap();
    }
    ret = compute_bezier_curve_point(pts, scale, count, step, closed, &v, 100);
    qst_registers[out].f = v.x;
    qst_registers[out + 1].f = v.y;
    qst_registers[out + 2].f = v.z;
    qst_registers[out + 3].i = ret;
    for (j = 0; j < count; j++) {
        pts[j].bswap();
    }
    return;
}
