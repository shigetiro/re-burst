// sonar-override: psov3 .text:0x80020004 portability
// Synchronous BML archive loader: identical to BmlResource.cpp on desktop, and on Dreamcast streams embedded PRS
// GVM texture archives directly through an 8 KiB PRS ring window (preburst_load_prs_gvm_stream) and dynamically sizes
// model/motion decompression buffers past 128 KiB so shrinking resource_decompress_buffer to 128 KiB never overflows
// adjacent heap cells.
#if defined(__DREAMCAST__)
#include "preburst_seam.h"
#endif

BmlResource::BmlResource(s32 kind, BmlResourceDescriptor *descriptor, BmlLoadCallback on_loaded, void *on_loaded_arg,
                         void *load_buffer) {
    char name[32];
    BmlArchiveHeader *hdr;
    s32 blk;
    s32 i;
    s32 j;
    BmlArchiveEntry *rec;
    BmlArchiveEntry *first;
    s32 sectors;
    s32 size;
    void *buf;
    u32 flags;
    reset();
    this->flags = kind | 0x100;
    callback = on_loaded;
    callback_context = on_loaded_arg;
    arena = load_buffer;
    model_count = descriptor->model_count;
    motion_count = descriptor->motion_count;
    if (model_count > 0) {
        models = new BmlModelEntry[model_count];
        for (s32 i = 0; i < model_count; i++) {
            models[i].flags = 0;
            models[i].model = NULL;
            models[i].texlist = NULL;
        }
    }
    if (motion_count > 0) {
        motions = (BmlMotionEntry *)::operator new[](motion_count * sizeof(BmlMotionEntry));
        for (s32 i = 0; i < motion_count; i++) {
            motions[i].motion = NULL;
        }
    }
    flags = this->flags;
    if (flags & 1) {
        pump_frames();
        bml_archive_load_started = 1;
        {
            TGStream st(descriptor->archive_filename, 0);
            if (st.get_file_size() <= 0) {
                file_debug_printf("TBinModel: %s not found.", descriptor->archive_filename);
                model_count = motion_count = 0;
                return;
            }
            sectors = (((model_count + motion_count + 1) << 6) + 0x7FF) / 0x800;
            if (sectors > BML_HEADER_BUFFER_SIZE) {
                debug_printf_nop("TOO LARGE BMLHEAD SIZE(%08x)", sectors);
            }
            hdr = (BmlArchiveHeader *)bml_load_buffer;
            first = hdr->recs;
            st.read_data(hdr, sectors << 11);
            switch (hdr->compressed) {
            case 0x50:
                bml_load_state = 1;
                break;
            default:
                bml_load_state = 0;
                break;
            }
            blk = 0x800;
            if (hdr->small != 0) {
                blk = 32;
                this->flags |= 0x800;
            }
            rec = first;
            for (i = 0; i < model_count; i++, rec++) {
                size = rec->size;
                if (size > TMP_BUF_SIZE) {
                    file_debug_printf("TBinModel: tmpbuf overflow(%x)", size - TMP_BUF_SIZE);
                }
                switch (bml_load_state) {
                case 1:
                    buf = alloc(size + 0x800);
                    if (buf != NULL) {
                        disc_read_filename = (const char *)descriptor->archive_filename;
                        st.read_data(buf, size);
                        st.align_read_offset(blk);
                        disc_read_filename = empty_string;
#if defined(__DREAMCAST__)
                        {
                            const s32 need_raw = rec->rawSize > size ? rec->rawSize : size;
                            u8 *dyn = need_raw > 0x20000 ? (u8 *)alloc((u32)need_raw + 0x100u) : NULL;
                            u8 *dst = dyn != NULL ? dyn : resource_decompress_buffer;
                            prs_decompress_buffer(buf, dst);
                            safe_free(buf);
                            LoadBinModelSub(this, size, i, dst);
                            if (dyn != NULL) {
                                safe_free(dyn);
                            }
                        }
#else
                        prs_decompress_buffer(buf, resource_decompress_buffer);
                        safe_free(buf);
                        LoadBinModelSub(this, size, i, resource_decompress_buffer);
#endif
                    } else {
                        file_debug_printf("TBinModel:%s Malloc failed.", descriptor->archive_filename);
                    }
                    break;
                default:
#if defined(__DREAMCAST__)
                    {
                        u8 *dyn = size > 0x20000 ? (u8 *)alloc((u32)size + 0x100u) : NULL;
                        u8 *dst = dyn != NULL ? dyn : resource_decompress_buffer;
                        st.read_data(dst, size);
                        st.align_read_offset(blk);
                        disc_read_filename = empty_string;
                        LoadBinModelSub(this, size, i, dst);
                        if (dyn != NULL) {
                            safe_free(dyn);
                        }
                    }
#else
                    st.read_data(resource_decompress_buffer, size);
                    st.align_read_offset(blk);
                    disc_read_filename = empty_string;
                    LoadBinModelSub(this, size, i, resource_decompress_buffer);
#endif
                    break;
                }
                if (this->flags & 0x800) {
                    BmlModelEntry *e = &models[i];
                    if (e->texlist != NULL) {
                        s32 tsize = rec->texSize;
                        if (tsize != 0) {
                            void *tbuf = alloc(tsize + 0x800);
                            st.read_data(tbuf, tsize);
                            st.align_read_offset(blk);
#if defined(__DREAMCAST__)
                            {
                                const s32 gvm_ret = preburst_load_prs_gvm_stream((const uint8_t *)tbuf, models[i].texlist);
                                safe_free(tbuf);
                                if (gvm_ret > 0) {
                                    models[i].flags |= 1;
                                } else {
                                    models[i].flags |= 2;
                                    file_debug_printf("TBinModel: Illegal Texture.");
                                }
                            }
#else
                            prs_decompress_buffer(tbuf, resource_decompress_buffer);
                            safe_free(tbuf);
                            if (load_gvm_texture_archive(resource_decompress_buffer, models[i].texlist) > 0) {
                                models[i].flags |= 1;
                            } else {
                                models[i].flags |= 2;
                                file_debug_printf("TBinModel: Illegal Texture.");
                            }
#endif
                        } else {
                            e->flags |= 2;
                            if (!(this->flags & 4)) {
                                file_debug_printf("TBinModel: Texture not exist.");
                            }
                        }
                    }
                }
            }
            for (j = 0; j < motion_count; j++, rec++) {
                s32 sz = rec->size;
                if (sz > TMP_BUF_SIZE) {
                    file_debug_printf("TBinModel: tmpbuf overflow(%x)", sz - TMP_BUF_SIZE);
                }
                switch (bml_load_state) {
                case 1: {
                    void *mb = alloc(sz + 0x800);
                    st.read_data(mb, sz);
                    st.align_read_offset(blk);
#if defined(__DREAMCAST__)
                    {
                        const s32 need_raw = rec->rawSize > sz ? rec->rawSize : sz;
                        u8 *dyn = need_raw > 0x20000 ? (u8 *)alloc((u32)need_raw + 0x100u) : NULL;
                        u8 *dst = dyn != NULL ? dyn : resource_decompress_buffer;
                        prs_decompress_buffer(mb, dst);
                        safe_free(mb);
                        LoadBinMotionSub(this, j, dst);
                        if (dyn != NULL) {
                            safe_free(dyn);
                        }
                    }
#else
                    prs_decompress_buffer(mb, resource_decompress_buffer);
                    safe_free(mb);
                    LoadBinMotionSub(this, j, resource_decompress_buffer);
#endif
                    break;
                }
                default:
#if defined(__DREAMCAST__)
                    {
                        u8 *dyn = sz > 0x20000 ? (u8 *)alloc((u32)sz + 0x100u) : NULL;
                        u8 *dst = dyn != NULL ? dyn : resource_decompress_buffer;
                        st.read_data(dst, sz);
                        st.align_read_offset(blk);
                        LoadBinMotionSub(this, j, dst);
                        if (dyn != NULL) {
                            safe_free(dyn);
                        }
                    }
#else
                    st.read_data(resource_decompress_buffer, sz);
                    st.align_read_offset(blk);
                    LoadBinMotionSub(this, j, resource_decompress_buffer);
#endif
                    break;
                }
            }
        }
        if (!(this->flags & 0x800)) {
            rec = hdr->recs;
            for (s32 i = 0; i < model_count; i++, rec++) {
                if (models[i].texlist != NULL) {
                    strncpy(name, rec->name, sizeof(name));
                    LoadTextureSub(name, i);
                }
            }
        }
        set_flag_and_notify();
    } else if (flags & 2) {
        loaded_textures = 0;
        loaded_motions = 0;
        loaded_models = 0;
        load_state = LOAD_STATE_OPEN;
        pad_14 = 0;
        add_named_entry(this, descriptor->archive_filename);
    }
}
