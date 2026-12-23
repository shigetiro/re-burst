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

#include "online_split.h"
#include "preburst_seam.h"
#include "preburst_seam_internal.h"
#include "pso/camera/TCameraCtrl.h"
#include "pso/object/base/TObjAction.h"
#include "pso/system/MainPhaseCheck.h"
#include "pso/system/task/TMainTask.h"
#include "pso/system/task/TObject.h"
#include "pso/ui/TTitleMenu.h"
#include "pso/ui/frontend/TAdSelectCurGC.h"
#include "pso/ui/frontend/TTitle.h"
#include "pso/ui/window/TWindowActionPalette.h"
#include "pso/ui/window/TWindowAddition.h"
#include "pso/ui/window/TWindowBase.h"
#include "pso/ui/window/TWindowCtrlMain.h"
#include "pso/ui/window/TWindowFukidasi.h"
#include "pso/ui/window/TWindowItemCursor.h"
#include "pso/ui/window/TWindowItemString.h"
#include "pso/ui/window/TWindowLockOn.h"
#include "pso/ui/window/TWindowMenu.h"
#include "pso/ui/window/TWindowMenuIconLine.h"
#include "pso/ui/window/TWindowMenuInfomation.h"
#include "pso/ui/window/TWindowMenuMainMenu.h"
#include "pso/ui/window/TWindowSubCustomSelect.h"
#include "pso/ui/window/TWindowSubStatusDisp.h"
#include "pso/ui/window/WindowDrawContext.h"

#include <sonar/render.h>

#include <atomic>
#include <cstring>

extern TTitle* title_instance;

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

// Windows that draw a WindowHeading tab above target_position[1] (heading_title_offset[1] == -13.0f).
bool has_heading(const TWindowBase* w) {
    if ((w->window_flags & 0x40) != 0)
        return true;
    if (w->m_name == nullptr)
        return false;
    return std::strcmp(w->m_name, "TWindowSubCustomEquip") == 0 ||
           std::strcmp(w->m_name, "TWindowSubCustomSelect") == 0 ||
           std::strcmp(w->m_name, "TWindowMenuIconLine") == 0 || std::strcmp(w->m_name, "TWindowMenuInfomation") == 0 ||
           std::strcmp(w->m_name, "TWindowInputNumber") == 0 || std::strcmp(w->m_name, "TWindowShortCut") == 0 ||
           std::strcmp(w->m_name, "TWindowSubAreaMapDisp") == 0 ||
           std::strcmp(w->m_name, "TWindowSubQuestBoardSelect") == 0;
}

// The windows that drew in a frame of the windows' layer (preburst_windows_frame), this one's and the one before,
// tracked independently per split-screen viewport (0..3), by their object and name, so a window freed and another made
// at its address is not taken for it.
constexpr int max_viewports = 4;
struct Drew {
    const TWindowBase* window;
    const char* name;
    float scale_x;
    float scale_y;
};
struct ViewportDrew {
    Drew before[most];
    Drew now[most];
    int before_count;
    int now_count;
    uint64_t frame;
};
ViewportDrew vp_drew[max_viewports];

void turn_frame(int slot) {
    ViewportDrew& d = vp_drew[slot];
    const uint64_t frame = preburst_windows_frame();
    if (frame == d.frame)
        return;
    const bool next = frame == d.frame + 1;
    d.before_count = next ? d.now_count : 0;
    if (next)
        std::memcpy(d.before, d.now, sizeof *d.now * static_cast<size_t>(d.now_count));
    d.now_count = 0;
    d.frame = frame;
}

const Drew* find_drew_before(int slot, const TWindowBase* w) {
    const ViewportDrew& d = vp_drew[slot];
    for (int i = 0; i < d.before_count; ++i)
        if (d.before[i].window == w && d.before[i].name == w->m_name)
            return &d.before[i];
    return nullptr;
}

void note_drew(int slot, const TWindowBase* w, float sx, float sy) {
    ViewportDrew& d = vp_drew[slot];
    if (d.now_count < most)
        d.now[d.now_count++] = {w, w->m_name, sx, sy};
}

bool is_addition_window(const char* name) {
    if (name == nullptr)
        return false;
    return std::strcmp(name, "TWindowAddition") == 0 || std::strcmp(name, "TWindowMenu") == 0 ||
           std::strcmp(name, "TWindowMenuIconLine") == 0 || std::strcmp(name, "TWindowMenuInfomation") == 0 ||
           std::strcmp(name, "TWindowMessage") == 0 || std::strcmp(name, "TWindowMessageInfomation") == 0 ||
           std::strcmp(name, "TWindowMessageLog") == 0 || std::strcmp(name, "TWindowMessagePage") == 0 ||
           std::strcmp(name, "TWindowMessageQuest") == 0 || std::strcmp(name, "TWindowMessageScroll") == 0 ||
           std::strcmp(name, "TWindowShop") == 0 || std::strcmp(name, "TWindowSubCustomSelect") == 0 ||
           std::strcmp(name, "TWindowSubComCardList") == 0 || std::strcmp(name, "TWindowSubEquipKind") == 0 ||
           std::strcmp(name, "TWindowSubEquipList") == 0 || std::strcmp(name, "TWindowSubItemList") == 0 ||
           std::strcmp(name, "TWindowSubShortCutList") == 0 || std::strcmp(name, "TWindowCheckBox") == 0 ||
           std::strcmp(name, "TWindowChoiceSetting") == 0;
}

