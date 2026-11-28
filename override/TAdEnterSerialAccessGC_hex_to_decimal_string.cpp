// sonar-override: psov3 .text:0x80321A24 portability
// The serial number as typed, in decimal, written in eight hex digits. The game reads it with "%lu" into an s32:
// MSL's long is 32 bits, and its scanf wraps a number past them. The host's C library, which replaces MSL's stdio,
// has a long of 64 bits on a 64-bit host, so "%lu" would write 8 bytes into value's 4. "%u" into a u32 reads the
// console's value, wrapped the same way, for any number below 2^64, which the 11 bytes of the typed serial keep it.
char *TAdEnterSerialAccessGC::hex_to_decimal_string(const char *serial) {
    u32 value = 0;
    sscanf(serial, "%u", &value);
    memset(serial_hex_buffer, 0, 0x40);
    sprintf(serial_hex_buffer, "%08X", value);
    return serial_hex_buffer;
}
