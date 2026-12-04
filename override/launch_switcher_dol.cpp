// sonar-override: psov3 .text:0x8007F970 seam
// The switcher's launch: the game's lines without GXDrawDone, which waits for GX's FIFO to drain; the port has no
// FIFO, and the frame's seam submits each frame before it returns (seam/frame.c).
#include "preburst_seam.h"

s32 launch_switcher_dol(const char *url) {
    char buf[256];
    s32 r;
    u8 *v;
    r = get_resource_file_size(switcher_dol_filename);
    read_disc_file(switcher_dol_filename, v = resource_decompress_buffer);
    VISetBlack(1);
    VIFlush();
    VIWaitForRetrace();
    VIWaitForRetrace();
    VIWaitForRetrace();
    VIWaitForRetrace();
    memset(buf, 0, sizeof(buf) - 1);
    strcpy(buf, url);
    set_shared_memory_data((u8 *)buf, strlen(buf) + 1);
    launch_iwanaga_dol((DolHeader *) v, r);
    return 1;
}
