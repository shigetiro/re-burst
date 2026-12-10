// The whole game in one program: its units with the port's overrides, the seams, its math library and sonarlib's kits,
// linked with every name defined. Run alone, it checks that much and that the game's static constructors run, as they
// will before the port's entry (preburst_link); main calls nothing of the game's and only keeps its entry,
// preburst_game_main, in the program. With a check's name, it runs that check of the game's own functions, which need
// nothing of its boot: byte_order (tests/game_byte_order.cpp, preburst_byte_order), formats (tests/game_formats.cpp,
// preburst_formats), order (tests/game_order.cpp, preburst_order), heap, the game's operator new and delete on the heap
// seam (tests/game_heap.cpp, preburst_heap), card_serial, the card's serial number in the system file on cards the test
// makes in memory (tests/game_card.cpp, preburst_card_serial), item_registry, the item registry filled and emptied by
// the game's own functions (tests/game_items.cpp, preburst_item_registry), adx and adx_disc (tests/game_adx.cpp,
// preburst_adx and preburst_adx_disc), prs and prs_disc (tests/game_prs.cpp, preburst_prs and preburst_prs_disc), and
// ninja_bml_disc, ninja_shapes_disc, ninja_afs_disc, ninja_parts_disc and ninja_objects_disc (tests/game_ninja.cpp,
// preburst_ninja_bml_disc, preburst_ninja_shapes_disc, preburst_ninja_afs_disc, preburst_ninja_parts_disc and
// preburst_ninja_objects_disc), scene_files (tests/game_scene.cpp, preburst_scene_files), set_rows
// (tests/game_sets.cpp, preburst_set_rows), area_scripts (tests/game_quest.cpp, preburst_area_scripts), motion_files
// (tests/game_motions.cpp, preburst_motion_files), item_files and counter_files (tests/game_items.cpp,
// preburst_item_files and preburst_counter_files), table_files (tests/game_tables.cpp, preburst_table_files),
// word_files (tests/game_words.cpp, preburst_word_files), integrity (tests/game_integrity.cpp, preburst_integrity), and
// bind_unbind and bind_reads_nothing (tests/game_models.cpp, preburst_bind_unbind and preburst_bind_reads_nothing),
// which are given the package's path; the checks named _disc, scene_files, set_rows, area_scripts, motion_files,
// item_files, counter_files, table_files and word_files are given the player's disc folder; a scene the test builds,
// scene_fixture (tests/game_scene.cpp, preburst_scene_fixture); the scene's views (tests/game_view.cpp):
// view_clear_stretch, view_scene_before_2d, view_ids_stable, view_split_tiles, view_hor_plus, view_no_empty,
// view_shadow_map, view_capture_rect, view_pass_ids, view_hud_anchors, view_particles_unordered and view_project_sdk
// (preburst_view_*);
// the chunk draws (tests/game_chunk.cpp): chunk_one_call_per_tree, chunk_hidden_node, chunk_nested_draw,
// chunk_ids_stable, chunk_object_owners, chunk_no_cpu_vertices, chunk_shape_blend, chunk_shape_motion,
// chunk_written_values, chunk_material_writes, chunk_swap and chunk_code_tree (preburst_chunk_*);
// the Ginja draws (tests/game_ginja.cpp): ginja_queue_one_call, ginja_texture_matrix4, ginja_post_stages,
// ginja_lists_mask, ginja_ids_stable, ginja_lights_fog, ginja_radar_view, ginja_written_values and ginja_swap
// (preburst_ginja_*); the UV scrolls' values against the bytes the console's own scrolls write (tests/game_chunk.cpp
// and tests/game_ginja.cpp): uv_scroll_offset_chunk, uv_scroll_offset_pair and uv_scroll_offset_ginja
// (preburst_uv_scroll_offset); a texture wave's texels as the console writes them and their write reaching the draws
// (tests/game_ginja.cpp): texture_wave_dirty (preburst_texture_wave_dirty); a shape motion's morph against the
// console's own blend (tests/game_chunk.cpp): shape_motion_morph (preburst_shape_motion_morph); the models' check of
// --check-models (tests/game_ginja.cpp): model_check (preburst_model_check); the lights and the fog the draws on the
// kits take (tests/game_lights.cpp): light_world_space, light_object_owners, light_spot_attn_kept, light_kept,
// light_counted, channel_colors, light_sdk, fog_from_scene, fog_kept and fog_sdk (preburst_*); the video and system
// set-up against the SDK's (tests/game_frame.cpp): frame_sdk and system_init (preburst_*); the game's 3D strips
// (tests/game_strip.cpp): strip_families, strip_two_stages, strip_swap, strip_ids_stable and strip_hash
// (preburst_strip_*); and the draw distance's seam on the game's tests of the screen's edges (tests/game_distance.cpp):
// distance_edges (preburst_distance_edges), and on the models' values a drawing run writes: distance_model_writes
// (preburst_distance_model_writes); and online play's overrides without a server (tests/game_online.cpp):
// online_overrides (preburst_online_overrides).
#include "types.h"

