// sonar-override: psov3 .text:0x801F5DD0 portability
// The decompilation clears the quest VM's register file by 1024 bytes, the console's 256 registers of 4 bytes; the
// host's QuestValue is 8 bytes (step 16b's E7), so the size is 256 QuestValues. Everything else is the game's. Retired
// by the decompilation writing the size as 0x100 * sizeof(QuestValue), if the function still matches.
void TQuestThread::clear_buffer(TQuestManager *root) {
    if (root->ctx.registers != NULL) {
        memset(root->ctx.registers, 0, 0x100 * sizeof(QuestValue));
    }
}