void window_draw_scale(const TWindowBase* w, const Drew* prev, float& sx, float& sy) {
    if (prev != nullptr && prev->scale_x > 0.05f && prev->scale_y > 0.05f) {
        sx = prev->scale_x;
        sy = prev->scale_y;
        return;
    }
    sx = 1.0f;
    sy = 1.0f;
    if (w->m_name == nullptr)
        return;
    if (w->m_name == TWindowActionPalette::class_name || std::strcmp(w->m_name, "TWindowActionPalette") == 0) {
        const auto* p = static_cast<const TWindowActionPalette*>(w);
        if (p->scale.x > 0.05f && p->scale.y > 0.05f) {
            sx = p->scale.x;
            sy = p->scale.y;
        }
    } else if (w->m_name == TWindowLockOn::class_name || std::strcmp(w->m_name, "TWindowLockOn") == 0) {
        const auto* p = static_cast<const TWindowLockOn*>(w);
        if (p->scale > 0.05f) {
            sx = p->scale;
            sy = p->scale;
        }
    } else if (w->m_name == TWindowSubStatusDisp::class_name || std::strcmp(w->m_name, "TWindowSubStatusDisp") == 0) {
        const auto* p = static_cast<const TWindowSubStatusDisp*>(w);
        if (p->scale_x > 0.05f && p->scale_y > 0.05f) {
            sx = p->scale_x;
            sy = p->scale_y;
        }
    } else if (is_addition_window(w->m_name)) {
        const auto* p = static_cast<const TWindowAddition*>(w);
        if (p->content_scale[0] > 0.05f && p->content_scale[1] > 0.05f) {
            sx = p->content_scale[0];
            sy = p->content_scale[1];
        }
    }
}

// What a window is, for the layout: where it rests (in tile-local logical coordinates when split-screen is active,
// accounting for its draw scale in WindowDrawContext::init_layout) and its marks.
sl_panel panel_of(const TWindowBase* w, int slot, bool split, int views, int cam, float& out_sx, float& out_sy) {
    const Drew* prev = find_drew_before(slot, w);
    uint32_t flags = 0;
    if ((w->window_flags & 0x20) == 0)
        flags |= SL_PANEL_MENU;
    if ((w->window_flags & 1) != 0 && prev != nullptr)
        flags |= SL_PANEL_SHOWN;
    if (balloon(w))
        flags |= SL_PANEL_ALONE;
    float x = w->target_position[0];
    float y = w->target_position[1];
    float width = w->target_size[0];
    float height = w->target_size[1];
    window_draw_scale(w, prev, out_sx, out_sy);
    if (width > 0.0f && height > 0.0f && (out_sx != 1.0f || out_sy != 1.0f)) {
        if ((w->window_flags & 0x4000) != 0) {
            x += 0.5f * width * (1.0f - out_sx);
            y += 0.5f * height * (1.0f - out_sy);
        }
        width *= out_sx;
        height *= out_sy;
    }
    if (split) {
        if ((w->window_flags & 0x1000) == 0) {
            const NJS_POINT2* const off = WindowDrawContext::get_viewport_offset(cam);
            x += off->x;
            y += off->y;
        } else if (views == 2) {
            y -= cam == 0 ? 106.0f : 116.0f;
        } else {
            x *= 0.5f;
            y *= 0.5f;
            width *= 0.5f;
            height *= 0.5f;
        }
        // Account for the 13 px WindowHeading title tab drawn above target_position[1] (plus 1 px frame border) so
        // sl_panel_layout_run never clips a scaled menu's title tab against the top edge of a 240 px split tile.
        if ((flags & SL_PANEL_MENU) != 0 && height > 0.0f && has_heading(w)) {
            const float heading_overhang = (((w->window_flags & 0x1000) != 0 && views > 2) ? 7.0f : 14.0f) * out_sy;
            y -= heading_overhang;
            height += heading_overhang;
        }
    }
    return {x, y, width, height, flags};
}

// The menus' scale of the last layout with a menu open for a viewport, which the backdrop and the moved scene follow.
float menus_scale(int32_t viewport_index) {
    return static_cast<float>(sl_panel_layout_menu_scale(preburst_panel_layout_for(viewport_index))) / 100.0f;
}

