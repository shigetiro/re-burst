// SPDX-License-Identifier: GPL-3.0-or-later
// The game's windows on any display and at any UI scale (preburst_windows_render): sonarlib lays them out
// (sl_panel_layout_run, docs/rendering.md there), the HUD at the display's rule, still when a menu opens, and the
// in-game menus at a scale of their own, never under the console's, clear of each other and of the HUD. The seam only
// marks what each window of a viewport's root is, in the order the game opened them, and draws it where the layout
// places it:
// - where it rests on the console's frame: target_position and target_size, which an opening or closing window slides
//   or grows toward;
// - a menu's (SL_PANEL_MENU): one the game opens and closes with its sound, against the HUD's, which it shows silently
//   (window_flags 0x20, TWindowBase::request_show): the player's status, the party's, the action palette, the lock-on,
//   the chat's keyboard;
// - shown (SL_PANEL_SHOWN): open (window_flags bit 0) and drawn in the frame before, so a HUD window closing, or open
//   with nothing drawn, holds no place a menu keeps clear of;
// - alone (SL_PANEL_ALONE): a balloon (TWindowFukidasi), which the game places at its speaker's projected head in the
//   scene's frame, and draws as the game's UI at that point of the scene (seam/screen.c, preburst_draw_scene_point).
// Each window's render is marked as its own object's (preburst_object_begin), as the game's walk marks every other
// object's (override/TObject_render_nodes.cpp).
// A window of no size, as TWindowCallBack's, which draws through a callback where the callback places it, as the
// in-game menu's clock at its bottom right, is anchored by where its first draw lands
// (preburst_draw_anchor_by_first_draw), at the scale its place gives.
//
// The in-game menu's backdrop (draw_menu_backdrop_gradients), the strips around the scene the menu moves to its side,
// stretches across the display, and its inner edges stand where the windows beside them are drawn
// (preburst_windows_backdrop): the left column's edge at its console column times the menus' scale
// (sl_panel_layout_menu_scale) from the display's left edge, the bottom strip's top at its distance from the frame's
// bottom times that scale. The moved scene's middle follows the frame the edges leave (preburst_windows_scene_moved).
//
// What the windows' layer draws outside the windows, as a palette button's press flash, which the game places from the
// palette's place on the console's frame, takes the place of the block it lands on (seam/screen.c,
// preburst_windows_layer, sl_panel_layout_place_rect), so it stays on its element on any display.
//
// The rule is the play session's (is_game_scene_phase: the offline game, and online the lobby and its games), where the
// HUD is. In every other phase, the title's, the character maker's and the endings', the windows of a viewport's root,
// as the maker's name keyboard, belong to the screen the phase draws around them, which is centered: they draw as the
// game draws them (render_nodes), centered with it.

#include "preburst_seam.h"
#include "preburst_seam_internal.h"
#include "pso/system/MainPhaseCheck.h"
#include "pso/system/task/TObject.h"
#include "pso/ui/window/TWindowBase.h"
#include "pso/ui/window/TWindowCtrlMain.h"
#include "pso/ui/window/TWindowFukidasi.h"
#include "pso/ui/window/WindowControlState.h"

#include <sonar/render.h>

#include <cstring>

namespace {

// The console's frame, and the game's UI scale.
constexpr uint32_t frame_width = 640, frame_height = 480, game_scale = 100;

// The most windows of one root laid out, and of the windows drawn in a frame remembered; the game opens far fewer. One
// past them draws as the game draws it, centered.
constexpr int most = 128;

// The display the last present placed the game's 2D on (sl_target_layout): its logical columns, the frame's 640 and
// those it adds, and sonar.video.ui_scale; the frame's widening and 100 before one.
struct Display {
    uint32_t columns;
    uint32_t ui;
};

Display display_now() {
    sl_target_layout layout{};
    if (sl_render_get_target_layout(&layout) == SL_OK && layout.ui_scale != 0 && layout.width != 0)
        return {(frame_width * (layout.width + layout.added_columns) + layout.width / 2) / layout.width,
                layout.ui_scale};
    return {static_cast<uint32_t>(static_cast<float>(frame_width) * sl_render_get_widening() + 0.5f), game_scale};
}

bool balloon(const TWindowBase* w) { return w->m_name == TWindowFukidasi::class_name; }

// The windows that drew in a frame of the windows' layer (preburst_windows_frame), this one's and the one before, by
// their object and name, so a window freed and another made at its address is not taken for it.
struct Drew {
    const TWindowBase* window;
    const char* name;
};
Drew drew_before[most], drew_now[most];
int drew_before_count, drew_now_count;
uint64_t drew_frame;

void turn_frame() {
    const uint64_t frame = preburst_windows_frame();
    if (frame == drew_frame)
        return;
    const bool next = frame == drew_frame + 1;
    drew_before_count = next ? drew_now_count : 0;
    if (next)
        std::memcpy(drew_before, drew_now, sizeof *drew_now * static_cast<size_t>(drew_now_count));
    drew_now_count = 0;
    drew_frame = frame;
}

bool drew_before_frame(const TWindowBase* w) {
    for (int i = 0; i < drew_before_count; ++i)
        if (drew_before[i].window == w && drew_before[i].name == w->m_name)
            return true;
    return false;
}

void note_drew(const TWindowBase* w) {
    if (drew_now_count < most)
        drew_now[drew_now_count++] = {w, w->m_name};
}

// What a window is, for the layout: where it rests and its marks.
sl_panel panel_of(const TWindowBase* w) {
    uint32_t flags = 0;
    if ((w->window_flags & 0x20) == 0)
        flags |= SL_PANEL_MENU;
    if ((w->window_flags & 1) != 0 && drew_before_frame(w))
        flags |= SL_PANEL_SHOWN;
    if (balloon(w))
        flags |= SL_PANEL_ALONE;
    return {w->target_position[0], w->target_position[1], w->target_size[0], w->target_size[1], flags};
}

// The menus' scale of the last layout with a menu open, which the backdrop and the moved scene follow.
float menus_scale() { return static_cast<float>(sl_panel_layout_menu_scale(preburst_panel_layout())) / 100.0f; }

} // namespace

