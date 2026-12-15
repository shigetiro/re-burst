// sonar-override: psov3 .text:0x8024ECDC enhancement
// The console's split-screen viewport offset tables (WindowDrawContext.cpp) shift top tiles down by 40 px and left
// tiles right by 8 px to clear a 4:3 CRT's outer overscan while leaving bottom and right tiles at (0, 0), creating
// visibly unequal HUD/menu margins across 2P, 3P, and 4P tiles (and allowing an out-of-bounds read at i == count).
// On modern full-frame displays every tile has identical bounds, so each view uses the symmetric midpoint margin
// ({0, 20} in 2P, {4, 20} in 3P and 4P) with strict bounds checks. Nothing in the decompilation retires it.
const NJS_POINT2 *WindowDrawContext::get_viewport_offset(s32 i) {
    static const NJS_POINT2 uniform_2p = { 0.0f, 20.0f };
    static const NJS_POINT2 uniform_3p_4p = { 4.0f, 20.0f };
    switch (TCameraCtrl::get_camera_view_count()) {
    case 1:
        break;
    case 2:
        if (i >= 0 && i < 2) {
            return &uniform_2p;
        }
        break;
    case 3:
        if (i >= 0 && i < 3) {
            return &uniform_3p_4p;
        }
        break;
    case 4:
        if (i >= 0 && i < 4) {
            return &uniform_3p_4p;
        }
        break;
    }
    return get_zero_vec2();
}
