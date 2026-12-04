// sonar-override: psov3 .text:0x803E5B94 portability
// The request's opening, as the game's own, with the candidate's number label copied without a terminator. The
// original copies "  1." into candidate_number_label, four bytes, with strcpy, so the terminator lands in the high
// byte of quest_page_node_index, the variable the console's linker placed next. That byte is zero there already, as
// the index never leaves 0 to the page's count, and render_quest_text_page reads the label up to it (its override
// passes a terminated copy). On the host the label's neighbor is another variable. No change to the decompilation
// retires it: the decompilation matches the console's symbols and code, which writes past the label. Found by
// ./preburst sanitize as a write past candidate_number_label.
s32 ask_request_open(ImeRequestWord *args) {
    u32 i;
    for (i = 0; i < ARRAY_COUNT(name_entry_name_buffer); i++) {
        name_entry_name_buffer[i] = 0;
        name_entry_text_buffer[i] = 0;
    }
    {
        const char *src = args[0].text;
        strcpy(ask_convert_string.value, src);
    }
    ask_state = 0;
    lbl_805D7830 = 0;
    ask_initialized = 1;
    lbl_805D7828 = 0;
    allowed_char_bitmap = ask_header_buffer + 0x4E;
    ask_file_handle = -1;
    ask_header_dirty = 0;
    ask_learning_enabled = 0;
    number_format_mode = 0;
    ask_dictionary_open_mode = 0x8002;
    ask_convert_mode = 0;
    lbl_805D7884 = 1;
    ask_tokens_only = 0;
    japanese_punctuation_enabled = 1;
    lbl_805D78E0 = 0x4000;
    text_input_mode = 0;
    ask_match_length_limit = 36;
    memcpy(candidate_number_label, "  1.", 4);
    strcpy((char *)ask_display_prefix.text, (const char *)"  \x8E\x63      "); // "  残      " (remaining)
    ask_learning_active = 0;
    lbl_805D7844 = 0;
    lbl_805D7840 = 0;
    lbl_805D783C = 0;
    lbl_805D7838 = 0;
    ask_free_list_ready_flag = 1;
    return 0;
}
