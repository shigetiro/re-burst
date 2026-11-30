// sonar-override: psov3 .text:0x8012C384 portability
// The punch's spark goes to the struck body's center, which the game reads through TargetEntityManager, a view of
// the actor at the console's offsets: its bodies at 0xA4 and its body count after them. On the host the actor's
// members before them hold pointers of eight bytes, so the view would read other members. The actor is read as the
// TObjCollidable it is: bodies[extra].center within body_count. Retired when the decomp reads the actor by its
// members (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include "pso/object/base/TObjCollidable.h"

void rocket_punch_target_impact(s32 layer, u32 weapon, u32 target, s32 extra) {
    TObjCollidable *m;
    rocket_punch_return_timer(weapon);
    m = (TObjCollidable *)find_entity_by_id(target);
    if (m && m->bodies && extra < m->body_count) {
        spawn_particle_effect(&m->bodies[extra].center, 0x45);
    }
}
