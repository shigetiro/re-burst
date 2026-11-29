// sonar-override: psov3 .text:0x80252B74 portability
// A chat balloon's window is opened on window_fukidasi_addition_params, which the decompilation defines as five u32s,
// {0, 0, 0x476A6000, 0, 0x7023} (TWindowFukidasi.cpp:61), and TWindowBase's constructor reads as a WindowDescriptor
// (TWindowBase.cpp:841): its size 0 by 0, its sort depth 60000.0f, its layout at 0xC NULL and its flags at 0x10
// 0x7023. On the host the descriptor's layout is a pointer at 0x10, so init_window read the flags and the word after
// the array as the layout's address, 0x7023, and init_window_layout_entries crashed on it when Pioneer 2's script
// opened a balloon (qst_op_message). Here the window opens on a WindowDescriptor of the same values. Retired by the
// decompilation defining window_fukidasi_addition_params as a WindowDescriptor, if the data still matches.
#include "pso/ui/window/WindowLayoutRecord.h"

static WindowDescriptor host_window_fukidasi_descriptor = {{0.0f, 0.0f}, 60000.0f, NULL, 0x7023};

TWindowFukidasi::TWindowFukidasi(u16 speaker, const char *text, s32 client, f32 scale)
    : TWindowAddition((u8 *)&host_window_fukidasi_descriptor, (s16)client, (u8 *)get_zero_vec2()) {
    init_balloon(speaker, text, client, scale);
}
