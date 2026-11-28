// sonar-override: psov3 .text:0x800F9990 portability
// The archive's size is read after the load that writes it, as the console's code does (lwz r5 after the call):
// C++ leaves the order of a call's arguments open, and a host's compiler may read size first, still unset. Everything
// else is the game's.
void *load_encrypted_archive_data(const char *name) {
    s32 size;
    u8 *data = (u8 *)load_encrypted_text_archive((char *)name, &size);

    return load_rel_data_file(name, data, size);
}
