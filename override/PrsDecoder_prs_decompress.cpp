// sonar-override: psov3 .text:0x8036F5B0 portability
// The console builds the output in prs_output_window, at 0x80001800 in low memory the OS leaves free, and moves each
// 0x17FF bytes of it into out as the window fills. A host maps nothing there, and its threads run at once, where the
// console's one window served the one thread that decoded: the window is an array of the same size here for each
// thread. Everything else is the game's.
alignas(32) static thread_local u8 prs_window[sizeof(prs_output_window)];

s32 PrsDecoder::prs_decompress(u8 *out, u8 *in, s32 user_data) {
    s32 n = 0;
    s32 off;
    u32 size;
    u8 *p;
    u32 hi;
    u8 a;
    src = src_begin = in;
    dst = out;
    dst_begin = out;
    dst_history = out;
    this->user_data = user_data;
    window = prs_window;
    for (;;) {
        if (error != 0)
            break;
        while (prs_read_control_bit()) {
            p = prs_next_output_byte();
            *p = prs_read_src_byte();
            n++;
        }
        if (prs_read_control_bit()) {
            size = prs_read_src_byte();
            hi = prs_read_src_byte();
            if ((hi | size) == 0)
                break;
            off = (s32)(hi << 5) + (s32)(size >> 3) - 0x2000;
            size &= 7;
            if (size != 0) {
                size += 2;
            } else {
                size = prs_read_src_byte() + 1;
            }
        } else {
            a = prs_read_control_bit();
            size = (a << 1) + prs_read_control_bit() + 2;
            off = prs_read_src_byte() - 256;
        }
        off += n;
        while (size-- != 0) {
            p = prs_next_output_byte();
            *p = prs_read_byte_at(off);
            n++;
            off++;
        }
    }
    if (error != 0) {
        prs_release_window();
        return -1;
    }
    size = n;
    if (window_len != 0) {
        memmove(dst + (n - window_len), window, window_len);
        window_len = 0;
    }
    prs_release_window();
    return size;
}
