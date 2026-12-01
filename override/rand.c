// sonar-override: psov3 .text:0x8039C880 enhancement
// MSL's rand, the game's, with its state reachable by the draw distance's seam (seam/preburst_seam.h, The draw
// distance): an object drawn for sonar.video.draw_distance and then again for the game draws with rand's state put
// back between, so the game's numbers are those of its own draws (TOMonumentAncient02::render and
// TOTrapAncient01::render take two each), and the run's state hashes hash it. The function's lines are MSL's. Nothing
// in the decompilation retires it: the hook is the port's enhancement.
unsigned long *preburst_rand_state(void);

unsigned long *preburst_rand_state(void) { return &next; }

int rand(void) {
    next = next * 1103515245 + 12345;
    return (next >> 16) & 0x7fff;
}
