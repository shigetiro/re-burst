// sonar-override: psov3 .text:0x80101BE4 portability
// Places the item in the item registry, the item pointers sorted by id, as the game's own, moving the pointers above
// its place up by the size of a pointer. The original moves (count - place) * 4 bytes, the console's 4-byte pointer: on
// the host that moves half of them, so an item placed below the last loses the pointers above, and the registry's
// count then covers pointers it never wrote. Here the count of bytes is the host pointer's, sizeof(TItem *). The
// game's memcpy moves overlapping bytes, as the console's did. A stopgap, kept to the one changed size: the rule
// sonarlib's layout pass is getting for byte counts that are a count times the console's pointer size, over storage
// that holds pointers, fixes this at every such site and retires this override; so does pso-decomp writing the size
// as sizeof(TItem *), once that still matches.
s32 TItem::insert_sorted_by_id() {
    s32 id;
    s32 lo;
    s32 mid;
    s32 hi;
    id = item_id;
    hi = item_registry_count - 1;
    if (id == -1) {
        item_desync_detected = 1;
        return id;
    }
    if (hi > -1 && id < (s32)item_registry_sorted_entries[hi]->item_id) {
        lo = 0;
        while (lo < hi) {
            mid = (lo + hi) >> 1;
            if ((s32)item_registry_sorted_entries[mid]->item_id < id) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        TItem **slot = &item_registry_sorted_entries[lo];
        if (id == (s32)(*slot)->item_id) {
            item_desync_detected = 1;
            return id;
        }
        memcpy(&item_registry_sorted_entries[lo + 1], slot, (item_registry_count - lo) * sizeof(TItem *));
    } else {
        lo = item_registry_count;
    }
    item_registry_sorted_entries[lo] = this;
    item_registry_count++;
    return id;
}
