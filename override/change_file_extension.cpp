// sonar-override: psov3 .text:0x8013189C portability
// A file name with its extension changed, as the game's own, with the dot appended as the string ".". The original
// appends file_extension_dot, a one-byte const char, by strcat, so its terminator is the byte after the object: on the
// console that is its .sdata2 padding, zero, and the dot alone is appended. On the host the byte after the object is
// whatever the build put there; a nonzero one appends more than the dot. pso-decomp declaring file_extension_dot as
// the string "." (its .sdata2 padding is zero) retires this override.
s32 change_file_extension(char *dest, char *filename, const char *ext) {
    char buf[0x20];
    char *p;
    s32 n;
    if (dest == 0) {
        dest = filename;
    }
    p = buf;
    for (n = 0x20; n != 0; n--) {
        *p = *filename;
        if (*p == '.' || *p == 0) {
            break;
        }
        p++;
        filename++;
    }
    if (p > &buf[27]) {
        return -1;
    }
    *p = 0;
    strcat(buf, ".");
    strcat(buf, ext);
    strncpy(dest, buf, 0x20);
    return 0;
}