std::atomic<uint32_t> g_cursor_menu_mask{0};
std::atomic<uint32_t> g_standalone_menu_mask{0};
std::atomic<int32_t> g_port_views[max_viewports] = {{0}, {0}, {0}, {0}};

bool is_plain_message_window(const TWindowBase* w) {
    if (w->m_name == nullptr)
        return false;
    return std::strcmp(w->m_name, "TWindowMessage") == 0 || std::strcmp(w->m_name, "TWindowMessageInfomation") == 0 ||
           std::strcmp(w->m_name, "TWindowMessagePage") == 0 || std::strcmp(w->m_name, "TWindowMessageQuest") == 0 ||
           std::strcmp(w->m_name, "TWindowMessageScroll") == 0;
}

bool is_icon_line_class(const char* name);

bool is_main_menu_root_window(const TWindowBase* w) {
    if (w->m_name == nullptr)
        return false;
    return is_icon_line_class(w->m_name) || std::strncmp(w->m_name, "TWindowMainMenu", 15) == 0;
}

bool is_interactive_menu_window(const TWindowBase* w) {
    if ((w->window_flags & 1) == 0 || w->closing_tick != 0)
        return false;
    if ((w->window_flags & 0x20) != 0 || balloon(w))
        return false;
    if (!(w->target_size[0] > 0.0f && w->target_size[1] > 0.0f))
        return false;
    return !is_plain_message_window(w);
}

int32_t port_to_slot(int32_t port) {
    if (port < 0 || port >= max_viewports)
        return 0;
    const int32_t slot = g_port_views[port].load(std::memory_order_acquire);
    return (slot >= 0 && slot < max_viewports) ? slot : 0;
}

struct HoverPoint {
    float lx;
    float ly;
    Display on;
    float fx;
    float fy;
};

// Maps window coords (mx, my) inside (win_w, win_h) to display logical coords (lx, ly) inside (cols, 480),
// matching sonarlib's letterbox/pillarbox placement (src/core/runtime/swapchain_target.cpp).
bool window_to_logical(float mx, float my, float win_w, float win_h, const Display& on, float& out_lx, float& out_ly) {
    if (win_w <= 0.0f || win_h <= 0.0f)
        return false;
    const float cols = static_cast<float>(on.columns > 0 ? on.columns : frame_width);
    const float fh = static_cast<float>(frame_height);
    const float wide = win_w * fh;
    const float tall = win_h * cols;
    float box_w = win_w;
    float box_h = win_h;
    if (wide > tall)
        box_w = tall / fh;
    else if (tall > wide)
        box_h = wide / cols;
    if (box_w <= 0.0f || box_h <= 0.0f)
        return false;
    const float box_x = (win_w - box_w) * 0.5f;
    const float box_y = (win_h - box_h) * 0.5f;
    if (mx < box_x || mx > box_x + box_w || my < box_y || my > box_y + box_h)
        return false;
    out_lx = ((mx - box_x) / box_w) * cols;
    out_ly = ((my - box_y) / box_h) * fh;
    return true;
}

bool take_hover_point(HoverPoint& out) {
    float mx = 0.0f, my = 0.0f;
    if (preburst_mouse_take_hover_move(&mx, &my) == 0)
        return false;
    float win_w = 1280.0f, win_h = 960.0f;
    preburst_mouse_window_size(&win_w, &win_h);
    const Display on = display_now();
    float lx = 0.0f, ly = 0.0f;
    if (!window_to_logical(mx, my, win_w, win_h, on, lx, ly))
        return false;
    const float cols = static_cast<float>(on.columns > 0 ? on.columns : frame_width);
    out.lx = lx;
    out.ly = ly;
    out.on = on;
    out.fx = lx - (cols - static_cast<float>(frame_width)) * 0.5f;
    out.fy = ly;
    return true;
}

