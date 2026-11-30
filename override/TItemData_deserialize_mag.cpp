// sonar-override: psov3 .text:0x8010D614 portability
// data2 is held in the host's order, its word the console's value. The console reads a mag's synchro, IQ, photon
// blast flags and color as the word's bytes 0 to 3, its bits 24 to 31 down to 0 to 7, so they are read there by
// value: data2.data_u8[k] would read the word's other end on a little-endian host. Retired when the decomp indexes
// data2's bytes from the word's value (a byte-index macro or member order by endianness,
// pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TItemData::deserialize_mag(MagStats *dst) {
    if (dst != 0) {
        TItemData tmp = *this;
        tmp.bswap_fields();
        dst->photon_blasts = tmp.data1.data_u8[3];
        dst->def = tmp.data1.data_u16[2] & 0x7ffe;
        dst->pow = tmp.data1.data_u16[3] & 0x7ffe;
        dst->dex = tmp.data1.data_u16[4] & 0x7ffe;
        dst->mind = tmp.data1.data_u16[5] & 0x7ffe;
        dst->synchro = (u8)(tmp.data2.data_u32 >> 24);
        dst->iq = (u8)(tmp.data2.data_u32 >> 16);
        dst->photon_blast_flags = (u8)(tmp.data2.data_u32 >> 8);
        dst->color = (u8)tmp.data2.data_u32;
    }
}
