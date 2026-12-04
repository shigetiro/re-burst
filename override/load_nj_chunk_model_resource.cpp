// sonar-override: psov3 .text:0x803DE328 seam
// A chunk read into a block of its own and relocated by its POF0: the game's lines, and a model chunk's body handed to
// the models' seam once moved, before the base is added, so the models compiled from those bytes are bound where they
// lie (seam/models.cpp).
#include "preburst_seam.h"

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
    move_data(&magic, src, sizeof(magic));
    bswap_u32(&magic);
    move_data(&size, src + sizeof(magic), sizeof(size));
    bswap_u32(&size);
    src += 8;
    *off += 8;
    magic = bswap32_value(magic);
    switch ((s32) magic) {
    case FOURCC('N', 'J', 'I', 'N'):
        *out = FOURCC('N', 'J', 'I', 'N');
        break;
    case FOURCC('N', 'J', 'C', 'M'):
    case FOURCC('G', 'J', 'C', 'M'):
        *out = FOURCC('N', 'J', 'C', 'M');
        break;
    case FOURCC('G', 'J', 'B', 'M'):
        *out = FOURCC('N', 'J', 'B', 'M');
        break;
    case FOURCC('N', 'J', 'T', 'L'):
    case FOURCC('G', 'J', 'T', 'L'):
        *out = FOURCC('N', 'J', 'T', 'L');
        break;
    case FOURCC('N', 'J', 'L', 'I'):
        *out = FOURCC('N', 'J', 'L', 'I');
        break;
    case FOURCC('N', 'J', 'C', 'A'):
        *out = FOURCC('N', 'J', 'C', 'A');
        break;
    case FOURCC('N', 'M', 'D', 'M'):
    case FOURCC('G', 'M', 'D', 'M'):
        *out = FOURCC('N', 'M', 'D', 'M');
        break;
    case FOURCC('G', 'L', 'I', 'M'):
        *out = FOURCC('N', 'L', 'I', 'M');
        break;
    case FOURCC('G', 'C', 'A', 'M'):
        *out = FOURCC('N', 'C', 'A', 'M');
        break;
    case FOURCC('N', 'S', 'S', 'M'):
    case FOURCC('G', 'S', 'S', 'M'):
        *out = FOURCC('N', 'S', 'S', 'M');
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
    if (*out == 0x4E4A434D)
        preburst_models_load(PREBURST_RELOCATOR_RESOURCE, buf, size, NULL);
    src += size;
    *off += size;
    goto relocate;
unknown:
    *out = FOURCC('*', '*', '*', '*');
    return NULL;
relocate:
    move_data(&magic, src, sizeof(magic));
    bswap_u32(&magic);
    *off += 4;
    magic = bswap32_value(magic);
    if (magic == FOURCC('P', 'O', 'F', '0')) {
        move_data(&size, src + sizeof(magic), sizeof(size));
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
