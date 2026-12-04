// sonar-override: psov3 .text:0x801E38A0 seam
// A chunk read and relocated by its POF0, the BML archives' among them (init_bin_model_request): the game's lines, and
// a model chunk's body handed to the models' seam once moved, before the base is added, so the models compiled from
// those bytes are bound where they lie (seam/models.cpp).
#include "preburst_seam.h"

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
    move_data(&tag, p, sizeof(tag));
    bswap_u32_in_place((u32 *)&tag);
    move_data(&size, p + sizeof(tag), sizeof(size));
    bswap_u32_in_place(&size);
    p += 8;
    *offset += 8;
    tag = bswap32_value(tag);
    switch (tag) {
    case FOURCC('N', 'J', 'I', 'N'):
        *type = FOURCC('N', 'J', 'I', 'N');
        break;
    case FOURCC('N', 'J', 'C', 'M'):
    case FOURCC('G', 'J', 'C', 'M'):
        *type = FOURCC('N', 'J', 'C', 'M');
        break;
    case FOURCC('G', 'J', 'B', 'M'):
        *type = FOURCC('N', 'J', 'B', 'M');
        break;
    case FOURCC('N', 'J', 'T', 'L'):
    case FOURCC('G', 'J', 'T', 'L'):
        *type = FOURCC('N', 'J', 'T', 'L');
        break;
    case FOURCC('N', 'J', 'L', 'I'):
        *type = FOURCC('N', 'J', 'L', 'I');
        break;
    case FOURCC('N', 'J', 'C', 'A'):
        *type = FOURCC('N', 'J', 'C', 'A');
        break;
    case FOURCC('N', 'M', 'D', 'M'):
    case FOURCC('G', 'M', 'D', 'M'):
        *type = FOURCC('N', 'M', 'D', 'M');
        break;
    case FOURCC('G', 'L', 'I', 'M'):
        *type = FOURCC('N', 'L', 'I', 'M');
        break;
    case FOURCC('G', 'C', 'A', 'M'):
        *type = FOURCC('N', 'C', 'A', 'M');
        break;
    case FOURCC('N', 'S', 'S', 'M'):
    case FOURCC('G', 'S', 'S', 'M'):
        *type = FOURCC('N', 'S', 'S', 'M');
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
    if (*type == 0x4E4A434D)
        preburst_models_load(PREBURST_RELOCATOR_CHUNK, buf, size, NULL);
    p += size;
    *offset += size;
    goto next;
bad:
    *type = FOURCC('*', '*', '*', '*');
    return 0;
next:
    move_data(&tag, p, sizeof(tag));
    bswap_u32_in_place((u32 *)&tag);
    *offset += 4;
    tag = bswap32_value(tag);
    if (tag == FOURCC('P', 'O', 'F', '0')) {
        move_data(&size, p + sizeof(tag), sizeof(size));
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
