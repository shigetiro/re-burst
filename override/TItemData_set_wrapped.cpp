// sonar-override: psov3 .text:0x8010C498 portability
// data2 is held in the host's order, its word the console's value, which TItemData::bswap puts in the wire's order on
// either machine. The console's byte 2 of the word is its bits 8 to 15, so a mag's wrapped flag is set there by value,
// where data2.data_u8[2] would be another byte of the word on a little-endian host. Retired when the decomp indexes
// data2's bytes from the word's value (a byte-index macro or member order by endianness,
// pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TItemData::set_wrapped() {
    switch (data1.data_u8[0]) {
    case ITEM_TYPE_WEAPON:
    case ITEM_TYPE_ARMOR:
        data1.data_u8[4] |= item_wrapped_flag;
        break;
    case ITEM_TYPE_TOOL:
        if (lookup_item_def() == 0) {
            data1.data_u8[3] |= item_wrapped_flag;
        }
        break;
    case ITEM_TYPE_MAG:
        data2.data_u32 |= (u32)item_wrapped_flag << 8;
        break;
    }
}
