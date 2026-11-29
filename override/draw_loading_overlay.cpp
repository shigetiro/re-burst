// sonar-override: psov3 .text:0x80338534 portability
// The loading overlay, as the game's own, with each vertex table named. The decompilation reaches the title's quad and
// the two icons' strips from loading_texture_names through LobbyOverlayVertices, a record of the unit's tables in the
// order the console's linker placed them, as CodeWarrior's code reaches them from that one base (its data pooling): the
// title at title_pulse_color_table, the icons at lobby_pulse_color_table and its element 4. On the host the tables are
// not neighbors, and the record's offsets read past loading_texture_names. Retired when the decompilation names each
// table where it draws it, if CodeWarrior still pools them from that base. Found by ./preburst sanitize as reads past
// loading_texture_names in draw_projected_quads and draw_projected_textured_strip.
void draw_loading_overlay(void) {
    TCameraCtrl::restore_full_screen_view();
    set_default_alpha_blend();
    begin_effect_render();
    setup_projected_color_draw(1);
    draw_projected_quads(title_pulse_color_table, 4);
    end_projected_color_draw();
    if (info_icon_texture != NULL) {
        set_texture_list(info_icon_texture);
        if (lobby_request_flags & 4) {
            set_texture_num(1);
        } else {
            set_texture_num(0);
        }
        set_additive_blend();
        begin_screen_textured_draw(1);
        draw_projected_textured_strip(&lobby_pulse_color_table[0], 4);
        end_screen_textured_draw();
        set_default_alpha_blend();
        set_texture_list(hud_texlist);
        set_texture_num(5);
        begin_screen_textured_draw(1);
        draw_projected_textured_strip(&lobby_pulse_color_table[4], 4);
        end_screen_textured_draw();
    }
    set_default_alpha_blend();
    TCameraCtrl::restore_saved_view();
    end_effect_render();
}
