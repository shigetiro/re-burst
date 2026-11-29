// The game's functions that read or write numbers through the C library's formats, against the text MSL's gave on the
// console: the serial number between its typed decimal and its saved hex. The host's C library replaces MSL's stdio,
// and its long is 64 bits on a 64-bit host where MSL's is 32; the game gives each format the type it names.
#include "types.h"
#include "pso/ui/frontend/TAdEnterSerialAccessGC.h"

#include <cstdio>
#include <cstring>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_formats.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

bool is(const char* text, const char* want) { return std::strcmp(text, want) == 0; }

// The typed decimal in eight hex digits; a number past 32 bits wraps, as MSL's scanf wraps it.
void typed_serial() {
    CHECK(is(TAdEnterSerialAccessGC::hex_to_decimal_string("1234567890"), "499602D2"));
    CHECK(is(TAdEnterSerialAccessGC::hex_to_decimal_string("0000000042"), "0000002A"));
    CHECK(is(TAdEnterSerialAccessGC::hex_to_decimal_string("4294967295"), "FFFFFFFF"));
    CHECK(is(TAdEnterSerialAccessGC::hex_to_decimal_string("9999999999"), "540BE3FF"));
    CHECK(is(TAdEnterSerialAccessGC::hex_to_decimal_string(""), "00000000"));
}

// The saved hex in ten decimal digits, or nothing for a serial of 0; the saved serial is 8 bytes with no end of its
// own, and the format reads no more than them.
void saved_serial() {
    const char saved[10] = {'4', '9', '9', '6', '0', '2', 'D', '2', '7', '7'};
    CHECK(is(TAdEnterSerialAccessGC::convert_serial_hex_to_decimal(saved), "1234567890"));
    CHECK(is(TAdEnterSerialAccessGC::convert_serial_hex_to_decimal("0000002A"), "0000000042"));
    CHECK(is(TAdEnterSerialAccessGC::convert_serial_hex_to_decimal("FFFFFFFF"), "4294967295"));
    CHECK(is(TAdEnterSerialAccessGC::convert_serial_hex_to_decimal("00000000"), ""));
    CHECK(is(TAdEnterSerialAccessGC::serial_to_hex_string(saved), "1234567890"));
    CHECK(is(TAdEnterSerialAccessGC::serial_to_hex_string("0000002A"), "0000000042"));
    CHECK(is(TAdEnterSerialAccessGC::serial_to_hex_string("FFFFFFFF"), "4294967295"));
    CHECK(is(TAdEnterSerialAccessGC::serial_to_hex_string("00000000"), ""));
}

} // namespace

int preburst_check_formats() {
    typed_serial();
    saved_serial();
    if (failures != 0)
        std::printf("preburst_formats: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
