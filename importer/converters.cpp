// SPDX-License-Identifier: GPL-3.0-or-later
// The converters, by recipe: each convert row of the rules (rules.cpp) names one, and each lands as a source file of
// its own, which sets its convert here. Two wait for later steps: the BML archive's motions for step 16, which
// converts the disc's BMLs and motions, and the Ninja objects for step 17, which compiles Ninja's models into core
// models at import. Until then an import fails on their files, naming the converter, unless it is told to leave them
// out (Options::leave_out_unconverted, `--leave-out-unconverted`). The game boots to the title without either: it
// opens Effect_nt.rel at the boot but draws it only in a battle (TEffClitical.cpp:53), and reads CharaMakingMot.bml
// only once the player picks a character (TAdChrSelPlayerGC.cpp:31, CreationMenuScene.cpp:53).
#include "osp_import.hpp"

#include <cstring>

namespace osp_import {

namespace {

constexpr char ninja_models[] = "step 17, which compiles Ninja's models into core models at import";
constexpr char ninja_motions[] = "step 16, which converts the disc's BMLs and motions";

const std::vector<Converter> table = {
    {"rel.njs_object", 1, nullptr, Inputs::file, ninja_models},
    {"cpt.player_level_table", 1, convert_player_level_table, Inputs::file, nullptr},
    {"text.pr2", 1, convert_text_data, Inputs::text_pair, nullptr},
    {"text.pr3", 1, convert_text_table, Inputs::text_pair, nullptr},
    {"prs-rel.draw_line_group", 1, convert_draw_line_groups, Inputs::file, nullptr},
    {"bml.motion", 1, nullptr, Inputs::file, ninja_motions},
    {"table.particle_param", 1, convert_particle_table, Inputs::file, nullptr},
    {"table.screen_snapshot", 1, convert_screen_snapshot, Inputs::file, nullptr},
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

} // namespace osp_import
