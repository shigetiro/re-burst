// sonar-override: psov3 .text:0x801F2EF4 portability
// The call stack is copied between the running VM's qst_call_stack and the context by sizeof(call_stack) bytes;
// the host64 layout pass widens qst_call_stack to saddr[64] but not the context's call_stack (s32[64]), so the copy
// would take the first 32 entries' halves and drop the rest. It is copied entry by entry, each a bytecode offset.
// Retired when the decomp gives both stacks one element type (pso-decomp-puns-e8000a1d.md). Everything else is
// the game's.
void QuestVmContext::save_globals() {
    code = qst_code;
    function_table = qst_function_table;
    registers = qst_registers;
    message_window = qst_message_window;
    list_window = qst_list_window;
    result_register = qst_result_register;
    call_stack_depth = qst_call_stack_depth;
    pc = qst_pc;
    pad_24 = lbl_805D5E94;
    pad_28 = lbl_805D5E9C;
    message_speaker = qst_message_speaker;
    arg_count = qst_arg_count;
    memcpy(args, qst_args, sizeof(args));
    for (s32 i = 0; i < 64; i++) {
        call_stack[i] = (s32)qst_call_stack[i];
    }
    qst_message_window = NULL;
    qst_list_window = NULL;
    pad_154 = TLobby__data_805D5EA8;
    pad_155 = TLobby__data_805D5EA9;
    pad_156 = TLobby__data_805D5EAA;
    pad_158 = TLobby__data_805D5EAC;
    item_name_entry = qst_item_name_entry;
    qst_item_name_entry = NULL;
    item_name_select = qst_item_name_select;
    qst_item_name_select = NULL;
    item_ok_window = qst_item_ok_window;
    qst_item_ok_window = NULL;
    pack_select_window = qst_pack_select_window;
    qst_pack_select_window = NULL;
    pack_select_help_window = qst_pack_select_help_window;
    qst_pack_select_help_window = NULL;
    statistic_arg1 = qst_statistic_arg1;
    statistic_arg2 = qst_statistic_arg2;
}