// Inverse of sonarlib's Place transform (src/core/render/place.hpp) from display logical coords to 640x480 coords.
void unplace_hover_point(const HoverPoint& hp, const sl_panel_place* at, float& out_cx, float& out_cy) {
    if (at == nullptr) {
        out_cx = hp.fx;
        out_cy = hp.fy;
        return;
    }
    const float cols = static_cast<float>(hp.on.columns > 0 ? hp.on.columns : frame_width);
    const uint32_t anchor = at->anchor;
    const uint32_t col = anchor & 0xFu;
    if (col == SL_ANCHOR_STRETCH) {
        out_cx = (hp.lx / cols) * static_cast<float>(frame_width);
        out_cy = hp.ly;
        return;
    }
    const bool corner = (col == SL_ANCHOR_LEFT || col == SL_ANCHOR_RIGHT) &&
                        (anchor & (SL_ANCHOR_TOP | SL_ANCHOR_BOTTOM)) != 0;
    const uint32_t default_scale = corner ? hp.on.ui : (hp.on.ui < game_scale ? hp.on.ui : game_scale);
    const uint32_t pct = (at->ui_scale >= 50u && at->ui_scale <= 150u) ? at->ui_scale : default_scale;
    float held_x2 = cols;
    float pivot_x2 = static_cast<float>(frame_width);
    if (col == SL_ANCHOR_LEFT) {
        held_x2 = 0.0f;
        pivot_x2 = 0.0f;
    } else if (col == SL_ANCHOR_RIGHT) {
        held_x2 = 2.0f * cols;
        pivot_x2 = 2.0f * static_cast<float>(frame_width);
    }
    float held_y2 = static_cast<float>(frame_height);
    float pivot_y2 = static_cast<float>(frame_height);
    if ((anchor & SL_ANCHOR_TOP) != 0) {
        held_y2 = 0.0f;
        pivot_y2 = 0.0f;
    } else if ((anchor & SL_ANCHOR_BOTTOM) != 0) {
        held_y2 = 2.0f * static_cast<float>(frame_height);
        pivot_y2 = 2.0f * static_cast<float>(frame_height);
    }
    held_x2 += 2.0f * static_cast<float>(at->offset_x);
    held_y2 += 2.0f * static_cast<float>(at->offset_y);
    const float fpct = static_cast<float>(pct > 0u ? pct : game_scale);
    out_cx = ((200.0f * hp.lx - held_x2 * 100.0f) / fpct + pivot_x2) * 0.5f;
    out_cy = ((200.0f * hp.ly - held_y2 * 100.0f) / fpct + pivot_y2) * 0.5f;
}

bool is_icon_line_class(const char* name) {
    if (name == nullptr)
        return false;
    return std::strcmp(name, "TWindowMenuIconLine") == 0 || std::strcmp(name, "TWindowSubItemList") == 0 ||
           std::strcmp(name, "TWindowShop") == 0 || std::strcmp(name, "TWindowSubEquipList") == 0 ||
           std::strcmp(name, "TWindowSubEquipKind") == 0 || std::strcmp(name, "TWindowSubShortCutList") == 0 ||
           std::strcmp(name, "TWindowCheckBox") == 0;
}

bool is_text_menu_class(const char* name) {
    if (name == nullptr)
        return false;
    return std::strcmp(name, "TWindowMenu") == 0 || std::strcmp(name, "TWindowSubComCardList") == 0;
}

bool is_info_menu_class(const char* name) {
    if (name == nullptr)
        return false;
    return std::strcmp(name, "TWindowMenuInfomation") == 0 || std::strcmp(name, "TWindowChoiceSetting") == 0;
}

// Compute exact inner content origin/width matching WindowDrawContext::init_layout + TWindowBase/TWindowAddition.
void addition_inner_rect(const TWindowAddition* w, float& inner_x, float& inner_y, float& inner_w, float& inner_h) {
    const float mx = (w->window_flags & 0x800) != 0 ? 0.0f : 4.0f;
    const float my = (w->window_flags & 0x800) != 0 ? 0.0f : 10.0f;
    const float sx = w->content_scale[0] > 0.05f ? w->content_scale[0] : 1.0f;
    const float sy = w->content_scale[1] > 0.05f ? w->content_scale[1] : 1.0f;
    const float fw = w->frame_size[0];
    const float fh = w->frame_size[1];
    float x = w->frame_position[0];
    float y = w->frame_position[1];
    if ((w->window_flags & 0x4000) == 0) {
        x = w->frame_position[0] + 0.5f * fw * (sx - 1.0f);
        y = w->frame_position[1] + 0.5f * fh * (sy - 1.0f);
    }
    const float head_y = (w->window_flags & 0x40) != 0 ? 6.0f : 0.0f;
    const float scroll_r = (w->window_flags & 0x80) != 0 ? 5.0f : 0.0f;
    inner_x = x + mx - w->scroll_offset[0];
    inner_y = y + my + head_y - w->scroll_offset[1];
    inner_w = fw - 2.0f * mx - scroll_r;
    inner_h = fh - 2.0f * my - head_y;
}

bool try_hover_title_menu(const HoverPoint& hp) {
    if (title_instance == nullptr || title_instance->transition_controller == nullptr)
        return false;
    TTitleMenu* tm = title_instance->transition_controller;
    if (tm->state != TITLE_MENU_CURSOR)
        return false;
    // Matches lobby_record_table[11..14] (x=193, width=256, y=300/332/364/396, height=32).
    for (int i = 0; i < 4; ++i) {
        const float x0 = 193.0f;
        const float y0 = 300.0f + static_cast<float>(i * 32);
        const float x1 = x0 + 256.0f;
        const float y1 = y0 + 32.0f;
        if (hp.fx >= x0 && hp.fx <= x1 && hp.fy >= y0 && hp.fy < y1) {
            if (tm->cursor != i)
                tm->cursor = i;
            return true;
        }
    }
    return false;
}

