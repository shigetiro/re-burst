// sonar-override: psov3 .text:0x8007F014 portability
// The download graph's percentage. Its format ends in a lone '%', which MSL's printf on the console writes as it
// stands, " 50%"; the host's C library, which replaces MSL's stdio, stops at it and leaves out the sign. "%%" writes
// the console's text on any C library.
void TDLGraph::draw_percent_text(f32 x, f32 y) {
    char buf[8];
    s32 percent;

    if (m_flags & DL_GRAPH_SHOW_PERCENT) {
        buf[0] = 0;
        percent = 100.0f * m_progress;
        if (percent < 0) {
            percent = 0;
        } else if (percent > 100) {
            percent = 100;
        }
        sprintf(buf, "%3d%%", percent);
        draw_outlined_string_right_aligned(x, y, buf);
    }
}
