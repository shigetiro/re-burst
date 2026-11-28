// sonar-override: psov3 .text:0x80079074 portability
// The original reads the number's bytes by index, which on the console gives the number back, and on a little-endian
// host would swap it. It gives the console's result.
u16 to_le_uint16_t(u16 val) {
    return val;
}