#include <cstdio>
#include <cstring>

// A global array the decomp aligns below 16 bytes keeps the host's 16, which its extern's users store by
// (include/types.h); one the decomp aligns further keeps that.
[[maybe_unused]] static char preburst_aligned_array[0x20] ATTRIBUTE_ALIGN(4);
[[maybe_unused]] static char preburst_wider_array[0x20] ATTRIBUTE_ALIGN(32);
static_assert(__alignof__(preburst_aligned_array) >= 16, "ATTRIBUTE_ALIGN lowers a global array's alignment");
static_assert(__alignof__(preburst_wider_array) == 32, "ATTRIBUTE_ALIGN drops the decomp's alignment");

void preburst_game_main(void);
int preburst_check_byte_order();
int preburst_check_formats();
int preburst_check_order();
int preburst_check_heap();
int preburst_check_card_serial();
int preburst_check_card_character_import();
int preburst_check_adx();
int preburst_check_adx_disc(const char* dir);
int preburst_check_prs();
int preburst_check_prs_disc(const char* dir);
int preburst_check_ninja_bml_disc(const char* dir);
int preburst_check_ninja_shapes_disc(const char* dir);
int preburst_check_ninja_afs_disc(const char* dir);
int preburst_check_ninja_parts_disc(const char* dir);
int preburst_check_ninja_objects_disc(const char* dir);
int preburst_check_scene_files(const char* dir);
int preburst_check_scene_fixture();
int preburst_check_view_clear_stretch();
int preburst_check_view_scene_before_2d();
int preburst_check_view_ids_stable();
int preburst_check_view_split_tiles();
int preburst_check_view_hor_plus();
int preburst_check_view_no_empty();
int preburst_check_view_shadow_map();
int preburst_check_view_capture_rect();
int preburst_check_view_pass_ids();
int preburst_check_view_hud_anchors();
int preburst_check_view_particles_unordered();
int preburst_check_view_project_sdk();
int preburst_check_view_loading_star_bounds();
int preburst_check_chunk_one_call_per_tree();
int preburst_check_chunk_hidden_node();
int preburst_check_chunk_nested_draw();
int preburst_check_chunk_ids_stable();
int preburst_check_chunk_object_owners();
int preburst_check_chunk_no_cpu_vertices();
int preburst_check_chunk_shape_blend();
int preburst_check_chunk_shape_motion();
int preburst_check_shape_motion_morph();
int preburst_check_chunk_written_values();
int preburst_check_uv_scroll_offset_chunk();
int preburst_check_uv_scroll_offset_pair();
int preburst_check_chunk_material_writes();
int preburst_check_chunk_swap();
int preburst_check_chunk_code_tree();
int preburst_check_ginja_queue_one_call();
int preburst_check_ginja_texture_matrix4();
int preburst_check_ginja_post_stages();
int preburst_check_ginja_lists_mask();
int preburst_check_ginja_ids_stable();
int preburst_check_ginja_lights_fog();
int preburst_check_ginja_radar_view();
int preburst_check_ginja_written_values();
int preburst_check_uv_scroll_offset_ginja();
int preburst_check_texture_wave_dirty();
int preburst_check_model_check();
int preburst_check_online_overrides();
int preburst_check_ginja_swap();
int preburst_check_light_world_space();
int preburst_check_light_object_owners();
int preburst_check_light_spot_attn_kept();
int preburst_check_light_kept();
int preburst_check_light_counted();
int preburst_check_channel_colors();
int preburst_check_light_sdk();
int preburst_check_fog_from_scene();
int preburst_check_fog_kept();
int preburst_check_fog_sdk();
int preburst_check_frame_sdk();
int preburst_check_system_init();
int preburst_check_strip_families();
int preburst_check_strip_two_stages();
int preburst_check_strip_swap();
int preburst_check_strip_ids_stable();
int preburst_check_strip_hash();
int preburst_check_distance_edges();
int preburst_check_distance_model_writes();
int preburst_check_distance_near_view();
int preburst_check_set_rows(const char* dir);
int preburst_check_area_scripts(const char* dir);
int preburst_check_motion_files(const char* dir);
int preburst_check_item_files(const char* dir);
int preburst_check_counter_files(const char* dir);
int preburst_check_item_registry();
int preburst_check_table_files(const char* dir);
int preburst_check_word_files(const char* dir);
int preburst_check_integrity(const char* package);
int preburst_check_bind_unbind(const char* package);
int preburst_check_bind_reads_nothing(const char* package);

