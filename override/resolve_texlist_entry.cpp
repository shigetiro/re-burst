// sonar-override: psov3 .text:0x803D9E38 portability
// A paletted texture takes the previous texture's state, which the game reads through ResolveTexlistEntryTable,
// a view of the texture list at the console's 12-byte NJS_TEXNAME (8 bytes, then the entries' texaddr each 12
// bytes on). On the host a texture name is 24 bytes and the view's entries 16, so the view would read another
// entry's bytes. The previous texture's state is read as table[j].texture, the member the view stands for.
// Retired when the decomp reads the texture by the member (pso-decomp-puns-e8000a1d.md). Everything else is the
// game's.

s32 resolve_texlist_entry(s32 *texlist_arg, u32 idx, s32 *out_surface, u32 *out_tlut) {
    GinjaTextureState *slot;
    u32 j;
    GinjaSurfaceState *surface;
    GinjaSurfaceState *surface_hit;
    GinjaTextureState *state;
    s32 flags;
    s32 record_index;
    NJS_TEXNAME *table;
    GinjaTextureState *prev_entry;
    NJS_TEXNAME *entry;
    NJS_TEXLIST *texlist = (NJS_TEXLIST *)texlist_arg;
    table = texlist->textures;
    entry = &table[idx];
    flags = entry->attr;
    if (((u32) (flags & 0x10000) != 0) && (idx != 0)) {
        *out_tlut = (u32) (entry->texaddr & 0xFC000000) >> 0x1AU;
        j = idx - 1;
        prev_entry = table[j].texture;
        *out_surface = prev_entry->surface->id;
        record_index = find_texture_by_surface_and_tlut((int) (*out_surface), (int) (*out_tlut));
        if (record_index < 0) {
            if (find_free_texture_slot(&slot, NULL) < 0) {
                return -1;
            }
            entry->texture = slot;
            slot->tlut_name = *out_tlut;
            slot->surface = prev_entry->surface;
            slot->ref_count = 1;
            surface = slot->surface;
            surface->ref_count = surface->ref_count + 1;
            slot->reserved14 = prev_entry->reserved14;
            notify_texture_state_ready(slot);
            goto done;
        }
        state = &texture_states[record_index];
        slot = state;
        entry->texture = state;
        surface_hit = slot->surface;
        surface_hit->ref_count = surface_hit->ref_count + 1;
        slot->ref_count = slot->ref_count + 1;
    done:
        return 1;
    }
    if ((u32) (flags & 0x800000) != 0) {
        *out_surface = entry->texaddr;
        *out_tlut = -1U;
    } else if ((u32) (flags & 0x01000000) != 0) {
        *out_surface = entry->texaddr & 0x03FFFFFF;
        *out_tlut = (u32) (entry->texaddr & 0xFC000000) >> 0x1AU;
    } else {
        *out_surface = -1;
        *out_tlut = (u32) (entry->texaddr & 0xFC000000) >> 0x1AU;
    }
    return 0;
}
