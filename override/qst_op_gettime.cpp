// sonar-override: psov3 .text:0x801EFE24 portability
// The decompilation declares the date an s32 and hands its address on as a DateStamp, which getDateStamp fills with
// 10 bytes: the console's frame had room past it, the host's does not. The date is declared a DateStamp here. Retired
// by the decompilation declaring it a DateStamp, if the function still matches.
void qst_op_gettime(u8 reg) {
    DateStamp date;
    s32 seconds;
    getDateStamp(&date);
    DateToSeconds(&date, (int *)(&seconds));
    qst_registers[reg].i = seconds;
}
