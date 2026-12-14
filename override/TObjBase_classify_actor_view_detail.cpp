// sonar-override: psov3 .text:0x801A212C enhancement
// The game's test of whether an object is in view and at which detail, near (1) or far (2), as most enemies draw by
// it, with its depth test asking the draw distance's seam (seam/preburst_seam.h, The draw distance), as
// override/TObjBase_update_object_view_visibility.cpp's: past far_depth an object being drawn for the drawing that
// sonar.video.draw_distance reaches is not hidden, and takes the far detail where the game has one, near_depth short
// of far_depth, else the near, so the drawing never gets a detail the game's own calls cannot. Its tests of the
// screen's left and right edges ask the seam too, as that file's: past an edge of the game's 4:3 screen an object
// being drawn for the drawing that the wider display still shows is not hidden (preburst_distance_on_screen). Past
// an edge, or behind the eye, an object being drawn for the drawing whose sphere lies near enough to the display's view
// to show in it, light it or cast a shadow into it is not hidden either (preburst_distance_near); behind the eye it is
// nearer than near_depth, so it takes the near detail.
// With the settings at their defaults (the game's draw distance, widescreen off, no shadows or added lights) the seam
// answers 0 and every line is the game's. Nothing in the decompilation retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

s32 TObjBase::classify_actor_view_detail(f32 near_depth, f32 far_depth, f32 radius) {
    ViewProbe probe;
    f32 z;
    int beyond;
    if (this->m_flags & RENDERING_SHADOWS) {
        if (is_in_shadow_range(&position, radius)) {
            visibility = 1;
            return 1;
        }
        if (preburst_distance_factor(this) > 1.0f) {
            preburst_distance_differs();
            visibility = 1;
            return 1;
        }
        visibility = 0;
        return 0;
    }
    if (TMainTask::get_render_pass() == 1) {
        return visibility;
    }
    transform_point_by_current_matrix(&position.x, &probe.point);
    const Vec centre = probe.point;
    const auto near_actor = [&]() {
        if (preburst_distance_near(this, &centre.x, radius)) {
            return 1;
        }
        if (preburst_distance_factor(this) > 1.0f) {
            const Vec torso = {centre.x, centre.y + 12.0f, centre.z};
            const f32 r = radius < 24.0f ? 24.0f : radius;
            if (preburst_distance_near(this, &torso.x, r)) {
                return 1;
            }
        }
        return 0;
    };
    z = probe.point.z;
    if (z > 0.0f) {
        if (!near_actor()) {
            visibility = 0;
            return 0;
        }
        // Behind the eye is nearer than near_depth: the full detail.
        preburst_distance_differs();
        visibility = 1;
        return 1;
    }
    beyond = z < -far_depth;
    if (beyond && !preburst_distance_within(this, -z, far_depth, 0)) {
        visibility = 0;
        return 0;
    }
    if (probe.point.x < 0.0f) {
        probe.point.x = __fmadds(camera_right.x, radius, position.x);
        probe.point.y = __fmadds(camera_right.y, radius, position.y);
        probe.point.z = __fmadds(camera_right.z, radius, position.z);
        project_world_to_screen(0, &probe.point, probe.screen);
        if (probe.screen[0] < 0.0f && !preburst_distance_on_screen(this, probe.screen[0], 0.0f, 640.0f)) {
            if (!near_actor()) {
                visibility = 0;
                return 0;
            }
            preburst_distance_differs();
        }
    } else {
        probe.point.x = __fnmsubs(camera_right.x, radius, position.x);
        probe.point.y = __fnmsubs(camera_right.y, radius, position.y);
        probe.point.z = __fnmsubs(camera_right.z, radius, position.z);
        project_world_to_screen(0, &probe.point, probe.screen);
        if (probe.screen[0] > 640.0f && !preburst_distance_on_screen(this, probe.screen[0], 0.0f, 640.0f)) {
            if (!near_actor()) {
                visibility = 0;
                return 0;
            }
            preburst_distance_differs();
        }
    }
    if (z < -near_depth && !preburst_distance_within(this, -z, near_depth, 0) && (!beyond || near_depth < far_depth)) {
        visibility = 2;
        return 2;
    }
    visibility = 1;
    return 1;
}
