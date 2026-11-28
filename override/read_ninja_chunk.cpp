// sonar-override: psov3 .text:0x801E38A0 portability
// The importer lays out each Ninja chunk for the host (importer/ninja.cpp): each pointer of the body a pointer-wide
// offset from the body's start, and the POF0 after it listing those, its steps still counting 4-byte words. So the
// base is added to a pointer-wide word here, where the console's pointer was the 4-byte word. A pointer the console
// left 0 is 0 in the host's body too, and stays NULL.
// Everything else is the game's.
void *read_ninja_chunk(const u8 *file, u32 *offset, u32 *type, void *destination, u32 *size_out) {
    const u8 *p;
    void *buf;
    s32 pos;
    s32 tag;
    u32 size;
    u8 b0;
    u8 b1;
    u8 b2;
    u8 b3;
    s32 off;

    pos = 0;
    p = (u8 *)(file + *offset);
    move_data(((&tag)), (p), 4);
    bswap_u32_in_place((u32 *)&tag);
    move_data(((&size)), (p + 4), 4);
    bswap_u32_in_place(&size);
    p += 8;
    *offset += 8;
    tag = bswap32_value(tag);
    switch (tag) {
    case 0x4E4A494E:
        *type = 0x4E4A494E;
        break;
    case 0x4E4A434D:
    case 0x474A434D:
        *type = 0x4E4A434D;
        break;
    case 0x474A424D:
        *type = 0x4E4A424D;
        break;
    case 0x4E4A544C:
    case 0x474A544C:
        *type = 0x4E4A544C;
        break;
    case 0x4E4A4C49:
        *type = 0x4E4A4C49;
        break;
    case 0x4E4A4341:
        *type = 0x4E4A4341;
        break;
    case 0x4E4D444D:
    case 0x474D444D:
        *type = 0x4E4D444D;
        break;
    case 0x474C494D:
        *type = 0x4E4C494D;
        break;
    case 0x4743414D:
        *type = 0x4E43414D;
        break;
    case 0x4E53534D:
    case 0x4753534D:
        *type = 0x4E53534D;
        break;
    default:
        goto bad;
    }
    if (destination == NULL) {
        buf = (void *)alloc(size);
    } else {
        buf = destination;
    }
    if (buf == 0) {
        return 0;
    }
    if (size_out != 0) {
        *size_out = size;
    }
    move_data((buf), (p), size);
    DCFlushRange(buf, size);
    p += size;
    *offset += size;
    goto next;
bad:
    *type = 0x2A2A2A2A;
    return 0;
next:
    move_data(((&tag)), (p), 4);
    bswap_u32_in_place((u32 *)&tag);
    *offset += 4;
    tag = bswap32_value(tag);
    if (tag == 0x504F4630) {
        move_data(((&size)), (p + 4), 4);
        bswap_u32_in_place(&size);
        p += 8;
        *offset += 4;
        while (size != 0) {
            move_data(((&b0)), (p), 1);
            p++;
            *offset += 1;
            size--;
            switch (b0 & 0xC0) {
            case 0:
                continue;
            case 0x40:
                off = b0 & 0x3F;
                break;
            case 0x80:
                move_data(((&b1)), (p), 1);
                p++;
                size--;
                *offset += 1;
                off = ((b0 << 8) & 0x3F00) | b1;
                break;
            case 0xC0:
                move_data(((&b1)), (p), 1);
                size--;
                move_data(((&b2)), (p + 1), 1);
                size--;
                move_data(((&b3)), (p + 2), 1);
                p += 3;
                size--;
                *offset += 3;
                off = (((b0 << 24) & 0x3F000000) | (b1 << 16) | (b2 << 8)) | b3;
                break;
            default:
                continue;
            }
            pos += off * 4;
            if (*(uaddr *)((u8 *)buf + pos) != 0) {
                *(uaddr *)((u8 *)buf + pos) += (uaddr)buf;
            }
        }
    }
    return buf;
}