bool try_hover_select_cursor(TObject* node, float hover_fx, float hover_fy, int depth) {
    if (node == nullptr || depth > 6 || (node->m_flags & DISALLOW_RENDER) != 0)
        return false;
    if (node->m_name != nullptr && std::strcmp(node->m_name, "TAdSelectCurGC") == 0) {
        TAdSelectCurGC* cur = static_cast<TAdSelectCurGC*>(node);
        if (!cur->navigation_locked && !cur->confirmation && cur->entry_count > 0 && cur->entry_count <= 16 &&
            cur->cursor_size.x > 0.0f && cur->cursor_size.y > 0.0f) {
            for (u32 i = 0; i < cur->entry_count; ++i) {
                const float x0 = cur->entry_positions[i].x;
                const float y0 = cur->entry_positions[i].y;
                const float x1 = x0 + cur->cursor_size.x;
                const float y1 = y0 + cur->cursor_size.y;
                if (hover_fx >= x0 && hover_fx <= x1 && hover_fy >= y0 && hover_fy <= y1) {
                    if (cur->selected_index != static_cast<s32>(i))
                        cur->set_selection_index(static_cast<s32>(i));
                    return true;
                }
            }
        }
    }
    for (TObject* sub = node->m_down; sub != nullptr; sub = sub->m_next) {
        if (try_hover_select_cursor(sub, hover_fx, hover_fy, depth + 1))
            return true;
    }
    return false;
}

