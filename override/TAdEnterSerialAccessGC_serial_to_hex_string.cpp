// sonar-override: psov3 .text:0x8032B12C portability
// The saved serial number, in eight hex digits, written in ten decimal ones for the entry screen. As in
// override/TAdEnterSerialAccessGC_convert_serial_hex_to_decimal.cpp, "%010u" gives the u32 that the game's "%010lu"
// gave MSL's 32-bit long.
char *TAdEnterSerialAccessGC::serial_to_hex_string(const char *serial) {
    u32 v = 0;
    sscanf(serial, "%08X", &v);
    memset(serial_access_hex_string_buf, 0, 0x40);
    if (v != 0) {
        sprintf(serial_access_hex_string_buf, "%010u", v);
    }
    return serial_access_hex_string_buf;
}
