// sonar-override: psov3 .text:0x801F301C portability
// The call stack is copied between the running VM's qst_call_stack and the context by sizeof(call_stack) bytes;
// the host64 layout pass widens qst_call_stack to saddr[64] but not the context's call_stack (s32[64]), so the copy
// would take the first 32 entries' halves and drop the rest. It is copied entry by entry, each a bytecode offset.
// Retired when the decomp gives both stacks one element type (pso-decomp-puns-e8000a1d.md). Everything else is
// the game's.
void QuestVmContext::load_globals() {
    qst_code = code;
    qst_function_table = function_table;
    qst_registers = registers;
    qst_message_window = message_window;
    qst_list_window = list_window;
    qst_result_register = result_register;
    qst_call_stack_depth = call_stack_depth;
    qst_pc = pc;
    lbl_805D5E94 = pad_24;
    lbl_805D5E9C = pad_28;
    qst_message_speaker = message_speaker;
    qst_arg_count = arg_count;
    memcpy(qst_args, args, sizeof(args));
    for (s32 i = 0; i < 64; i++) {
        qst_call_stack[i] = call_stack[i];
    }
    TLobby__data_805D5EA8 = pad_154;
    TLobby__data_805D5EA9 = pad_155;
    TLobby__data_805D5EAA = pad_156;
    TLobby__data_805D5EAC = pad_158;
    qst_item_name_entry = item_name_entry;
    qst_item_name_select = item_name_select;
    qst_item_ok_window = item_ok_window;
    qst_pack_select_window = pack_select_window;
    qst_pack_select_help_window = pack_select_help_window;
    qst_statistic_arg1 = statistic_arg1;
    qst_statistic_arg2 = statistic_arg2;
}
