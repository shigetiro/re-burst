// sonar-override: psov3 .text:0x80101B20 portability
// Takes the item out of the item registry, the item pointers sorted by id, as the game's own, moving the pointers
// above it down by the size of a pointer. The original moves (count - (place + 1)) * 4 bytes, the console's 4-byte
// pointer: on the host that moves half of them, so the registry keeps a pointer to the item it took out and loses one
// above it. Here the count of bytes is the host pointer's, sizeof(TItem *). A stopgap, kept to the one changed size:
// the rule sonarlib's layout pass is getting for byte counts that are a count times the console's pointer size, over
// storage that holds pointers, fixes this at every such site and retires this override; so does pso-decomp writing
// the size as sizeof(TItem *), once that still matches.
s32 TItem::unregister_item() {
    s32 lo;
    s32 id;
    s32 mid;
    s32 hi;
    lo = 0;
    id = item_id;
    hi = item_registry_count - 1;
    while (lo < hi) {
        mid = (lo + hi) >> 1;
        if ((s32)item_registry_sorted_entries[mid]->item_id < id) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    TItem **slot = &item_registry_sorted_entries[lo];
    if (*slot == this) {
        memcpy(slot, &item_registry_sorted_entries[lo + 1], (item_registry_count - (lo + 1)) * sizeof(TItem *));
        item_registry_count--;
        item_registry_sorted_entries[item_registry_count] = NULL;
        return id;
    }
    return -1;
}
