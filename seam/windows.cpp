// SPDX-License-Identifier: GPL-3.0-or-later
// The game's windows drawn by one rule (preburst_windows_render): every window of a viewport's root, the HUD's and the
// in-game menus' alike, anchored for a display wider or taller than the console's frame by where it rests on that
// frame, together with the windows it touches. The game opens a menu as sibling windows of its viewport's root, none a
// child of another (a window's own children, which it has none of, would draw under its anchor), so the windows whose
// rectangles touch, or stand within a few pixels of each other, are one block, and a menu and its sub-windows move as
// one. A block keeps to where its first window rests (preburst_draw_anchor_block, sonarlib's sl_anchor_of_rect), the
// one the game opened first, as a root keeps its windows in the order they were added (TObject's add_parent): a menu
// opened against the HUD's status, and a sub-menu opened on the menu, join the block where it is, and no window moves
// as they open, however far they reach. A block in a corner keeps to the display's corner and grows with
// sonar.video.ui_scale; one across the middle centers. While the in-game menu's backdrop is up no window grows past the
// console's size: above 100 the blocks keep to their column's edge in the middle row; at or below 100 nothing changes,
// so no window moves as the menu opens.
//
// What the windows' layer draws outside the windows, as a palette button's press flash, which the game places from the
// palette's place on the console's frame, takes the anchor of the block it lands on (seam/screen.c,
// preburst_windows_layer), so it stays on its element on any display.
//
// The rule is the play session's (is_game_scene_phase: the offline game, and online the lobby and its games), where the
// HUD is. In every other phase, the title's, the character maker's and the endings', the windows of a viewport's root,
// as the maker's name keyboard, belong to the screen the phase draws around them, which is centered: they draw as the
// game draws them (render_nodes), centered with it.
//
// Two kinds of window join no block: a balloon (TWindowFukidasi), which the game places at its speaker's projected
// head, keeps the frame's middle, as it belongs to the scene's; and a window of no size, as TWindowCallBack's, which
// draws through a callback where the callback places it, as the in-game menu's clock at its bottom right, is anchored
// by where its first draw lands (preburst_draw_anchor_by_first_draw).
#include "preburst_seam.h"

#include "pso/system/MainPhaseCheck.h"
#include "pso/system/task/TObject.h"
#include "pso/ui/window/TWindowBase.h"
#include "pso/ui/window/TWindowFukidasi.h"
#include "pso/ui/window/WindowControlState.h"

namespace {

// The console's frame, and how far apart two windows may stand and still be one block: the game's windows of one block
// sit a few pixels apart, 3 between the item pack's list and its help and 9 between the party's rows
// (TWindowCtrl::update_party_status_rows), and its separate blocks tens of pixels apart.
constexpr float frame_width = 640.0f, frame_height = 480.0f, gap = 10.0f;

// The most windows one root's blocks are found among; the windows past them, of which the game opens far fewer, each
// take the anchor of their own rectangle, or the rule of a window that joins no block.
constexpr int most = 64;

struct Box {
    float x0, y0, x1, y1;
};

float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

bool balloon(const TWindowBase* w) { return w->m_name == TWindowFukidasi::class_name; }

// Where a window rests (target_position and target_size, which an opening or closing window slides or grows toward),
// within the frame; 0 for a window that joins no block.
int rest(const TWindowBase* w, Box* box) {
    if (balloon(w) || !(w->target_size[0] > 0.0f) || !(w->target_size[1] > 0.0f))
        return 0;
    box->x0 = clamp(w->target_position[0], 0.0f, frame_width);
    box->y0 = clamp(w->target_position[1], 0.0f, frame_height);
    box->x1 = clamp(w->target_position[0] + w->target_size[0], 0.0f, frame_width);
    box->y1 = clamp(w->target_position[1] + w->target_size[1], 0.0f, frame_height);
    return 1;
}

bool touch(const Box& a, const Box& b) {
    return a.x0 <= b.x1 + gap && b.x0 <= a.x1 + gap && a.y0 <= b.y1 + gap && b.y0 <= a.y1 + gap;
}

int find(int* group, int i) {
    while (group[i] != i)
        i = group[i] = group[group[i]];
    return i;
}

} // namespace

