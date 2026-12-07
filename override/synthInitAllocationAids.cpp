// sonar-override: psov3 .text:0x803B3210 portability
// Guards voiceInitFreeList against synthInfo.voiceNum == 0 so voiceList[-1].next is never written out of bounds.
void synthInitAllocationAids(void) {
    u32 i;

    if (synthInfo.voiceNum != 0) {
        for (i = 0; i < synthInfo.voiceNum; ++i) {
            voiceList[i].prev = i - 1;
            voiceList[i].next = i + 1;
            voiceList[i].user = 1;
        }
        voiceList[0].prev = 0xff;
        voiceList[synthInfo.voiceNum - 1].next = 0xff;
        voiceListRoot = 0;
        voiceListInsert = synthInfo.voiceNum - 1;
    } else {
        voiceListRoot = 0xff;
        voiceListInsert = 0xff;
    }
    voiceInitPrioSort();
    voiceFxRunning = 0;
    voiceMusicRunning = 0;
}
