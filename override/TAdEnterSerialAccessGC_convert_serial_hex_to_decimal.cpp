// sonar-override: psov3 .text:0x803219AC portability
// The saved serial number, in eight hex digits, written in ten decimal ones. The game gives "%010lu" a u32, as long as
// MSL's long, 32 bits; the host's C library, which replaces MSL's stdio, reads a long of 64 bits for it on a 64-bit
// host. "%010u" writes the console's text on any C library.
char *TAdEnterSerialAccessGC::convert_serial_hex_to_decimal(const char *serial) {
    u32 value = 0;
    sscanf(serial, "%08X", &value);
    memset(serial_decimal_buffer, 0, 0x40);
    if (value != 0) {
        sprintf(serial_decimal_buffer, "%010u", value);
    }
    return serial_decimal_buffer;
}
