// sonar-override: psov3 .text:0x803DDDC8 portability
// A GVM's flags, count and directory are big-endian, which the console's CPU read as they lay: the header's fields
// and each record's image number and global index are read here as the console read them. The game steps through the
// list's textures by 0xC bytes, the console's size of an NJS_TEXNAME, and by the host's here.
// The game copies each record's name over its texture's name, which a list in the game's data points at a string
// literal (TTitleScene.cpp:56): CodeWarrior keeps literals in writable data, a host in read-only memory. The archive's
// names carry the language's suffix the list's do not (f256_ad_eng for f256_ad), so on the console the copy ran past
// each literal into the next. Nothing selects a texture by its name, which only the debug prints read
// (psoLoadTexture.cpp:91), so the host's lists keep their own names and the copy is not made.
// Everything else is the game's.
#include <sonar/endian.h>

void replace_gvm_texture_directory(NJS_TEXLIST* list, s32 stride, const GvmTextureHeader* header) {
    u16 image;
    s32 off;
    u16 flags;
    s32 names;
    s32 formats;
    s32 dimensions;
    s32 alternateGlobal;
    s32 globals;
    s32 count;
    u8* record;
    NJS_TEXNAME* texture;
    s32 index;
    index = 0;
    off = 0;
    flags = sl_load_be16(&header->flags);
    names = flags & 1;
    formats = flags & 2;
    dimensions = flags & 4;
    alternateGlobal = flags & 0x400;
    globals = flags & 8;
    count = (s16)sl_load_be16(&header->texture_count);
    while (index < count) {
        record = (u8*)gvm_stream_read(stride);
        texture = (NJS_TEXNAME*)((u8*)list->textures + off);
        image = sl_load_be16(record);
        texture->attr = (texture->attr & 0xFFFF0000) | image;
        record += 2;
        if (names) record += 0x1C;
        if (formats) record += 2;
        if (dimensions) record += 2;
        if (alternateGlobal) {
            if (globals) {
                texture->global_index = sl_load_be32(record);
                texture->attr |= 0x01000000;
            }
        } else if (globals) {
            texture->global_index = sl_load_be32(record);
            texture->attr |= 0x00800000;
        }
        off += sizeof(NJS_TEXNAME);
        index++;
    }
}
