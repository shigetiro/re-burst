// SPDX-License-Identifier: GPL-3.0-or-later
// The converters, by recipe: each convert row of the rules (rules.cpp) names one. Those that read the game's
// structures through their pointers wait for sonarlib's schema walker; each lands as a source file of its own, which
// sets its convert here. Until then an import fails on their files, naming the converter, unless it is told to leave
// them out (Options::leave_out_unconverted, `--leave-out-unconverted`).
#include "osp_import.hpp"

#include <cstring>

namespace osp_import {

namespace {

constexpr char walker[] = "sonarlib's schema walker";

const std::vector<Converter> table = {
    {"rel.njs_object", 1, nullptr, Inputs::file, walker},
    {"cpt.player_level_table", 1, nullptr, Inputs::file, walker},
    {"text.pr2", 1, nullptr, Inputs::text_pair, walker},
    {"text.pr3", 1, nullptr, Inputs::text_pair, walker},
    {"prs-rel.draw_line_group", 1, nullptr, Inputs::file, walker},
    {"bml.motion", 1, nullptr, Inputs::file, walker},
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
