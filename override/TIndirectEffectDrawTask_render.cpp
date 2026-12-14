// sonar-override: psov3 .text:0x8033EB4C interpolation
// Queued map indirect-effect models (0x400 sections such as warped glass and water), each entry marked with a keyed
// owner derived from its model and static world placement (seam/objects.cpp, preburst_object_begin_part): the task's
// entries[] array is compacted in visibility order each tick, so drawing every entry under the single task owner
// collides their sl_owner_id ordinals whenever an earlier indirect surface is culled. Everything else is the game's.
// Nothing in the decompilation retires it: the marks are the presenter's, which the console has not.
#include "preburst_seam.h"

#include <cstring>

namespace {

uint64_t indirect_record_key(const IndirectDrawRecord &r) {
    uint32_t words[7];
    std::memcpy(&words[0], &r.placement.position.x, sizeof(float));
    std::memcpy(&words[1], &r.placement.position.y, sizeof(float));
    std::memcpy(&words[2], &r.placement.position.z, sizeof(float));
    words[3] = static_cast<uint32_t>(r.placement.angles.x);
    words[4] = static_cast<uint32_t>(r.placement.angles.y);
    words[5] = static_cast<uint32_t>(r.placement.angles.z);
    words[6] = static_cast<uint32_t>(r.effect_kind);
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t w : words) {
        h ^= w;
        h *= 0x100000001b3ull;
    }
    return h;
}

} // namespace

void TIndirectEffectDrawTask::render() {
    s32 i;
    for (i = 0; i < this->entry_count; i++) {
        const IndirectDrawRecord &entry = this->entries[i];
        preburst_object_begin_part(entry.model != NULL ? static_cast<const void *>(entry.model)
                                                       : static_cast<const void *>(this),
                                   indirect_record_key(entry));
        request_indirect_effect(entry.effect_kind);
        set_material_alpha_compare_reference(entry.scene);
        set_depth_buffer_settings_1();
        set_draw_list_mask(3);
        push_matrix();
        post_translate_matrix(&this->entries[i].placement.position.x);
        rotate_matrix_by_node_angles(&this->entries[i].placement.angles.x, 1);
        play_indirect_effect_recipe(entry.effect_kind, 1, 1);
        bind_capture_texture();
        setup_projection_tex_matrix();
        set_texture_list(entry.texlist);
        draw_ginja_object(entry.model);
        pop_matrix();
        reset_indirect_tev(1);
        reset_projection_tex_matrix();
        preburst_object_end();
    }
}
