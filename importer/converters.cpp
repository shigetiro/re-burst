// SPDX-License-Identifier: GPL-3.0-or-later
// The converters, by recipe: each convert row of the rules (rules.cpp) names one, and each lands as a source file of
// its own, which sets its convert here. One waits for a later step: the Ninja objects for step 17, which compiles
// Ninja's models into core models at import. Until then an import fails on its files, naming the converter, unless it
// is told to leave them out (Options::leave_out_unconverted, `--leave-out-unconverted`). The game boots to the title
// and runs the character maker without them: it opens Effect_nt.rel at the boot but draws it only in a battle
// (TEffClitical.cpp:53).
#include "preburst_import.hpp"

#include <cstring>

namespace preburst_import {

namespace {

constexpr char ninja_models[] = "step 17, which compiles Ninja's models into core models at import";

const std::vector<Converter> table = {
    {"rel.njs_object", 1, nullptr, Inputs::file, ninja_models, nullptr},
    {"cpt.player_level_table", 1, convert_player_level_table, Inputs::file, nullptr, nullptr},
    {"text.pr2", 1, convert_text_data, Inputs::text_pair, nullptr, nullptr},
    {"text.pr3", 1, convert_text_table, Inputs::text_pair, nullptr, nullptr},
    {"prs-rel.draw_line_group", 1, convert_draw_line_groups, Inputs::file, nullptr, nullptr},
    {"bml.ninja", 1, convert_bml_ninja, Inputs::file, nullptr, host_bml_ninja},
    {"bml-sector.ninja", 1, convert_bml_sector_ninja, Inputs::file, nullptr, host_bml_sector_ninja},
    {"rel.shape_samples", 1, convert_shape_samples, Inputs::file, nullptr, host_shape_samples},
    {"afs.ninja", 1, convert_afs_ninja, Inputs::file, nullptr, host_afs_ninja},
    {"table.particle_param", 1, convert_particle_table, Inputs::file, nullptr, nullptr},
    {"table.screen_snapshot", 1, convert_screen_snapshot, Inputs::file, nullptr, nullptr},
    // A GSL's member that is a GSL is refused: no host work.
    {"gsl", gsl_recipe_version, convert_gsl, Inputs::file, nullptr, nullptr},
    {"rel.scene", 1, convert_scene, Inputs::file, nullptr, host_scene},
    {"rel.collision", 1, convert_collision, Inputs::file, nullptr, host_collision},
    {"table.texture_animation", 1, convert_texture_animation, Inputs::file, nullptr, host_texture_animation},
    {"table.room_visibility", 1, convert_room_visibility, Inputs::file, nullptr, host_room_visibility},
    {"table.material_info", 1, convert_material_info, Inputs::file, nullptr, host_material_info},
    {"rel.set_data_table", 1, convert_set_data_table, Inputs::file, nullptr, host_set_data_table},
    {"rlc.motion_list", 1, convert_rlc_motions, Inputs::file, nullptr, host_rlc_motions},
    {"cpt.motion_list", 1, convert_cpt_motions, Inputs::file, nullptr, host_cpt_motions},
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