extern "C" void preburst_windows_render(void* root_object) {
    TObject* root = static_cast<TObject*>(root_object);
    if (!is_game_scene_phase(&main_phase_state)) {
        root->render_nodes();
        return;
    }
    turn_frame();
    static sl_panel panels[most];
    static sl_panel_place places[most];
    uint32_t count = 0;
    for (TObject* child = root->m_down; child != nullptr && count < most; child = child->m_next)
        if (!(child->m_flags & DISALLOW_RENDER))
            panels[count++] = panel_of(static_cast<TWindowBase*>(child));
    const Display on = display_now();
    sl_panel_layout_desc desc{};
    desc.frame_width = frame_width;
    desc.frame_height = frame_height;
    desc.columns = on.columns;
    desc.ui_scale = on.ui;
    desc.panels = panels;
    desc.panel_count = count;
    const bool laid = sl_panel_layout_run(preburst_panel_layout(), &desc, places) == SL_OK;
    preburst_draw_windows(1);
    uint32_t index = 0;
    for (TObject* child = root->m_down; child != nullptr; child = child->m_next) {
        if (child->m_flags & DISALLOW_RENDER)
            continue;
        const TWindowBase* w = static_cast<TWindowBase*>(child);
        const sl_panel_place* at = laid && index < count ? &places[index] : nullptr;
        if (at == nullptr || (panels[index].flags & SL_PANEL_ALONE) != 0)
            preburst_draw_anchor(0);
        else if (at->width > 0.0f && at->height > 0.0f)
            preburst_draw_anchor_place(at);
        else
            preburst_draw_anchor_by_first_draw(at->ui_scale);
        index++;
        const uint64_t drawn = preburst_screen_drawn();
        preburst_object_begin(child);
        child->render();
        preburst_object_end();
        child->render_nodes();
        if (preburst_screen_drawn() != drawn)
            note_drew(w);
        preburst_draw_anchor(0);
    }
    preburst_draw_windows(0);
}

extern "C" int32_t preburst_windows_menu_joins_hud(void) {
    return !is_game_scene_phase(&main_phase_state) || sl_panel_layout_one_scale(display_now().ui);
}

// The backdrop's strips stretch, a console column x drawn at x times the display's widening, and its rows stay: the
// left edge set to the column that lands at left times the menus' scale, the bottom edge to the row at bottom's
// distance from the frame's bottom times it, for the draw alone. In any other phase than the play session's, whose
// windows are centered, the game's edges.
extern "C" void preburst_windows_backdrop(int32_t viewport_index) {
    WindowControlState* state = get_window_control_state(viewport_index);
    const float left = state->left, bottom = state->bottom;
    if (is_game_scene_phase(&main_phase_state)) {
        const float scale = menus_scale();
        state->left = left * scale / sl_render_get_widening();
        state->bottom = static_cast<float>(frame_height) - (static_cast<float>(frame_height) - bottom) * scale;
    }
    preburst_draw_anchor(PREBURST_ANCHOR_STRETCH);
    draw_menu_backdrop_gradients(viewport_index);
    preburst_draw_anchor(0);
    state->left = left;
    state->bottom = bottom;
}

// The in-game menu moves the scene to its side by its view rectangle's left edge
// (TWindowMainMenu1P::update_backdrop_transition's set_left), which TWindowCtrlMain::update_fade_alphas fades the
// menu's backdrop in by from 0.1: the whole screen's state, a split screen's tiles each stretching already. The game
// centers the scene in the frame its backdrop leaves, left to 640 and 0 to bottom, by its viewport's place, which the
// stretched view widens with the display, its middle at (320 + left / 2) times the widening; the backdrop's edges stand
// at the menus' scale (preburst_windows_backdrop), the left one at left times the scale, so the middle of the frame
// they leave is left times (scale - widening) / 2 columns from there: in clip x over w before the widening, which
// divides it by the widening, left times (scale - widening) / 640. Rows are not widened: (480 - bottom) times
// (scale - 1) / 2 rows up, (480 - bottom) times (scale - 1) / 480.
extern "C" int32_t preburst_windows_scene_moved(float shift[2]) {
    if (!is_game_scene_phase(&main_phase_state))
        return 0;
    const WindowControlState* state = get_window_control_state(0);
    if (!(state->left >= 0.1f))
        return 0;
    const float scale = menus_scale();
    shift[0] = state->left * (scale - sl_render_get_widening()) / static_cast<float>(frame_width);
    shift[1] = (static_cast<float>(frame_height) - state->bottom) * (scale - 1.0f) / static_cast<float>(frame_height);
    return 1;
}
