// sonar-override: psov3 .text:0x8007F8D0 portability
// The game reads and clears a byte the program before it left at 0x8000AA30 in the console's low memory: which memory
// card slots the network settings' load reads (NetworkSettings.cpp, disc_error_code), 0 for both. A host maps nothing
// there and keeps no memory from one program to the next, so the byte is the port's own here, 0 as after a first boot,
// as the block the programs share is (seam/launch_dol_context.cpp). Everything else is the game's.
static u8 slots_left_by_last_program;

void init_disc_error_messages(void) {
    s32 z = 0;
    u8 *p = &slots_left_by_last_program;
    lbl_805D4EB8 = z;
    lbl_805D4EBC = -1;
    lbl_805D4EC0 = z;
    lbl_805D4EC4 = z;
    disc_error_code = *p;
    *p = z;
    init_shared_memory();
    set_disc_messages_byte0(0);
    set_disc_error_message(4, disc_error_message_text);
    set_disc_error_message(1, disc_error_insert_disc_text);
    set_disc_error_message(0, disc_error_cover_open_text);
    set_disc_error_message(2, disc_error_wrong_disc_text);
    set_disc_error_message(3, disc_error_read_failed_text);
}
