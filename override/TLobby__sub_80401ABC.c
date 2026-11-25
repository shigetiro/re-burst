// sonar-override: psov3 .text:0x80401ABC portability
// The original calls NetMemcpy through a view of its own with a short size, where NetworkRuntime.h declares it with an
// int: a C host rejects the two types of one function. The size is cut to a short, as the view's extsh did.
s32 ppp_buffer_copy_out(PppFrame *frame, void* dst, s32 n)
{
    s32 m; u16 cap; u32 t;

    if (dst == NULL) {
        return 0;
    }
    cap = frame->len;
    t = (cap < (u16)n) ? cap : n;
    m = t;
    NetMemcpy(dst, frame->data, (s16)m);
    return m;
}
