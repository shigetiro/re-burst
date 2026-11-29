// sonar-override: psov3 .text:0x801E6F78 portability
// The script's pushs pushes a string's address as the next argument: qst_getargs_cstring copies the string into
// qst_cstring_buffer and calls this through QuestHandlerString with the buffer's address (QuestOpcodeHandlers.cpp:
// 4941-4945). The decompilation defines it to take an int and store the argument's i, which on the console is the
// address's 4 bytes (stwx r3); on the host the int kept the address's low 32 bits, and qst_op_message's text, the
// argument's str, pointed outside the game when Pioneer 2's script opened a balloon. Here it takes the char * and
// stores the argument's str, as the shadowed QuestOpcodeTables.h declares it. Retired by the decompilation declaring
// and defining it with a char *, storing str, if the function still matches.
void qst_op_arg_pushs(char *a0) {
    int old = qst_arg_count;
    qst_arg_count = old + 1;
    qst_args[old].str = a0;
}
