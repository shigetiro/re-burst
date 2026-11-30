// sonar-override: psov3 .text:0x801F56A8 portability
// The arguments and the call stack are copied as the console's byte blocks of 0x20 and 0x100 bytes at offsets
// from the context, arg_count at 0x30; on the host the pointers before them are eight bytes and args is
// saddr[8], 64 bytes, so the blocks would copy other members and miss args[4..7] and the call stack's end.
// arg_count, args and call_stack are copied member by member. Retired when the decomp copies the members
// (pso-decomp-puns-e8000a1d.md). Everything else is the game's.

void QuestVmContext::copy(QuestVmContext *src) {
    code = src->code;
    function_table = src->function_table;
    registers = src->registers;
    message_window = src->message_window;
    list_window = src->list_window;
    result_register = src->result_register;
    pad_18 = src->pad_18;
    call_stack_depth = src->call_stack_depth;
    pc = src->pc;
    pad_24 = src->pad_24;
    pad_28 = src->pad_28;
    message_speaker = src->message_speaker;
    arg_count = src->arg_count;
    for (s32 i = 0; i < 8; i++) {
        args[i] = src->args[i];
    }
    for (s32 i = 0; i < 64; i++) {
        call_stack[i] = src->call_stack[i];
    }
    pad_154 = src->pad_154;
    pad_155 = src->pad_155;
    pad_156 = src->pad_156;
    pad_158 = src->pad_158;
    item_name_entry = src->item_name_entry;
    item_name_select = src->item_name_select;
    item_ok_window = src->item_ok_window;
    pack_select_window = src->pack_select_window;
    pack_select_help_window = src->pack_select_help_window;
    statistic_arg1 = src->statistic_arg1;
    statistic_arg2 = src->statistic_arg2;
}
