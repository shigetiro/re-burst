// sonar-override: psov3 .text:0x80363B1C interpolation
// TEquippedItemDrawTask is a single TObject dispatcher that renders every player's equipped TItem in a loop across
// multiple render passes (opaque hilt in render_geometry, translucent photon blade in render_objects). Without
// per-item object ownership and draw-distance isolation, any off-screen player's equipped item kept for shadow or
// reflection reach marks TEquippedItemDrawTask itself unseen, hiding every subsequent equipped item in that pass and
// every player's translucent weapon blade in the next pass, and cross-pairs draw IDs across players. Wrapping each
// item in preburst_object_begin(item) and preburst_distance_render_each(item, ...) gives each equipped item its own
// draw identity, unseen mark, and muted game replay (including its weapon trail blocks). Nothing in the decompilation
// retires it: object identity and draw-distance isolation are port seams.
#include "preburst_seam.h"
#include "pso/effect/item/TItemEffectWeapon.h"
#include "pso/item/ItemType.h"
#include "pso/weapon/TItemWeapon.h"

namespace {

void touch_weapon_trails(TItem *item) {
    if (item->get_item_type() != ITEM_TYPE_WEAPON) {
        return;
    }
    TItemWeapon *weapon = static_cast<TItemWeapon *>(item);
    for (s32 i = 0; i < ARRAY_COUNT(weapon->trails); ++i) {
        TItemEffectWeapon *trail = weapon->trails[i];
        if (trail != NULL) {
            preburst_distance_touch(trail);
            if (trail->vertices != NULL) {
                preburst_distance_touch(trail->vertices);
            }
        }
    }
}

void render_equipped_item(void *object) {
    TItem *item = static_cast<TItem *>(object);
    touch_weapon_trails(item);
    item->render_equipped();
}

} // namespace

void TEquippedItemDrawTask::render() {
    set_default_alpha_blend();
    saved_model_render_flags = model_render_flags;
    saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
    saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
    copy_argb(&saved_model_draw_color, &model_material_color);
    u32 *id = player_item_id_list->item_ids;
    s32 remaining = player_item_id_list->count;
    while (remaining != 0) {
        TItem *item = find_equipped_item(*id++);
        if (item != NULL) {
            preburst_object_begin(item);
            preburst_distance_render_each(item, render_equipped_item);
            preburst_object_end();
            set_default_alpha_blend();
            copy_argb(&model_material_color, &saved_model_draw_color);
            chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
            chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
            model_render_flags = saved_model_render_flags;
        }
        --remaining;
    }
}
