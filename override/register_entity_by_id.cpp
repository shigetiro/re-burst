// sonar-override: psov3 .text:0x80154B60 portability
// entity_table holds the actors in the order of their ids, each a pointer (CollisionActorLookup.h). An actor whose id
// is below the last's goes in at its place, the actors after it moved up one slot by a memcpy of 4 bytes an actor.
// On the host a slot is 8 bytes, so the copy moved half the actors, and the slot after the last was left NULL, which
// the next actor's insert read: Pioneer 2's shop door (TObjCityDoorBase's constructor, from apply_floor_set_rows)
// crashed here with five actors in the table and the fifth NULL. The console's memcpy copies from the end when its
// destination is above its source (PowerPC_EABI_Support __mem.c, 0x8000E41C: cmplw r4, r3; blt to the backward loop),
// so this overlapping move is right there; the host's memcpy promises nothing for one, so here it is a memmove of the
// pointers' size. Retired by the decompilation sizing the move by the slots' size, sizeof(TObjCollidable *), if the
// function still matches, once the port's memcpy copies overlapping bytes as the console's does.
u16 register_entity_by_id(TObjCollidable *actor) {
    u16 id;
    s32 lo;
    s32 mid;
    s32 hi;
    u16 kind;

    id = actor->entity_id;
    if (id == 0xFFFF) {
        return id;
    }
    hi = entity_table_count - 1;
    if (hi > -1 && id < entity_table[hi]->entity_id) {
        lo = 0;
        while (lo < hi) {
            mid = (lo + hi) / 2;
            if (entity_table[mid]->entity_id < id) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (id == entity_table[lo]->entity_id) {
            return id;
        }
        memmove(&entity_table[lo + 1], &entity_table[lo], (entity_table_count - lo) * sizeof(entity_table[0]));
    } else {
        lo = entity_table_count;
    }
    entity_table[lo] = actor;
    entity_table_count++;
    kind = actor->get_entity_id();
    if (kind < 0x1000) {
        registered_player_count++;
    } else if (kind < 0x4000) {
        registered_enemy_count++;
    } else {
        registered_object_count++;
    }
    return id;
}