bool try_hover_menu_node(TObject* node, const HoverPoint& hp, const sl_panel_place* at, int depth) {
    if (node == nullptr || depth > 6 || (node->m_flags & DISALLOW_RENDER) != 0)
        return false;
    const TWindowBase* w = static_cast<const TWindowBase*>(node);
    float cx = hp.fx;
    float cy = hp.fy;
    unplace_hover_point(hp, at, cx, cy);

    if (w->m_name != nullptr && std::strcmp(w->m_name, "TWindowMenuMainMenu") == 0) {
        TWindowMenuMainMenu* menu = static_cast<TWindowMenuMainMenu*>(node);
        const bool ok = (w->window_flags & 1) != 0 && w->closing_tick == 0 && menu->get_menu_flag() == 0 &&
                        !menu->is_flag_set() && !(menu->state_flags & 4) && w->frame_size[0] > 0.0f;
        if (ok) {
            const float header_y = menu->is_not_split_screen() ? 51.0f : 39.0f;
            const float wx0 = w->frame_position[0] + 10.0f;
            const float wy0 = w->frame_position[1] + header_y;
            const float wx1 = w->frame_position[0] + w->frame_size[0] - 10.0f;
            if (cx >= wx0 && cx <= wx1) {
                for (int i = 0; i < 8; ++i) {
                    TMainMenuEntry* e = menu->slots[i];
                    if (e == nullptr)
                        break;
                    const float ry0 = wy0 + e->position.current[1];
                    const float ry1 = ry0 + 16.0f;
                    if (cy >= ry0 && cy < ry1) {
                        if (menu->selected_slot != static_cast<s8>(i)) {
                            if (menu->selected_slot >= 0 && menu->selected_slot < 8 &&
                                menu->slots[menu->selected_slot] != nullptr)
                                menu->slots[menu->selected_slot]->kind = MAIN_MENU_ENTRY_KIND_NORMAL;
                            menu->selected_slot = static_cast<s8>(i);
                            e->kind = MAIN_MENU_ENTRY_KIND_SELECTED;
                        }
                        return true;
                    }
                }
            }
        }
    } else if (is_icon_line_class(w->m_name)) {
        TWindowMenuIconLine* menu = static_cast<TWindowMenuIconLine*>(node);
        float ix = 0.0f, iy = 0.0f, iw = 0.0f, ih = 0.0f;
        addition_inner_rect(menu, ix, iy, iw, ih);
        const bool ok = (w->window_flags & 1) != 0 && w->closing_tick == 0 && !menu->is_input_disabled() &&
                        !menu->is_decided() && (menu->state_flags & 0x80) == 0 && menu->entry_count > 0 && iw > 0.0f &&
                        ih > 0.0f;
        if (ok && cx >= ix && cx <= ix + iw) {
            // Clip vertically to the visible inner window area (matches WindowDrawContext clip_y0..clip_y1).
            const float clip_y0 = iy + menu->scroll_offset[1];
            const float clip_y1 = clip_y0 + ih;
            if (cy >= clip_y0 && cy <= clip_y1) {
                for (int row = 0; row < menu->entry_count && row < static_cast<int>(menu->entry_list.count); ++row) {
                    const TWindowItemCursor* e = static_cast<const TWindowItemCursor*>(menu->get_array_entry(row));
                    if (e == nullptr || (e->flags & 1) == 0 || (e->flags & 2) != 0)
                        continue;
                    const float ey0 = iy + e->y;
                    const float ey1 = ey0 + (e->height > 0.0f ? e->height : 20.0f);
                    if (cy >= ey0 && cy < ey1) {
                        if (menu->cursor != static_cast<s16>(row))
                            menu->set_cursor_index(static_cast<s16>(row));
                        return true;
                    }
                }
            }
        }
    } else if (is_text_menu_class(w->m_name)) {
        TWindowMenu* menu = static_cast<TWindowMenu*>(node);
        float ix = 0.0f, iy = 0.0f, iw = 0.0f, ih = 0.0f;
        addition_inner_rect(menu, ix, iy, iw, ih);
        const bool ok = (w->window_flags & 1) != 0 && w->closing_tick == 0 && !menu->is_input_disabled() &&
                        !menu->is_decided() && (menu->menu_flags & 0x80) == 0 && menu->open_tick > 2 &&
                        menu->row_count > 0 && iw > 0.0f && ih > 0.0f;
        if (ok && cx >= ix && cx <= ix + iw) {
            const float clip_y0 = iy + menu->scroll_offset[1];
            const float clip_y1 = clip_y0 + ih;
            if (cy >= clip_y0 && cy <= clip_y1) {
                for (int row = 0; row < menu->row_count && row < static_cast<int>(menu->entry_list.count); ++row) {
                    const TWindowItemString* e = static_cast<const TWindowItemString*>(menu->get_array_entry(row));
                    if (e == nullptr || e->text == nullptr || (e->flags & 1) == 0 || (e->flags & 2) != 0)
                        continue;
                    const float ey0 = iy + e->y;
                    const float ey1 = ey0 + (e->height > 0.0f ? e->height : 18.0f);
                    if (cy >= ey0 && cy < ey1) {
                        if (menu->selected_row != static_cast<s16>(row))
                            menu->set_selected_index(static_cast<s16>(row));
                        return true;
                    }
                }
            }
        }
    } else if (is_info_menu_class(w->m_name)) {
        TWindowMenuInfomation* menu = static_cast<TWindowMenuInfomation*>(node);
        float ix = 0.0f, iy = 0.0f, iw = 0.0f, ih = 0.0f;
        addition_inner_rect(menu, ix, iy, iw, ih);
        const bool ok = (w->window_flags & 1) != 0 && w->closing_tick == 0 && !menu->is_selected() &&
                        !menu->is_open() && menu->next_entry > 0 && iw > 0.0f && ih > 0.0f;
        if (ok && cx >= ix && cx <= ix + iw) {
            const float clip_y0 = iy + menu->scroll_offset[1];
            const float clip_y1 = clip_y0 + ih;
            if (cy >= clip_y0 && cy <= clip_y1) {
                for (int row = 0; row < menu->next_entry && row < static_cast<int>(menu->entry_list.count); ++row) {
                    const TWindowItemCursor* e = static_cast<const TWindowItemCursor*>(menu->get_array_entry(row));
                    if (e == nullptr || (e->flags & 1) == 0 || (e->flags & 2) != 0)
                        continue;
                    const float ey0 = iy + e->y;
                    const float ey1 = ey0 + (e->height > 0.0f ? e->height : 20.0f);
                    if (cy >= ey0 && cy < ey1) {
                        menu->index = static_cast<s16>(row);
                        return true;
                    }
                }
            }
        }
    } else if (w->m_name != nullptr && std::strcmp(w->m_name, "TWindowSubCustomSelect") == 0) {
        TWindowSubCustomSelect* grid = static_cast<TWindowSubCustomSelect*>(node);
        float ix = 0.0f, iy = 0.0f, iw = 0.0f, ih = 0.0f;
        addition_inner_rect(grid, ix, iy, iw, ih);
        const bool ok = (w->window_flags & 1) != 0 && w->closing_tick == 0 && !grid->is_active() &&
                        grid->row_count > 0 && iw > 0.0f && ih > 0.0f;
        if (ok && cx >= ix && cx <= ix + iw) {
            const float clip_y0 = iy + grid->scroll_offset[1];
            const float clip_y1 = clip_y0 + ih;
            if (cy >= clip_y0 && cy <= clip_y1) {
                const int col = static_cast<int>((cx - (ix + 9.0f)) / 58.0f);
                const int row = static_cast<int>((cy - (iy + 8.0f)) / 51.0f);
                if (col >= 0 && col < 3 && row >= 0 && row < static_cast<int>(grid->row_count)) {
                    grid->column = static_cast<u8>(col);
                    grid->row = static_cast<u8>(row);
                    return true;
                }
            }
        }
    }

    for (TObject* sub = node->m_down; sub != nullptr; sub = sub->m_next) {
        if (try_hover_menu_node(sub, hp, at, depth + 1))
            return true;
    }
    return false;
}