int main(int argc, char** argv) {
    if (argc < 2) {
        void (*volatile entry)(void) = preburst_game_main;
        return entry != nullptr ? 0 : 1;
    }
    if (std::strcmp(argv[1], "byte_order") == 0)
        return preburst_check_byte_order();
    if (std::strcmp(argv[1], "formats") == 0)
        return preburst_check_formats();
    if (std::strcmp(argv[1], "order") == 0)
        return preburst_check_order();
    if (std::strcmp(argv[1], "heap") == 0)
        return preburst_check_heap();
    if (std::strcmp(argv[1], "card_serial") == 0)
        return preburst_check_card_serial();
    if (std::strcmp(argv[1], "card_character_import") == 0)
        return preburst_check_card_character_import();
    if (std::strcmp(argv[1], "item_registry") == 0)
        return preburst_check_item_registry();
    if (std::strcmp(argv[1], "adx") == 0)
        return preburst_check_adx();
    if (std::strcmp(argv[1], "prs") == 0)
        return preburst_check_prs();
    struct Check {
        const char* name;
        int (*check)();
    };
    static const Check view_checks[] = {
        {"scene_fixture", preburst_check_scene_fixture},
        {"view_clear_stretch", preburst_check_view_clear_stretch},
        {"view_scene_before_2d", preburst_check_view_scene_before_2d},
        {"view_ids_stable", preburst_check_view_ids_stable},
        {"view_split_tiles", preburst_check_view_split_tiles},
        {"view_hor_plus", preburst_check_view_hor_plus},
        {"view_no_empty", preburst_check_view_no_empty},
        {"view_shadow_map", preburst_check_view_shadow_map},
        {"view_capture_rect", preburst_check_view_capture_rect},
        {"view_pass_ids", preburst_check_view_pass_ids},
        {"view_hud_anchors", preburst_check_view_hud_anchors},
        {"view_particles_unordered", preburst_check_view_particles_unordered},
        {"view_project_sdk", preburst_check_view_project_sdk},
        {"view_loading_star_bounds", preburst_check_view_loading_star_bounds},
        {"chunk_one_call_per_tree", preburst_check_chunk_one_call_per_tree},
        {"chunk_hidden_node", preburst_check_chunk_hidden_node},
        {"chunk_nested_draw", preburst_check_chunk_nested_draw},
        {"chunk_ids_stable", preburst_check_chunk_ids_stable},
        {"chunk_object_owners", preburst_check_chunk_object_owners},
        {"chunk_no_cpu_vertices", preburst_check_chunk_no_cpu_vertices},
        {"chunk_shape_blend", preburst_check_chunk_shape_blend},
        {"chunk_shape_motion", preburst_check_chunk_shape_motion},
        {"shape_motion_morph", preburst_check_shape_motion_morph},
        {"chunk_written_values", preburst_check_chunk_written_values},
        {"uv_scroll_offset_chunk", preburst_check_uv_scroll_offset_chunk},
        {"uv_scroll_offset_pair", preburst_check_uv_scroll_offset_pair},
        {"chunk_material_writes", preburst_check_chunk_material_writes},
        {"chunk_swap", preburst_check_chunk_swap},
        {"chunk_code_tree", preburst_check_chunk_code_tree},
        {"ginja_queue_one_call", preburst_check_ginja_queue_one_call},
        {"ginja_texture_matrix4", preburst_check_ginja_texture_matrix4},
        {"ginja_post_stages", preburst_check_ginja_post_stages},
        {"ginja_lists_mask", preburst_check_ginja_lists_mask},
        {"ginja_ids_stable", preburst_check_ginja_ids_stable},
        {"ginja_lights_fog", preburst_check_ginja_lights_fog},
        {"ginja_radar_view", preburst_check_ginja_radar_view},
        {"ginja_written_values", preburst_check_ginja_written_values},
        {"uv_scroll_offset_ginja", preburst_check_uv_scroll_offset_ginja},
        {"texture_wave_dirty", preburst_check_texture_wave_dirty},
        {"model_check", preburst_check_model_check},
        {"ginja_swap", preburst_check_ginja_swap},
        {"light_world_space", preburst_check_light_world_space},
        {"light_object_owners", preburst_check_light_object_owners},
        {"light_spot_attn_kept", preburst_check_light_spot_attn_kept},
        {"light_kept", preburst_check_light_kept},
        {"light_counted", preburst_check_light_counted},
        {"channel_colors", preburst_check_channel_colors},
        {"light_sdk", preburst_check_light_sdk},
        {"fog_from_scene", preburst_check_fog_from_scene},
        {"fog_kept", preburst_check_fog_kept},
        {"fog_sdk", preburst_check_fog_sdk},
        {"frame_sdk", preburst_check_frame_sdk},
        {"system_init", preburst_check_system_init},
        {"strip_families", preburst_check_strip_families},
        {"strip_two_stages", preburst_check_strip_two_stages},
        {"strip_swap", preburst_check_strip_swap},
        {"strip_ids_stable", preburst_check_strip_ids_stable},
        {"strip_hash", preburst_check_strip_hash},
        {"distance_edges", preburst_check_distance_edges},
        {"distance_model_writes", preburst_check_distance_model_writes},
        {"online_overrides", preburst_check_online_overrides},
        {"distance_near_view", preburst_check_distance_near_view},
    };
    for (const Check& view_check : view_checks)
        if (std::strcmp(argv[1], view_check.name) == 0)
            return view_check.check();
    struct DiscCheck {
        const char* name;
        int (*check)(const char* dir);
    };
    static const DiscCheck disc_checks[] = {
        {"adx_disc", preburst_check_adx_disc},
        {"prs_disc", preburst_check_prs_disc},
        {"ninja_bml_disc", preburst_check_ninja_bml_disc},
        {"ninja_shapes_disc", preburst_check_ninja_shapes_disc},
        {"ninja_afs_disc", preburst_check_ninja_afs_disc},
        {"ninja_parts_disc", preburst_check_ninja_parts_disc},
        {"ninja_objects_disc", preburst_check_ninja_objects_disc},
        {"scene_files", preburst_check_scene_files},
        {"set_rows", preburst_check_set_rows},
        {"area_scripts", preburst_check_area_scripts},
        {"motion_files", preburst_check_motion_files},
        {"item_files", preburst_check_item_files},
        {"counter_files", preburst_check_counter_files},
        {"table_files", preburst_check_table_files},
        {"word_files", preburst_check_word_files},
        {"integrity", preburst_check_integrity},
        {"bind_unbind", preburst_check_bind_unbind},
        {"bind_reads_nothing", preburst_check_bind_reads_nothing},
    };
    for (const DiscCheck& disc_check : disc_checks) {
        if (std::strcmp(argv[1], disc_check.name) != 0)
            continue;
        if (argc < 3) {
            std::fprintf(stderr, "preburst_game_test: %s needs the disc's folder\n", argv[1]);
            return 2;
        }
        return disc_check.check(argv[2]);
    }
    std::fprintf(stderr, "preburst_game_test: no check called %s\n", argv[1]);
    return 2;
}
