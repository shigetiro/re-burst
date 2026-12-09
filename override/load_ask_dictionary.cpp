// sonar-override: psov3 .text:0x8025EAD4 portability
// Ask_n.dic Kanji dictionary load: identical to TWindowKeyBoardBase.cpp on desktop; on Dreamcast maps Ask_n.dic
// directly from the VFS package onto ARAM without allocating a 670 KiB Main-RAM buffer.
#if defined(__DREAMCAST__)
#include "preburst_seam.h"
#endif

void load_ask_dictionary() {
    s32 size;
    s32 aligned;
    s32 aram;
    size = TGStream::get_resource_file_size((const char *)ask_dictionary_file);
    aligned = (size + 0x1F) & ~0x1F;
    aram = ARAlloc(aligned);
#if defined(__DREAMCAST__)
    if (size > 0 && aram != 0)
        (void)preburst_aram_map_file((uint32_t)aram, (uint32_t)size, "game:files/Ask_n.dic", 0);
#else
    {
        u8 *data = load_disc_file(ask_dictionary_file);
        aram_transfer_sync(3, data, aram, aligned);
        safe_free(data);
    }
#endif
    aram_dma_setup(aram, size, 3, 1, 0x2710);
    start_askdic();
}