bool try_hover_menu_children(TObject* parent, const HoverPoint& hp, const sl_panel_place* at) {
    if (parent == nullptr)
        return false;
    for (TObject* child = parent->m_down; child != nullptr; child = child->m_next) {
        if ((child->m_flags & DISALLOW_RENDER) != 0)
            continue;
        if (try_hover_menu_node(child, hp, at, 0))
            return true;
    }
    return false;
}

bool try_hover_select_children(TObject* parent, float hover_fx, float hover_fy) {
    if (parent == nullptr)
        return false;
    for (TObject* child = parent->m_down; child != nullptr; child = child->m_next) {
        if ((child->m_flags & DISALLOW_RENDER) != 0)
            continue;
        if (try_hover_select_cursor(child, hover_fx, hover_fy, 0))
            return true;
    }
    return false;
}

} // namespace

extern "C" void preburst_windows_render_viewport(int32_t viewport_index, void* root_object) {
    const int slot = viewport_index >= 0 && viewport_index < max_viewports ? viewport_index : 0;
    preburst_screen_set_viewport(slot);
    TObject* root = static_cast<TObject*>(root_object);
    if (!is_game_scene_phase(&main_phase_state)) {
        g_cursor_menu_mask.store(0u, std::memory_order_release);
        g_standalone_menu_mask.store(0u, std::memory_order_release);
        HoverPoint hp{};
        if (slot == 0 && take_hover_point(hp)) {
            if (!try_hover_menu_children(root, hp, nullptr) &&
                !try_hover_menu_children(get_viewport_window_root(0), hp, nullptr) && !try_hover_title_menu(hp) &&
                !try_hover_select_children(tl_clipout, hp.fx, hp.fy))
                (void)try_hover_select_children(tl_01, hp.fx, hp.fy);
        }
        root->render_nodes();
        return;
    }
    turn_frame(slot);
    const bool split = is_split_screen() != 0;
    if (!split) {
        for (int p = 0; p < max_viewports; ++p)
            g_port_views[p].store(0, std::memory_order_release);
    }
    const WindowControlState* ctrl_state = get_window_control_state(slot);
    bool has_main_menu = ctrl_state != nullptr && ctrl_state->left >= 0.1f;
    bool has_cursor_menu = has_main_menu;
    const int views = split ? TCameraCtrl::get_camera_view_count() : 1;
    const int cam = split ? TCameraCtrl::get_camera_no() : 0;
    static sl_panel panels[most];
    static sl_panel_place places[most];
    static float panel_sx[most];
    static float panel_sy[most];
    uint32_t count = 0;
    for (TObject* child = root->m_down; child != nullptr && count < most; child = child->m_next)
        if (!(child->m_flags & DISALLOW_RENDER)) {
            const TWindowBase* w = static_cast<TWindowBase*>(child);
            if (is_interactive_menu_window(w)) {
                has_cursor_menu = true;
                if (is_main_menu_root_window(w))
                    has_main_menu = true;
            }
            panels[count] = panel_of(w, slot, split, views, cam, panel_sx[count], panel_sy[count]);
            count++;
        }
    const uint32_t slot_bit = 1u << static_cast<unsigned>(slot);
    if (has_cursor_menu)
        g_cursor_menu_mask.fetch_or(slot_bit, std::memory_order_acq_rel);
    else
        g_cursor_menu_mask.fetch_and(~slot_bit, std::memory_order_acq_rel);
    if (has_cursor_menu && !has_main_menu)
        g_standalone_menu_mask.fetch_or(slot_bit, std::memory_order_acq_rel);
    else
        g_standalone_menu_mask.fetch_and(~slot_bit, std::memory_order_acq_rel);
    const Display on = display_now();
    const uint32_t tile_w = (split && views > 2) ? frame_width / 2 : frame_width;
    const uint32_t tile_h = (split && views >= 2) ? frame_height / 2 : frame_height;
    sl_panel_layout_desc desc{};
    desc.frame_width = tile_w;
    desc.frame_height = tile_h;
    desc.columns = (tile_w * on.columns + frame_width / 2) / frame_width;
    desc.ui_scale = on.ui;
    desc.panels = panels;
    desc.panel_count = count;
    const bool laid = sl_panel_layout_run(preburst_panel_layout_for(slot), &desc, places) == SL_OK;
    HoverPoint hp{};
    bool has_hover = false;
    bool hover_hit = false;
    if (!split && slot == 0 && has_cursor_menu)
        has_hover = take_hover_point(hp);
    preburst_draw_windows(1);
    uint32_t index = 0;
    for (TObject* child = root->m_down; child != nullptr; child = child->m_next) {
        if (child->m_flags & DISALLOW_RENDER)
            continue;
        const TWindowBase* w = static_cast<TWindowBase*>(child);
        const sl_panel_place* at = laid && index < count ? &places[index] : nullptr;
        float sx = index < count ? panel_sx[index] : 1.0f;
        float sy = index < count ? panel_sy[index] : 1.0f;
        if (has_hover && !hover_hit)
            hover_hit = try_hover_menu_node(child, hp, at, 0);
        if (at == nullptr || (panels[index].flags & SL_PANEL_ALONE) != 0)
            preburst_draw_anchor(0);
        else if (at->width > 0.0f && at->height > 0.0f)
            preburst_draw_anchor_place(at);
        else
            preburst_draw_anchor_by_first_draw(at->ui_scale);
        index++;
        const uint64_t drawn = preburst_screen_drawn();
        if (shared_window_draw_context != nullptr)
            shared_window_draw_context->scale[0] = -1.0f;
        preburst_object_begin(child);
        child->render();
        preburst_object_end();
        if (preburst_screen_drawn() != drawn && shared_window_draw_context != nullptr &&
            shared_window_draw_context->scale[0] > 0.0f && shared_window_draw_context->scale[1] > 0.0f &&
            w->closing_tick == 0 && (w->open_tick >= 8 || (w->window_flags & 0x2000) != 0)) {
            const float unscale_x = (split && (w->window_flags & 0x1000) == 0) ? TCameraCtrl::get_view_scale() : 1.0f;
            const float unscale_y = (split && (w->window_flags & 0x1000) == 0) ? TCameraCtrl::get_fov() : 1.0f;
            const float measured_x = shared_window_draw_context->scale[0] * unscale_x;
            const float measured_y = shared_window_draw_context->scale[1] * unscale_y;
            if (measured_x > 0.05f && measured_x <= 4.0f && measured_y > 0.05f && measured_y <= 4.0f) {
                sx = measured_x;
                sy = measured_y;
            }
        }
        child->render_nodes();
        if (preburst_screen_drawn() != drawn)
            note_drew(slot, w, sx, sy);
        preburst_draw_anchor(0);
    }
    if (has_hover && !hover_hit && TWindowCtrlMain::instance != nullptr)
        (void)try_hover_menu_children(TWindowCtrlMain::instance, hp, nullptr);
    preburst_draw_windows(0);
}

