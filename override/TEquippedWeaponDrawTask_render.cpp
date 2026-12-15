// sonar-override: psov3 .text:0x80363D4C interpolation
// TEquippedWeaponDrawTask renders deferred equipped weapons for every player in one loop. Wrapping each queued TItem
// in preburst_object_begin(item) and preburst_distance_render_each(item, ...) gives each weapon its own draw identity,
// unseen mark, and muted game replay so an off-screen player's deferred weapon kept for shadow or reflection reach
// never hides other players' weapons or cross-pairs draw IDs across players. Nothing in the decompilation retires it.
#include "preburst_seam.h"
#include "pso/effect/item/TItemEffectWeapon.h"
#include "pso/item/ItemType.h"
#include "pso/weapon/TItemWeapon.h"

namespace {

void touch_deferred_weapon_trails(TItem *item) {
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

void render_deferred_weapon_item(void *object) {
    TItem *item = static_cast<TItem *>(object);
    touch_deferred_weapon_trails(item);
    set_draw_list_mask(1);
    item->render_equipped_deferred();
    set_default_alpha_blend();
    copy_argb(&model_material_color, &saved_model_draw_color);
    chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
    chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
    model_render_flags = saved_model_render_flags;
    set_draw_list_mask(2);
    item->render_equipped_deferred();
    set_default_alpha_blend();
    copy_argb(&model_material_color, &saved_model_draw_color);
    chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
    chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
    model_render_flags = saved_model_render_flags;
}

} // namespace

void TEquippedWeaponDrawTask::render() {
    u32 *id;
    s32 remaining;
    TItem *item;
    set_default_alpha_blend();
    saved_model_render_flags = model_render_flags;
    saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
    saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
    copy_argb(&saved_model_draw_color, &model_material_color);
    remaining = equipped_weapon_draw_queue->count;
    id = equipped_weapon_draw_queue->item_ids;
    while (remaining != 0) {
        item = find_equipped_item(*id++);
        if (item != NULL) {
            preburst_object_begin(item);
            preburst_distance_render_each(item, render_deferred_weapon_item);
            preburst_object_end();
        }
        remaining--;
    }
    restore_draw_list_mask();
    equipped_weapon_draw_queue->count = 0;
}
