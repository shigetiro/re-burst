// sonar-override: psov3 .text:0x801E4A44 portability
// A GVM file's header, read through gvm_read_cursor. The game assembles each field from the bytes little-endian,
// which gives the same value on any CPU, then swaps it with bswap_32 and bswap_16, which on the console's big-endian
// CPU makes it the file's big-endian value. On the host those swaps are the console's between little-endian data and
// the CPU (override/bswap_32.cpp), no swap at all, so the header is read here as the console reads it: big-endian.
#include <sonar/endian.h>

int read_file_header(u8 *cursor, GvmFileHeader *hdr) {
    gvm_read_cursor = cursor;
    read_into_buffer(hdr, 4);
    hdr->size = sl_load_be32(gvm_read_cursor);
    hdr->flags = sl_load_be16(gvm_read_cursor + 4);
    hdr->count = sl_load_be16(gvm_read_cursor + 6);
    gvm_read_cursor += 8;
    return hdr->count;
}
