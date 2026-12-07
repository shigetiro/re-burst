// sonar-override: psov3 .text:0x803AA868 portability
// Host-safe ADPCM loop-header read: avoids MUSYX_CACHED_TO_UNCACHED (+0x40000000) and big-endian word shift >> 24.
void streamHandle(void) {
    u32 i;
    u32 cpos;
    u32 len;
    SAMPLE_INFO newsmp;
    STREAM_INFO *si;
    float f;

    if (streamCallCnt != 0) {
        --streamCallCnt;
        return;
    }
    streamCallCnt = streamCallDelay;
    si = &streamInfo[0];
    for (i = 0; i < synthInfo.voiceNum; ++i, ++si) {
        switch (si->state) {
        case 1:
            newsmp.info = si->frq | 0x40000000;
            newsmp.addr = hwGetStreamPlayBuffer(si->hwStreamHandle);
            newsmp.offset = 0;
            newsmp.length = si->size;
            newsmp.loop = 0;
            newsmp.loopLength = si->size;
            si->adpcmInfo.loopPS = si->adpcmInfo.initialPS = *(u8 *)si->buffer;
            DCInvalidateRange(si->buffer, 1);
            switch (si->type) {
            case 0:
                newsmp.compType = 2;
                break;
            case 1:
                newsmp.extraData = &si->adpcmInfo;
                newsmp.compType = 4;
                break;
            }
            hwInitSamplePlayback(si->voice, -1, &newsmp, 1, -1, synthVoice[si->voice].id, 1, 1);
            f = (si->frq / (float)synthInfo.mixFrq);
            hwSetPitch(si->voice, f * 4096.f);
            SetHWMix(si);
            hwStart(si->voice, si->studio);
            si->state = 2;
            if (!(si->flags & 0x20000)) {
                hwFlushStream((u8 *)si->buffer, 0, si->bytes, si->hwStreamHandle, 0, 0);
            }
            break;
        case 2: {
            cpos = hwGetPos(si->voice);

            if (si->type == 1) {
                cpos = (cpos / 14) * 14;
            }

            if (si->last != cpos) {
                if (si->last < cpos) {
                    switch (si->type) {
                    case 0: {
                        if ((len = si->updateFunction(si->buffer + si->last, cpos - si->last, 0, 0, si->user)) != 0 &&
                            si->state == 2) {
                            cpos = (si->last + len) % si->size;
                            if (!(si->flags & 0x20000)) {
                                if (cpos != 0) {
                                    hwFlushStream((u8 *)si->buffer, si->last * 2, (cpos - si->last) * 2, si->hwStreamHandle, 0, 0);
                                } else {
                                    hwFlushStream((u8 *)si->buffer, si->last * 2, (si->size - si->last) * 2, si->hwStreamHandle, 0, 0);
                                }
                            }
                            si->last = cpos;
                        }
                    } break;
                    case 1: {
                        u32 off = (si->last / 14) * 8;
                        if ((len = si->updateFunction((u8 *)si->buffer + off, cpos - si->last, 0, 0, si->user)) != 0 &&
                            si->state == 2) {
                            cpos = (si->last + len) % si->size;
                            if (!(si->flags & 0x20000)) {
                                if (cpos != 0) {
                                    hwFlushStream((u8 *)si->buffer, off, ((cpos + 13) / 14) * 8 - off, si->hwStreamHandle, 0, 0);
                                } else {
                                    hwFlushStream((u8 *)si->buffer, off, (si->bytes) - off, si->hwStreamHandle, 0, 0);
                                }
                            }
                            si->last = cpos;
                        }
                    } break;
                    }
                } else if (cpos == 0) {
                    switch (si->type) {
                    case 0:
                        if ((len = si->updateFunction(si->buffer + si->last, si->size - si->last, 0, 0, si->user)) &&
                            si->state == 2) {
                            cpos = (si->last + len) % si->size;
                            if (!(si->flags & 0x20000)) {
                                if (cpos == 0) {
                                    hwFlushStream((u8 *)si->buffer, si->last * 2, si->bytes - (si->last * 2), si->hwStreamHandle, 0, 0);
                                } else {
                                    hwFlushStream((u8 *)si->buffer, si->last * 2, (cpos - si->last) * 2, si->hwStreamHandle, 0, 0);
                                }
                            }
                            si->last = cpos;
                        }
                        break;
                    case 1: {
                        u32 off = ((si->last / 14) * 8);
                        if ((len = si->updateFunction((u8 *)si->buffer + off, si->size - si->last, 0, 0, si->user)) &&
                            si->state == 2) {
                            cpos = (si->last + len) % si->size;
                            if (!(si->flags & 0x20000)) {
                                if (cpos == 0) {
                                    hwFlushStream((u8 *)si->buffer, off, si->bytes - off, si->hwStreamHandle, 0, 0);
                                } else {
                                    hwFlushStream((u8 *)si->buffer, off, ((cpos + 13) / 14) * 8 - off, si->hwStreamHandle, 0, 0);
                                }
                            }
                            si->last = cpos;
                        }
                    } break;
                    }
                } else {
                    switch (si->type) {
                    case 0:
                        if ((len = si->updateFunction(si->buffer + si->last, si->size - si->last, si->buffer, cpos, si->user)) &&
                            si->state == 2) {
                            cpos = (si->last + len) % si->size;
                            if (!(si->flags & 0x20000)) {
                                if (len > si->size - si->last) {
                                    hwFlushStream((u8 *)si->buffer, si->last * 2, (si->bytes - si->last * 2), si->hwStreamHandle, 0, 0);
                                    hwFlushStream((u8 *)si->buffer, 0, cpos * 2, si->hwStreamHandle, 0, 0);
                                } else if (cpos == 0) {
                                    hwFlushStream((u8 *)si->buffer, si->last * 2, (si->bytes - si->last * 2), si->hwStreamHandle, 0, 0);
                                } else {
                                    hwFlushStream((u8 *)si->buffer, si->last * 2, (cpos - si->last) * 2, si->hwStreamHandle, 0, 0);
                                }
                            }
                            si->last = cpos;
                        }
                        break;
                    case 1: {
                        u32 off = (si->last / 14) * 8;
                        if ((len = si->updateFunction((u8 *)si->buffer + off, si->size - si->last, si->buffer, cpos, si->user)) &&
                            si->state == 2) {
                            cpos = (si->last + len) % si->size;
                            if (!(si->flags & 0x20000)) {
                                if (len > si->size - si->last) {
                                    hwFlushStream((u8 *)si->buffer, off, si->bytes - off, si->hwStreamHandle, 0, 0);
                                    hwFlushStream((u8 *)si->buffer, 0, (cpos / 14) << 3, si->hwStreamHandle, 0, 0);
                                } else if (cpos == 0) {
                                    hwFlushStream((u8 *)si->buffer, off, si->bytes - off, si->hwStreamHandle, 0, 0);
                                } else {
                                    hwFlushStream((u8 *)si->buffer, off, ((cpos + 13) / 14) * 8 - off, si->hwStreamHandle, 0, 0);
                                }
                            }
                            si->last = cpos;
                        }
                    } break;
                    }
                }

                if (si->state == 2 && !(si->flags & 0x20000) && si->type == 1) {
                    hwSetStreamLoopPS(si->voice, ((const u8 *)si->buffer)[0]);
                }
            }
        } break;
        }
    }
}
