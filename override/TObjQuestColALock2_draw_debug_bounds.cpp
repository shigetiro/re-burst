// sonar-override: psov3 .text:0x801959A0 portability
// On Windows x64 ABI, passing the extra CollisionBody * before f32 size puts size in xmm3 instead of xmm2. Call
// through the real 3-argument signature on _WIN32 while keeping the original call elsewhere for tests/declarations.toml.
// Retired once pso-decomp matches render_util.cpp's 3-argument debug_draw_uniform_scaled signature.
void TObjQuestColALock2::draw_debug_bounds() {
    if (update_object_view_visibility(200.0f, 10.0f) != 0) {
        debug_draw_sphere(&position, &debug_color_green_half_alpha, 2.0f * radius);
#if defined(_WIN32)
        ((void (*)(const Vec *, const NJS_ARGB *, f32))debug_draw_uniform_scaled)(
            &position, &debug_color_purple_half_alpha, 2.0f * bodies->radius);
#else
        debug_draw_uniform_scaled(&position, &debug_color_purple_half_alpha, bodies, 2.0f * bodies->radius);
#endif
    }
}
