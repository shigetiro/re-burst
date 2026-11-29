// sonar-override: psov3 .text:0x80120C5C portability
// The request of a weapon's model, as the game's own, with an S-rank weapon's model read as the console's byte. The
// unit declares srank_weapon_model_ids as an array of a struct of three s32, a u16 and a u8 (TItemWeapon.cpp, before
// this function), copies the first and reads the copy's bytes by the weapon's motion type; the definition is four u32
// (WeaponAttackActionData.cpp), the model ids 0xAA to 0xB8 in order on the console's big-endian bytes. On the
// little-endian host each word's bytes are the other way round, and the struct's u16 and u8 are read from the wrong
// ones, so a weapon would load another weapon's model. The unit's declaration stands, so the byte is taken from the
// definition's own words, as the console's memory held it. The console's copy left its last byte, the struct's padding,
// as the stack held it, so a motion type of 15 read the stack; here it reads the definition's last byte, 0. The fifteen
// ids are the S-rank weapons' fifteen kinds, so the motion types 0 to 14 are those read; their range in the item data
// is not traced. Found by GCC's LTO link (-Wlto-type-mismatch, tests/declarations.toml); retired when the definition is
// the model ids as u8 bytes and the unit reads those.
void TItemWeapon::request_equipped_model() {
    u8 v = this->get_item_group();
    if (v >= 0xAA) {
        const u32 *words = reinterpret_cast<const u32 *>(srank_weapon_model_ids);
        u32 m = get_motion_type();
        v = (u8)(words[m >> 2] >> (24 - 8 * (m & 3)));
    }
    this->request_model_load(v);
    this->create_weapon_trail_effects();
}
