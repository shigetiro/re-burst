// sonar-override: psov3 .text:0x801F6418 portability
// A quest's script from the disc. The decompilation allocates the file's size and 0x400 after it, the console's 256
// registers of 4 bytes, which init_quest_script_context places after the script; the host's QuestValue is 8 bytes
// (step 16b's E7), so the block has 256 QuestValues after the script. Everything else is the game's. Retired by the
// decompilation writing the register file's size as 0x100 * sizeof(QuestValue), if the function still matches.
TQuestManager::TQuestManager(TObject *parent, const char *filename) : TObject(parent) {
    s32 size;
    copy_name("QUEST");
    size = get_resource_file_size(filename);
    if (size < 0) {
        queue_destruction();
    } else {
        script = static_cast<QuestBinHeader *>(alloc(size + 0x100 * sizeof(QuestValue)));
        read_disc_file(filename, script);
        copy_name("..");
        quest_mission_manager = this;
        init_quest_script_context(script, &ctx);
        kind = 0;
    }
    TQuestThread::clear_thread_state();
}
