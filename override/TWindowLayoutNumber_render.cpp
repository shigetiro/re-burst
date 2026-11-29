// sonar-override: psov3 .text:0x80259A84 portability
// The number's draw, as the game's own, with get_small_font_glyph_width given the glyph it measures. The unit declares
// the function with no parameter (TWindowLayoutNumber.cpp, its declarations at the top) and calls it with no argument;
// its definition takes the glyph (SmallFontText.cpp). On the console r3 still held the glyph get_small_font_glyph_id
// had just returned, as the original's code shows, so the width was the digit's; on the host the callee reads whatever
// the first argument's register holds, and indexes the font's metrics with it. The unit's declaration stands, so the
// call goes through the definition's own type, with the width cut to a u8 as the unit read it. Found by GCC's LTO link
// (-Wlto-type-mismatch, tests/declarations.toml); retired when the unit declares the function as SmallFontText.cpp
// defines it and passes the glyph.
void TWindowLayoutNumber::render(WindowDrawContext *context) {
  f32 t;
  TexturedQuad pos;
  f32 x;
  f32 y;
  f32 scale;
  s32 n;
  s32 mode;
  s32 g;
  u8 r;
  u8 d;
  f32 w;
  f32 h;
  h = this->y;
  w = this->x;
  t = (h / 21.0f) + (w / (context->inner_w));
  t *= 7.5f;
  t = 17.0f * (((f32) (context->open_tick)) - t);
  if (t <= 0.0f)
  {
    return;
  }
  mode = (this->flags >> 2) & 1;
  n = this->value;
  x = (context->inner_x) + w;
  y = (context->inner_y) + h;
  scale = (-1.0f) / ((0.299f * this->depth) + (context->depth));
  switch (mode)
  {
    case 0:
      reset_gauge(0);
      break;
    case 1:
      begin_screen_draw(1);
      TWindowSubStatusDisp::render_forward();
      set_draw_texture_and_color(0, this->color);
      break;
  }
  do
  {
    if (n < 0)
    {
      n = 0;
    }
    d = n % 10;
    switch (mode)
    {
      case 0:
        r = bind_menu_font_glyph(((u8 (*)(u16)) map_char_to_font_code)(d + 0x30), &pos, this->color);
        pos.y0 = y;
        x -= r;
        pos.x0 = x;
        set_glyph_quad_extents(r, &pos);
        break;
      case 1:
        g = get_small_font_glyph_id(d + 0x30);
        x -= (u8)reinterpret_cast<s32 (*)(u8)>(get_small_font_glyph_width)(g);
        pos.y0 = y;
        pos.x0 = x;
        build_small_font_glyph_quad(g, &pos);
        break;
    }
    if (context->clip_and_transform_quad(&pos) != 0)
    {
      draw_textured_quad_at_depth(&pos.x0, scale);
    }
  }
  while ((n /= 10) > 0);
  switch (mode)
  {
    case 0:
      end_render_forward();
      break;
    case 1:
      end_screen_draw();
      break;
  }
}
