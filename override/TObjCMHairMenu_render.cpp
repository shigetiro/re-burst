// sonar-override: psov3 .text:0x80295A20 portability
// The character maker's hair menu. Its color bars (the three channels and their grey backing) take their alpha in the
// color word's fourth byte, the console's low byte (HairBarColor's c[3]); on the host that byte is the top one, red,
// so each bar drew with alpha 0 and was not seen. Here the alpha is put in the word's low byte by value, the word the
// console made. Everything else is the game's.
void TObjCMHairMenu::render() {
    NJS_POINT2 pts[4];
    NJS_COLOR cols[4];
    NJS_POINT2COL list;
    vec2f pos;
    vec2f scl;
    vec2f pos2;
    vec2f pos3;
    vec2f pos4;
    f32 pulse;
    f32 v;
    f32 w;
    f32 off;
    f32 a;
    f32 base;
    f32 alpha;
    s32 idx;
    s32 hair;
    f32 step;
    f32 hi;
    f32 t;
    f32 r;
    f32 dim;
    f32 scale;

    hair = appearance->hair;
    pulse = 0.25f * sin_table_lookup(ticks << 10) + 1.0f;
    if (pulse > 1.0f) {
        pulse = 1.0f;
    }
    idx = count - 1;
    if (idx < 0) {
        idx = 0;
    } else if (idx >= 10) {
        idx = 9;
    }
    base = char_creation_hair_menu_tab_positions[idx];
    if (!(fade <= 0.33f)) {
        if (fade >= 0.66f) {
            r = 1.0f;
        } else {
            r = (fade - 0.33f) / 0.33f;
        }
        scl.y = 1.0f;
        pos.y = 146.0f;
        for (s32 i = 0; i < 4; i++) {
            s32 sprite = 0;
            if (i == 0) {
                w = r * (base - 75.0f) + 75.0f;
            } else {
                w = r * (hair_bar_widths[i] - 75.0f) + 75.0f;
            }
            pos.x = 75.0f;
            if (i == selection) {
                sprite = 2;
                pos.x = 9.0f * sin_table_lookup(ticks << 10) + pos.x;
            }
            scl.x = (w - pos.x) / 48.0f;
            draw_ui_sprite_opaque(sprite + 6, &pos, &scl, -2.75f);
            pos.x = w;
            scl.x = 1.0f;
            draw_ui_sprite_opaque(sprite + 7, &pos, &scl, -2.75f);
            pos.y += 44.0f;
        }
    }
    if (!(fade <= 0.0f)) {
        if (fade >= 0.33f) {
            a = 1.0f;
        } else {
            a = fade / 0.33f;
        }
        pos2.x = 56.0f;
        pos2.y = 146.0f;
        for (s32 i = 0; i < 4; i++) {
            s32 sprite = 0;
            if (i == selection) {
                sprite = -1;
            }
            draw_ui_sprite(sprite + 1, &pos2, -2.4375f, a);
            pos2.y += 44.0f;
        }
    }
    if (!(fade <= 0.66f)) {
        t = (fade - 0.66f) / 0.33999997f;
        pos3.x = 103.0f;
        pos3.y = 150.0f;
        alpha = t * t;
        for (s32 i = 0; i < count; i++) {
            f32 s = alpha;
            s32 sprite = 0x1F;
            if (selection != 0) {
                s *= 0.6f;
            }
            if (i == hair) {
                sprite = 0x20;
                if (creation_resource_ready_state != 2) {
                    s *= 0.2f * fabs_float(sin_table_lookup(ticks << 12)) + 0.2f;
                } else if (selection == 0) {
                    s *= pulse;
                }
            }
            draw_ui_sprite(sprite, &pos3, -2.4375f, s);
            pos3.x += 17.0f;
        }
        off = base - 347.0f;
        dim = alpha;
        hi = alpha;
        if (selection == 0) {
            hi *= pulse;
        } else {
            hi *= 0.6f;
            dim = hi;
        }
        pos4.x = 299.0f + off;
        pos4.y = 149.0f;
        draw_ui_sprite(hair + 20, &pos4, -2.4375f, hi);
        pos4.x = 305.0f + off;
        pos4.y = 150.0f;
        draw_ui_sprite(0x1E, &pos4, -2.4375f, dim);
        pos4.x = 324.0f + off;
        pos4.y = 167.0f;
        draw_ui_sprite(count + 19, &pos4, -2.4375f, dim);
        for (s32 i = 1; i < 4; i++) {
            f32 s = alpha;
            if (i == selection) {
                s *= pulse;
            } else {
                s *= 0.6f;
            }
            draw_ui_sprite(i + 15, &hair_slider_icon_positions[i - 1], -2.4375f, s);
        }

        TCameraCtrl::restore_full_screen_view();
        scale = TObjCMMainMenu::get_scale();
        step = 44.0f * scale;
        list.p = pts;
        list.col = cols;
        list.tex = NULL;
        pts[0].x = 0.1f * (hair_bar_corners[1].x - hair_bar_corners[0].x) + hair_bar_corners[0].x;
        pts[1].x = 1.1f * (hair_bar_corners[1].x - hair_bar_corners[0].x) + hair_bar_corners[0].x;
        pts[2].x = 1.1f * (hair_bar_corners[2].x - hair_bar_corners[3].x) + hair_bar_corners[3].x;
        pts[3].x = 0.1f * (hair_bar_corners[2].x - hair_bar_corners[3].x) + hair_bar_corners[3].x;
        pts[0].y = pts[3].y = 0.1f * (hair_bar_corners[1].y - hair_bar_corners[0].y) + hair_bar_corners[0].y;
        pts[1].y = pts[2].y = 1.1f * (hair_bar_corners[1].y - hair_bar_corners[0].y) + hair_bar_corners[0].y;
        HairBarColor color = hair_bar_colors[3];
        pts[0].y *= scale;
        pts[1].y *= scale;
        pts[2].y *= scale;
        pts[3].y *= scale;
        color.rgba = (color.rgba & 0xFFFFFF00) | (u8)(255.0f * t);
        copy_u32(&cols[0].color, copy_u32(&cols[1].color,
            copy_u32(&cols[2].color, copy_u32(&cols[3].color, &color.rgba))));
        for (s32 i = 0; i < 3; i++) {
            draw_polygon_2d(&list, 4, 6, -2.75f);
            pts[0].y += step;
            pts[1].y += step;
            pts[2].y += step;
            pts[3].y += step;
        }
        for (s32 i = 0; i < 3; i++) {
            v = (&appearance->red)[i] / 255.0f;
            if (v != 0.0f) {
                pts[0].x = hair_bar_corners[0].x;
                pts[1].x = hair_bar_corners[1].x;
                pts[2].x = v * (hair_bar_corners[2].x - hair_bar_corners[1].x) + hair_bar_corners[1].x;
                pts[3].x = v * (hair_bar_corners[3].x - hair_bar_corners[0].x) + hair_bar_corners[0].x;
                for (s32 j = 0; j < 4; j++) {
                    pts[j].y = scale * hair_bar_corners[j].y + i * step;
                }
                HairBarColor bar_color = hair_bar_colors[i];
                bar_color.rgba = (bar_color.rgba & 0xFFFFFF00) | (u8)(255.0f * t);
                copy_u32(&cols[0].color, copy_u32(&cols[1].color,
                    copy_u32(&cols[2].color, copy_u32(&cols[3].color, &bar_color.rgba))));
                draw_polygon_2d(&list, 4, 6, -2.4375f);
            }
        }
        TCameraCtrl::restore_saved_view();
    }
}
