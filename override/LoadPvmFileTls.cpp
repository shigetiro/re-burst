// sonar-override: psov3 .text:0x801E4874 portability
// The game allocates the list, its count names and a string of 0x20 bytes for each as one block, sized by the
// console's records: 8 bytes for the NJS_TEXLIST and 0xC for each NJS_TEXNAME. It lays them out by the host's, so the
// block is sized by the host's here. Everything else is the game's.
NJS_TEXLIST *LoadPvmFileTls(const char *name) {
    s32 count;
    s32 i;
    NJS_TEXLIST *res;
    NJS_TEXNAME *ent;
    char *str;
    u8 *buf;
    u8 *big;
    s32 size;
    GvmFileHeader hdr;
    big = NULL;
    pump_frames();
    size = TGStream::get_resource_file_size(name);
    if (size <= 0) {
        file_debug_printf("LoadPvmFileTls:%s load error.", name);
        return NULL;
    }
    size = ((size + 0x7FF) / 2048) * 2048;
    if (size > 0x40000) {
        big = static_cast<u8 *>(alloc(size));
        buf = big;
    } else {
        buf = tmp_buf_use_req("LoadPvmFileTls");
    }
    TGStream::gsSctLoadFile(name, buf);
    count = TLanguage::read_file_header(buf, &hdr);
    if (count == 0) {
        if (big != NULL) {
            safe_free(big);
        } else {
            tmp_buf_release("LoadPvmFileTls");
        }
        return NULL;
    }
    res = (NJS_TEXLIST *)alloc_zeroed_array(1, sizeof(NJS_TEXLIST) + count * (sizeof(NJS_TEXNAME) + 0x20));
    res->nbTexture = count;
    i = 0;
    res->textures = (NJS_TEXNAME *)(res + 1);
    ent = (NJS_TEXNAME *)(res + 1);
    str = (char *)(ent + count);
    for (; i < count; i++, ent++, str += 0x20) {
        ent->filename = str;
        language_read_cursor += 2;
        if (hdr.flags & 1) {
            TLanguage::read_into_buffer(str, 0x1C);
            str[0x1C] = 0;
        }
        if (hdr.flags & 2) {
            language_read_cursor += 2;
        }
        if (hdr.flags & 4) {
            language_read_cursor += 2;
        }
        if (hdr.flags & 8) {
            language_read_cursor += 4;
        }
    }
    load_gvm_texture_archive(buf, res);
    if (big != NULL) {
        safe_free(big);
    } else {
        tmp_buf_release("LoadPvmFileTls");
    }
    return res;
}
