// sonar-override: psov3 .text:0x800811AC enhancement
// The lens flares' far test, which their draw asks with (10 x scale.x) squared: the game hides a flare while the
// local player is farther than that across the ground, and the drawing draws it as far as sonar.video.draw_distance
// reaches (preburst_distance_within, through the draw distance's seam, seam/preburst_seam.h). A flare the game
// placed with a range of zero stays hidden (the seam takes no limit of zero), and one with a negative scale.x has no
// range test in the game's draw. The facing and screen tests after it are the game's.
// No class fix exists for it: the distance test is open-coded here, and the distance helper it calls also serves
// the near hides, fades and detail tests, so no shared callee carries the far limit; the class's one decision is the
// seam's.
// With the setting at its default the seam answers 0 and every line is the game's. Nothing in the decompilation
// retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

int TEF_LensFlare::is_player_out_of_range(f32 range_sq) {
    TObjPlayer *player = get_player_by_client_id(local_client_id);
    if (player == NULL) {
        return 0;
    }
    f32 distance = horizontal_distance_squared(&player->position, &position);
    if (distance < range_sq || preburst_distance_within(this, distance, range_sq, 1)) {
        return 0;
    }
    return 1;
}