extern "C" void preburst_windows_render(void* root_object, int32_t held) {
    TObject* root = static_cast<TObject*>(root_object);
    if (!is_game_scene_phase(&main_phase_state)) {
        root->render_nodes();
        return;
    }
    // The windows drawn, as TObject::render_nodes draws them, and the blocks among them.
    Box boxes[most];
    int group[most];
    int placed[most];
    int count = 0;
    for (TObject* child = root->m_down; child != nullptr && count < most; child = child->m_next) {
        if (child->m_flags & DISALLOW_RENDER)
            continue;
        placed[count] = rest(static_cast<TWindowBase*>(child), &boxes[count]);
        group[count] = count;
        for (int other = 0; placed[count] && other < count; ++other)
            if (placed[other] && touch(boxes[count], boxes[other]))
                group[find(group, other)] = find(group, count);
        count++;
    }
    // Each block's first window, the one the game opened first, and where it rests; then each block's union, held at
    // its root.
    Box own[most];
    int first[most];
    for (int i = 0; i < count; ++i) {
        own[i] = placed[i] ? boxes[i] : Box{};
        first[i] = -1;
    }
    for (int i = 0; i < count; ++i)
        if (placed[i] && first[find(group, i)] < 0)
            first[find(group, i)] = i;
    for (int i = 0; i < count; ++i) {
        if (!placed[i])
            continue;
        Box& block = boxes[find(group, i)];
        if (&block != &boxes[i]) {
            block.x0 = block.x0 < boxes[i].x0 ? block.x0 : boxes[i].x0;
            block.y0 = block.y0 < boxes[i].y0 ? block.y0 : boxes[i].y0;
            block.x1 = block.x1 > boxes[i].x1 ? block.x1 : boxes[i].x1;
            block.y1 = block.y1 > boxes[i].y1 ? block.y1 : boxes[i].y1;
        }
    }
    preburst_draw_anchor_hold(held);
    preburst_draw_windows(1);
    int index = 0;
    for (TObject* child = root->m_down; child != nullptr; child = child->m_next) {
        if (child->m_flags & DISALLOW_RENDER)
            continue;
        const TWindowBase* w = static_cast<TWindowBase*>(child);
        Box alone{};
        if (index < most ? placed[index] != 0 : rest(w, &alone) != 0) {
            const Box& block = index < most ? boxes[find(group, index)] : alone;
            const Box& by = index < most ? own[first[find(group, index)]] : alone;
            const float position[2] = {block.x0, block.y0};
            const float size[2] = {block.x1 - block.x0, block.y1 - block.y0};
            const float by_position[2] = {by.x0, by.y0};
            const float by_size[2] = {by.x1 - by.x0, by.y1 - by.y0};
            preburst_draw_anchor_block(position, size, by_position, by_size);
        } else if (balloon(w)) {
            preburst_draw_anchor(0);
        } else {
            preburst_draw_anchor_by_first_draw();
        }
        index++;
        child->render();
        child->render_nodes();
        preburst_draw_anchor(0);
    }
    preburst_draw_windows(0);
    preburst_draw_anchor_hold(0);
}

// The in-game menu moves the scene to its side by its view rectangle's left edge
// (TWindowMainMenu1P::update_backdrop_transition's set_left), which TWindowCtrlMain::update_fade_alphas fades the
// menu's backdrop in by from 0.1: the whole screen's state, a split screen's tiles each stretching already.
extern "C" int32_t preburst_windows_scene_moved(void) {
    return is_game_scene_phase(&main_phase_state) && get_window_control_state(0)->left >= 0.1f;
}
