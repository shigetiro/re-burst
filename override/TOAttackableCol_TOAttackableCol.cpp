// sonar-override: psov3 .text:0x80157AD8 portability
// The float at this + 0x334, pad_334 at the console's offsets, is set through that offset; on the host the
// members before it hold pointers of eight bytes, so the write would land in another member. 500.0f is copied
// into pad_334. Retired when the decomp types and writes the member (pso-decomp-puns-e8000a1d.md). Everything
// else is the game's.
#include <string.h>

TOAttackableCol::TOAttackableCol(ObjectSetData *set_data) : TObjChara(tl_05) {
    m_name = attackable_col_name;
    apply_object_set_data(set_data);
    calc_attach_pos();
    set_actor_flags(0x60000000);
    init_collision_body_parts(this, &attackable_col_collision_parts, 1);
    set_indexed_flags(0, 0x718);
    register_object_by_id();
    this->mode = 0;
    {
        f32 limit = 500.0f;
        memcpy(this->pad_334, &limit, sizeof(limit));
    }
    this->pad_338 = 50.0f;
    this->init_params();
}
