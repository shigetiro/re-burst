// sonar-override: psov3 .text:0x8010D510 portability
// data2 is held in the host's order, its word the console's value, which TItemData::bswap puts in the wire's order on
// either machine. The console writes a mag's synchro, IQ, photon blast flags and color as the word's bytes 0 to 3,
// its bits 24 to 31 down to 0 to 7, so they are written there by value: data2.data_u8[k] would put them at the word's
// other end on a little-endian host. Retired when the decomp indexes data2's bytes from the word's value (a
// byte-index macro or member order by endianness, pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TItemData::serialize_mag(const MagStats *mag) {
    TItemData copy;
    copy.data1.data_u8[0] = data1.data_u8[0];
    copy.data1.data_u8[1] = data1.data_u8[1];
    copy.data1.data_u8[2] = mag->get_level();
    copy.data1.data_u8[3] = mag->photon_blasts;
    copy.data1.data_s16[2] = mag->def & 0x7FFE;
    copy.data1.data_s16[3] = mag->pow & 0x7FFE;
    copy.data1.data_s16[4] = mag->dex & 0x7FFE;
    copy.data1.data_s16[5] = mag->mind & 0x7FFE;
    copy.id = id;
    copy.data2.data_u32 = ((u32)(u8)mag->synchro << 24) | ((u32)(u8)mag->iq << 16) |
                          ((u32)(u8)mag->photon_blast_flags << 8) | (u32)(u8)mag->color;
    copy.bswap_fields();
    copy_from(&copy);
}
