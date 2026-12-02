// sonar-override: psov3 .text:0x80336E00 portability
// frame starts at 0x80000000, a word of the console's memory as its pools' blocks hold them. The constructor leaves
// frame to the word the block held before (TTitleBackground.cpp), and the title's pulse and its rings' flash draw
// while frame % 300, an s32's, lies from 150 to 170. On the console that word is negative: Dolphin's frames of the
// title show neither in its 3888 ticks, where a counter from zero or any positive word reaches 150 within 300. The
// port's pools give zeros (THeap_heap_alloc.cpp), which flashed the magic circle white at the title's tick 150 and
// every 300 after. 0x80000000's low half is zero's, so the rings turn as they did. Everything else is the game's.
// Nothing in the decompilation retires it: the console's stale bytes are not the host's.
TTitleBackground::TTitleBackground(TTitleScene *scene) : TObject((TObject *)scene) {
    this->scene = scene;
    frame = (s32)0x80000000;
}
