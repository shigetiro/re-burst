// sonar-override: psov3 .text:0x803EB4D4 portability
// The quest text's page, as the game's own, with the candidate's number label passed with a terminator. The original
// passes candidate_number_label, four bytes and none, to convert_quest_text_u8_to_u16, which reads to a zero byte: on
// the console the high byte of quest_page_node_index, the variable the console's linker placed next, which is zero,
// as quest_download_request_open's override says. On the host the label's neighbor is another variable; a copy of the
// label with its terminator is passed instead. No change to the decompilation retires it: the decompilation matches
// the console's symbols and code, which reads past the label. Found by ./preburst sanitize with
// quest_download_request_open's write.
#include <string.h>
void render_ask_text_page(void) {
    u8 *p;
    s32 n;
    u16 *buf;
    s32 i;
    AskTextNode *node;
    s32 w;
    s32 pos;
    s32 d;

    p = &ask_display_prefix.text[5];
    n = count_entry_groups(ask_page_node_head);
    n -= ask_page_node_index;
    n--;
    if (n < 0) {
        n = 0;
    }
    d = n / 100;
    if (d != 0) {
        *p++ = d + '0';
    } else {
        *p++ = ' ';
    }
    n %= 100;
    d = n / 10;
    if (d != 0 || p[-1] != 0x20U) {
        *p++ = d + '0';
    } else {
        *p++ = ' ';
    }
    n %= 10;
    *p = n + '0';
    convert_ask_text_u8_to_u16(ask_text_page_buffer, ask_display_prefix.text, 0);
    node = ask_page_node_head;
    pos = 9;
    for (i = 0; i < ask_page_node_count; i++) {
        u8 label[sizeof(candidate_number_label) + 1];
        candidate_number_label[2] = i + '1';
        memcpy(label, candidate_number_label, sizeof(candidate_number_label));
        label[sizeof(candidate_number_label)] = 0;
        pos += convert_ask_text_u8_to_u16(&ask_text_page_buffer[pos], label, 0);
        w = entry_group_text(ask_text_cursor_pos, ask_text_entry_len, node, &ask_text_page_buffer[pos]);
        if (i == ask_page_node_index) {
            set_ask_text_run_attr(&ask_text_page_buffer[pos], w, 7);
        } else {
            set_ask_text_run_attr(&ask_text_page_buffer[pos], w, 0);
        }
        pos += w;
        if ((node = next_entry_group(node)) == NULL) {
            break;
        }
    }
    buf = &ask_text_page_buffer[pos];
    for (; pos < ask_page_text_limit; pos++) {
        convert_ask_text_u8_to_u16(buf, (const u8 *)" ", 0);
        buf++;
    }
}
