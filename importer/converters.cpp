// SPDX-License-Identifier: GPL-3.0-or-later
// The converters, by recipe: each convert row of the rules (rules.cpp) names one, and each lands as a source file of
// its own, which sets its convert here. A converter may wait for a later step, with no convert and what it waits for
// named; an import then fails on its files, naming the converter, unless it is told to leave them out
// (Options::leave_out_unconverted, `--leave-out-unconverted`). None waits now: rel.njs_object lays out its trees for
// the host, and step 17b adds the compile of the models it lays out.
#include "preburst_import.hpp"

#include <cstring>

namespace preburst_import {

namespace {

const std::vector<Converter> table = {
    {"rel.njs_object", 1, convert_njs_object, Inputs::file, nullptr, host_njs_object},
    {"ninja.chunks", 1, convert_ninja_file, Inputs::file, nullptr, host_ninja_file},
    {"cpt.player_level_table", 1, convert_player_level_table, Inputs::file, nullptr, nullptr},
    {"cpt.chat_sensor_table", 1, convert_chat_sensor, Inputs::file, nullptr, host_chat_sensor},
    {"cpt.word_select_jp", 1, convert_word_select_jp, Inputs::file, nullptr, nullptr},
    {"cpt.word_select_us", 1, convert_word_select_us, Inputs::file, nullptr, nullptr},
    {"cpt.word_select_defr", 1, convert_word_select_defr, Inputs::file, nullptr, nullptr},
    {"cpt.word_select_es", 1, convert_word_select_es, Inputs::file, nullptr, nullptr},
    {"text.pr2", 1, convert_text_data, Inputs::text_pair, nullptr, nullptr},
    {"text.pr3", 1, convert_text_table, Inputs::text_pair, nullptr, nullptr},
    {"prs-rel.draw_line_group", 1, convert_draw_line_groups, Inputs::file, nullptr, nullptr},
    {"bml.ninja", 1, convert_bml_ninja, Inputs::file, nullptr, host_bml_ninja},
    {"bml-sector.ninja", 1, convert_bml_sector_ninja, Inputs::file, nullptr, host_bml_sector_ninja},
    {"bml-packed.ninja", 1, convert_bml_packed_ninja, Inputs::file, nullptr, host_bml_packed_ninja},
    {"bml-dolphin.ninja", 1, convert_bml_dolphin_ninja, Inputs::file, nullptr, host_bml_dolphin_ninja},
    {"rel.shape_samples", 1, convert_shape_samples, Inputs::file, nullptr, host_shape_samples},
    {"afs.ninja", 1, convert_afs_ninja, Inputs::file, nullptr, host_afs_ninja},
    {"afs-prs.ninja", 1, convert_afs_prs_ninja, Inputs::file, nullptr, host_afs_prs_ninja},
    {"table.particle_param", 1, convert_particle_table, Inputs::file, nullptr, nullptr},
    {"table.screen_snapshot", 1, convert_screen_snapshot, Inputs::file, nullptr, nullptr},
    {"table.fog_entry", 1, convert_fog_entries, Inputs::file, nullptr, host_fog_entries},
    {"table.indirect_source", 1, convert_indirect_sources, Inputs::file, nullptr, host_indirect_sources},
    // A GSL's member that is a GSL is refused: no host work.
    {"gsl", gsl_recipe_version, convert_gsl, Inputs::file, nullptr, nullptr},
    {"rel.scene", 1, convert_scene, Inputs::file, nullptr, host_scene},
    {"rel.collision", 1, convert_collision, Inputs::file, nullptr, host_collision},
    {"table.texture_animation", 1, convert_texture_animation, Inputs::file, nullptr, host_texture_animation},
    {"table.room_visibility", 1, convert_room_visibility, Inputs::file, nullptr, host_room_visibility},
    {"table.material_info", 1, convert_material_info, Inputs::file, nullptr, host_material_info},
    {"rel.set_data_table", 1, convert_set_data_table, Inputs::file, nullptr, host_set_data_table},
    {"rel.camera_bank", 1, convert_camera_bank, Inputs::file, nullptr, host_camera_bank},
    {"rel.radar", 1, convert_radar, Inputs::file, nullptr, host_radar},
    {"rel.texture_wave", 1, convert_texture_wave, Inputs::file, nullptr, host_texture_wave},
    {"rel.credit_lines", 1, convert_credit_lines, Inputs::file, nullptr, host_credit_lines},
    {"rlc.motion_list", 1, convert_rlc_motions, Inputs::file, nullptr, host_rlc_motions},
    {"cpt.motion_list", 1, convert_cpt_motions, Inputs::file, nullptr, host_cpt_motions},
    {"rel.motion_list", 1, convert_rel_motions, Inputs::file, nullptr, host_motion_list},
    {"prs-rel.item_pmt", 1, convert_item_pmt, Inputs::file, nullptr, host_item_pmt},
    {"prs-rel.mag_edit", 1, convert_mag_edit, Inputs::file, nullptr, host_mag_edit},
    {"rel.item_drop", 1, convert_item_drop, Inputs::file, nullptr, host_item_drop},
    {"rel.item_rare_drop", 1, convert_item_rare_drop, Inputs::file, nullptr, host_item_rare_drop},
    {"rel.weapon_random", 1, convert_weapon_random, Inputs::file, nullptr, host_weapon_random},
    {"rel.armor_random", 1, convert_armor_random, Inputs::file, nullptr, host_armor_random},
    {"rel.tool_random", 1, convert_tool_random, Inputs::file, nullptr, host_tool_random},
    {"rel.judge_item", 1, convert_judge_item, Inputs::file, nullptr, host_judge_item},
    {"rel.text_shop", 1, convert_text_shop, Inputs::file, nullptr, host_text_shop},
};

} // namespace

const std::vector<Converter>& converters() { return table; }

const Converter* find_converter(const char* recipe) {
    if (recipe == nullptr)
        return nullptr;
    for (const Converter& converter : table) {
        if (std::strcmp(converter.recipe, recipe) == 0)
            return &converter;
    }
    return nullptr;
}

} // namespace preburst_import
