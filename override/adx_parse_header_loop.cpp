// sonar-override: psov3 .text:0x803C46DC portability
// An ADX header's magic number, header offset and loop: its flag, type and count, 16 bits each, and its start and
// end, as a sample and a byte, 32 bits each, at 0x14 in version 3 and 0x20 in version 4. They are in place in the
// file's data, big-endian. The importer copies ADX files as they are on the disc, so each field is read big-endian
// here, as the console read it.
#include <sonar/endian.h>

s32 adx_parse_header_loop(u8 *hdr, s32 size, s32 *loop_enabled, s16 *loop_type, s16 *loop_count, s32 *loop_start_sample,
                          s32 *loop_start_byte, s32 *loop_end_sample, s32 *loop_end_byte) {
    AdxHeader *h = (AdxHeader *)hdr;
    s32 err;
    u8 ver;
    s32 hsz;
    s32 off;
    AdxHeaderBlock *f;
    *loop_type = err = 0;
    if (size < 0x14) {
        err = -1;
    } else if (sl_load_be16(&h->magic) != 0x8000) {
        err = -2;
    } else if ((s16)sl_load_be16(&h->header_offset) < 0x10) {
        err = -1;
    } else {
        ver = h->version;
    }
    if (err != 0) {
        return err;
    }
    hsz = 0x30;
    if (ver == 4) {
        hsz = 0x3C;
    }
    if (size < hsz) {
        return -1;
    }
    if (sl_load_be16(&h->magic) != 0x8000) {
        return -2;
    }
    if ((s16)sl_load_be16(&h->header_offset) < hsz - 4) {
        return -1;
    }
    off = 0x14;
    if (ver == 4) {
        off = 0x20;
    }
    *loop_enabled = (s16)sl_load_be16(&((AdxHeaderBlock *)(hdr + off))->loop_enabled_flag);
    f = (AdxHeaderBlock *)(off + (saddr)hdr);
    *loop_type = (s16)sl_load_be16(&f->loop_type);
    if (*loop_type != 1) {
        return -2;
    }
    *loop_count = (s16)sl_load_be16(&f->loop_count);
    *loop_start_sample = (s32)sl_load_be32(&f->loop_start_sample);
    *loop_start_byte = (s32)sl_load_be32(&f->loop_start_offset);
    *loop_end_sample = (s32)sl_load_be32(&f->loop_end_sample);
    *loop_end_byte = (s32)sl_load_be32(&f->loop_end_offset);
    return 0;
}
