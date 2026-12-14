// sonar-override: psov3 .text:0x8026A89C seam
// Mirrors every line added to PSO's chat log (local, online received, Word Select) into the pso-rewritten recent-line
// panel (seam/chat_bar.cpp).
#include "preburst_seam.h"

void chat_log_add_line(const char *text) {
    preburst_chat_on_log_line(text);
    size_t num = strlen(text);
    s32 slot = find_free_chat_log_slot();
    char *buffer = (char *)scroll_win_chat_log_heap->heap_alloc(num + 1);
    if (buffer == NULL) {
        do {
            chat_log_remove_line(0);
            buffer = (char *)scroll_win_chat_log_heap->heap_alloc(num + 1);
        } while (buffer == NULL);
        slot = find_free_chat_log_slot();
    }
    chat_log_lines[slot] = buffer;
    strncpy(chat_log_lines[slot], text, num);
    *(char *)(num + (size_t)chat_log_lines[slot]) = 0;
}
