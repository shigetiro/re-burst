// sonar-override: psov3 .text:0x803AB2C8 portability
// Host-safe ADPCM loop-header read: avoids MUSYX_CACHED_TO_UNCACHED (+0x40000000) and big-endian word shift >> 24.
void sndStreamARAMUpdate(u32 stid, u32 off1, u32 len1, u32 off2, u32 len2) {
    u32 i;

    hwDisableIrq();
    i = GetPrivateIndexInline(stid);
    if (i != -1) {
        switch (streamInfo[i].type) {
        case 0:
            off1 *= 2;
            len1 *= 2;
            off2 *= 2;
            len2 *= 2;
            break;
        case 1:
            off1 = (off1 / 14) * 8;
            len1 = ((len1 + 13) / 14) * 8;
            off2 = (off2 / 14) * 8;
            len2 = ((len2 + 13) / 14) * 8;
            break;
        }

        if (len1 != 0) {
            hwFlushStream((u8 *)streamInfo[i].buffer, off1, len1, streamInfo[i].hwStreamHandle, 0, 0);
        }

        if (len2 != 0) {
            hwFlushStream((u8 *)streamInfo[i].buffer, off2, len2, streamInfo[i].hwStreamHandle, 0, 0);
        }

        if (streamInfo[i].type == 1) {
            hwSetStreamLoopPS(streamInfo[i].voice, ((const u8 *)streamInfo[i].buffer)[0]);
        }
    }
    hwEnableIrq();
}
