// sonar-override: psov3 .text:0x80229A84 seam
// The game's UI pass, its window layer marked as the windows' (seam/screen.c, preburst_windows_layer): what an object
// of that layer draws outside the windows, a palette button's press flash placed from the palette's place on the
// console's frame, is anchored as the block of windows it lands on, so on a display of another shape it stays on that
// block. The radar's layer after it places itself by its box. Everything else is the game's. Nothing retires it: it is
// the windows' seam.
#include "preburst_seam.h"

void TMainTask::render_ui() {
    u32 saved_render_flags;
    set_depth_buffer_settings_2();
    set_draw_list_mask(1);
    save_depth_buffer_settings();
    saved_render_flags = model_render_flags;
    set_model_render_flags(1);

    tl_window->allow_rendering();
    preburst_windows_layer(1);
    tl_window->render_nodes();
    preburst_windows_layer(0);
    tl_radermap->allow_rendering();
    tl_radermap->render_nodes();
    preburst_chat_render();

    set_model_render_flags(saved_render_flags);
    restore_depth_buffer_settings();
}
