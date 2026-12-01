// SPDX-License-Identifier: GPL-3.0-or-later
// The game's draw state, for the draw distance's runs (preburst_seam.h, The game's draw state): the globals its draws
// set for the next draw and keep from one object to the next, kept as an object's drawing run begins and put back
// before the game's run of it (seam/distance.cpp). It reads the game's types, so it links only with the game, as
// seam/player.cpp does. The game's thread.
#include "preburst_seam.h"

#include "types.h"
#include "pso/render/MaterialAlphaCompare.h"
#include "pso/render/RenderSbssGlobals.h"
#include "pso/render/model_render_state.h"
#include "pso/render/render_util.h"

#include <sonar/dev/state.h>
#include <sonar/result.h>

#include <cstddef>
#include <cstring>

namespace {

// Globals copied each with its own size, so that a keep or a put-back is a few moves.
template <auto&... global>
struct Globals {
    static constexpr size_t size = (sizeof global + ...);
    static void keep(unsigned char* to) { ((std::memcpy(to, &global, sizeof global), to += sizeof global), ...); }
    static void put_back(const unsigned char* from) {
        ((std::memcpy(&global, from, sizeof global), from += sizeof global), ...);
    }
    static void hash(sl_state_hasher* hasher) { (sl_state_hash_bytes(hasher, &global, sizeof global), ...); }
};

// What the Ginja and chunk model draws read as they draw: the render flags, polygon masks and material colour, and the
// copies a render keeps of them while it draws with its own (pso/render/model_render_state.h, and render_util.h's for
// its constant-colour draws), the alpha compare reference (MaterialAlphaCompare.h) and the unlit flag
// (RenderSbssGlobals.h). Each is set by a store alone, for the draws after it. State whose setters write GX's too, as
// the depth and alpha settings do (render_util.h's depth_buffer_settings), is left as the drawing set it, with GX's.
using DrawState =
    Globals<model_render_flags, chunk_polygon_flags_and_mask, chunk_polygon_flags_or_mask, model_material_color,
            saved_model_draw_color, saved_model_render_flags, saved_chunk_polygon_flags_and_mask,
            saved_chunk_polygon_flags_or_mask, color_draw_saved_render_flags, color_draw_saved_and_mask,
            color_draw_saved_or_mask, color_draw_saved_color, material_alpha_compare_reference, ginja_draw_flags>;

unsigned char kept[DrawState::size]; // the draw state as the open drawing run began

void hash_draw_state(void*, sl_state_hasher* hasher) { DrawState::hash(hasher); }

} // namespace

extern "C" void preburst_draw_state_keep(void) { DrawState::keep(kept); }

extern "C" void preburst_draw_state_put_back(void) { DrawState::put_back(kept); }

extern "C" int preburst_draw_state_state_add(void) {
    const sl_state_desc desc = {"preburst_draw_state", nullptr, 0, hash_draw_state, nullptr};
    return sl_state_add(&desc) == SL_OK;
}
