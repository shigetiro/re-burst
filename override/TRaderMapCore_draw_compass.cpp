// sonar-override: psov3 .text:0x801FA6CC portability
// The radar's compass and its pulsing marker. The game puts the pulse in the word's fourth byte, the console's low
// byte, and moves it to red; on the host that byte is the top one and the pulse reached green, so the marker went
// between white and magenta, not white and cyan. Here the pulse is put in the low byte by value, the word the console
// made. Everything else is the game's.
void TRaderMapCore::draw_compass(s32 mode) {
    NJS_SPRITE sprite;
    u32 color;
    f32 *compass_xy;
    f32 *marker_xy;
    if (apply_compass_param(&countdown) != 0) {
        sprite.p.x = 0.0f;
        sprite.p.y = 0.0f;
        sprite.p.z = 0.0f;
        sprite.sx = 1.0f;
        sprite.sy = 1.0f;
        sprite.ang = 0;
        sprite.tlist = radar_frame_texlist;
        sprite.tanim = radar_sprite_texanims;
        color = 0xFFFFFFFF;
        begin_effect_render();
        compass_xy = &radar_compass_positions[mode][0];
        marker_xy = compass_xy + 2;
        sprite.p.x = marker_xy[0] + radar_sprite_texanims[1].cx;
        sprite.p.y = marker_xy[1] + radar_sprite_texanims[1].cy;
        set_default_alpha_blend();
        color = (color & 0xFFFFFF00) | (u8)pulse_alpha;
        draw_compass_sprite(&sprite, 1, ((color & 0xFF00) << 16) | (color >> 16) | ((color & 0xFF) << 16), 0x21, 0.8f);
        sprite.p.x = compass_xy[0] + radar_sprite_texanims[0].cx;
        sprite.p.y = compass_xy[1] + radar_sprite_texanims[0].cy;
        sprite.ang = map_angle;
        set_additive_blend();
        draw_compass_sprite(&sprite, 0, -1, 0x21, 0.8f);
        end_effect_render();
    }
}