extern "C" void preburst_windows_render(void* root_object) { preburst_windows_render_viewport(0, root_object); }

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
        int32_t slot = viewport_index;
        if (online_split_is_in_game()) {
            slot = online_split_client_to_seat(viewport_index);
            if (slot < 0 || slot >= max_viewports)
                slot = 0;
        }
        const float scale = menus_scale(slot);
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
    if (!is_game_scene_phase(&main_phase_state) || is_split_screen())
        return 0;
    const WindowControlState* state = get_window_control_state(0);
    if (!(state->left >= 0.1f))
        return 0;
    const float scale = menus_scale(0);
    shift[0] = state->left * (scale - sl_render_get_widening()) / static_cast<float>(frame_width);
    shift[1] = (static_cast<float>(frame_height) - state->bottom) * (scale - 1.0f) / static_cast<float>(frame_height);
    return 1;
}

extern "C" int32_t preburst_windows_cursor_menu_open(int32_t port) {
    const uint32_t bit = 1u << static_cast<unsigned>(port_to_slot(port));
    return (g_cursor_menu_mask.load(std::memory_order_acquire) & bit) != 0 ? 1 : 0;
}

extern "C" int32_t preburst_windows_standalone_menu_open(int32_t port) {
    const uint32_t bit = 1u << static_cast<unsigned>(port_to_slot(port));
    return (g_standalone_menu_mask.load(std::memory_order_acquire) & bit) != 0 ? 1 : 0;
}

extern "C" void preburst_windows_set_port_view(int32_t port, int32_t view) {
    if (port >= 0 && port < max_viewports)
        g_port_views[port].store((view >= 0 && view < max_viewports) ? view : 0, std::memory_order_release);
}

extern "C" void preburst_mouse_hover_tick(void) {
    if (!preburst_mouse_controls_enabled() || is_split_screen() != 0)
        return;
    if (is_game_scene_phase(&main_phase_state))
        return;
    HoverPoint hp{};
    if (!take_hover_point(hp))
        return;
    TObject* vp_root = get_viewport_window_root(0);
    if (try_hover_menu_children(vp_root, hp, nullptr))
        return;
    if (TWindowCtrlMain::instance != nullptr && try_hover_menu_children(TWindowCtrlMain::instance, hp, nullptr))
        return;
    if (tl_window != nullptr && try_hover_menu_children(tl_window, hp, nullptr))
        return;
    if (try_hover_title_menu(hp))
        return;
    if (try_hover_select_children(tl_clipout, hp.fx, hp.fy))
        return;
    (void)try_hover_select_children(tl_01, hp.fx, hp.fy);
}

extern "C" void preburst_windows_clear_menu_state(void) {
    g_cursor_menu_mask.store(0u, std::memory_order_release);
    g_standalone_menu_mask.store(0u, std::memory_order_release);
}
