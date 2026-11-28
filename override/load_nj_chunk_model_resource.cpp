// sonar-override: psov3 .text:0x803DE328 portability
// The importer lays out each Ninja chunk for the host (importer/ninja.cpp): each pointer of the body a pointer-wide
// offset from the body's start, and the POF0 after it listing those, its steps still counting 4-byte words. So the
// base is added to a pointer-wide word here, where the console's pointer was the 4-byte word. A pointer the console
// left 0 is 0 in the host's body too, and stays NULL.
// Everything else is the game's.
void *load_nj_chunk_model_resource(u8 *base, u32 *off, u32 *out) {
    u32 magic;
    u32 size;
    u8 b0;
    u8 b1;
    u8 b2;
    u8 b3;
    u8 *src;
    u8 *buf;
    u32 pos;
    u32 v;
    pos = 0;
    src = base + *off;
    move_data(((&magic)), (src), 4);
    bswap_u32(&magic);
    move_data(((&size)), (src + 4), 4);
    bswap_u32(&size);
    src += 8;
    *off += 8;
    magic = bswap32_value(magic);
    switch ((s32) magic) {
    case 0x4E4A494E:
        *out = 0x4E4A494E;
        break;
    case 0x4E4A434D:
    case 0x474A434D:
        *out = 0x4E4A434D;
        break;
    case 0x474A424D:
        *out = 0x4E4A424D;
        break;
    case 0x4E4A544C:
    case 0x474A544C:
        *out = 0x4E4A544C;
        break;
    case 0x4E4A4C49:
        *out = 0x4E4A4C49;
        break;
    case 0x4E4A4341:
        *out = 0x4E4A4341;
        break;
    case 0x4E4D444D:
    case 0x474D444D:
        *out = 0x4E4D444D;
        break;
    case 0x474C494D:
        *out = 0x4E4C494D;
        break;
    case 0x4743414D:
        *out = 0x4E43414D;
        break;
    case 0x4E53534D:
    case 0x4753534D:
        *out = 0x4E53534D;
        break;
    default:
        goto unknown;
    }
    buf = (u8 *) xmalloc(size);
    if (buf == NULL) {
        return NULL;
    }
    move_data((buf), (src), size);
    DCFlushRange(buf, size);
    src += size;
    *off += size;
    goto relocate;
unknown:
    *out = 0x2A2A2A2A;
    return NULL;
relocate:
    move_data(((&magic)), (src), 4);
    bswap_u32(&magic);
    *off += 4;
    magic = bswap32_value(magic);
    if (magic == 0x504F4630) {
        move_data(((&size)), (src + 4), 4);
        bswap_u32(&size);
        src += 8;
        *off += 4;
        while (size != 0) {
            move_data(((&b0)), (src), 1);
            src++;
            (*off)++;
            size--;
            switch (b0 & 0xC0) {
            case 0x40:
                v = b0 & 0x3F;
                break;
            case 0x80:
                move_data(((&b1)), (src), 1);
                src++;
                size--;
                (*off)++;
                v = ((b0 & 0x3F) << 8) | b1;
                break;
            case 0xC0:
                move_data(((&b1)), (src), 1);
                size--;
                move_data(((&b2)), (src + 1), 1);
                size--;
                move_data(((&b3)), (src + 2), 1);
                src += 3;
                size--;
                *off += 3;
                v = ((b0 & 0x3F) << 24) | (b1 << 16) | (b2 << 8) | b3;
                break;
            case 0:
            default:
                continue;
            }
            pos += v * 4;
            if (*(uaddr *)(buf + pos) != 0) {
                *(uaddr *)(buf + pos) += (uaddr) buf;
            }
        }
    }
    return buf;
}
