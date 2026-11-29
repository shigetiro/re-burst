// sonar-override: psov3 .text:0x801F624C portability
// A quest's script from memory. The decompilation allocates the script's size and 0x400 after it, the console's 256
// registers of 4 bytes, which init_quest_script_context places after the script; the host's QuestValue is 8 bytes
// (step 16b's E7), so the block has 256 QuestValues after the script. The copy keeps the console's 0x400 past the
// script, which init_quest_script_context then clears. Everything else is the game's. Retired by the decompilation
// writing the register file's size as 0x100 * sizeof(QuestValue), if the function still matches.
TQuestManager::TQuestManager(TObject *parent, void *data, s32 size) : TObject(parent) {
    s32 alloc_size;
    if (size < 0) {
        queue_destruction();
    } else {
        alloc_size = size + 0x400;
        script = static_cast<QuestBinHeader *>(alloc(size + 0x100 * sizeof(QuestValue)));
        memcpy(script, data, alloc_size);
        quest_mission_manager = this;
        init_quest_script_context(script, &ctx);
        kind = 0;
    }
    TQuestThread::clear_thread_state();
}
