// The whole game in one program: its units with the port's overrides, the seams, its math library and sonarlib's
// kits, linked with every name defined. Run alone, it checks that much and that the game's static constructors run, as
// they will before the port's entry (osp_link); main calls nothing of the game's and only keeps its entry,
// osp_game_main, in the program. With a check's name, it runs that check of the game's own functions, which need
// nothing of its boot: byte_order (tests/game_byte_order.cpp, osp_byte_order), formats (tests/game_formats.cpp,
// osp_formats), order (tests/game_order.cpp, osp_order) and heap, the game's operator new and delete on the heap seam
// (tests/game_heap.cpp, osp_heap).
#include <cstdio>
#include <cstring>

void osp_game_main(void);
int osp_check_byte_order();
int osp_check_formats();
int osp_check_order();
int osp_check_heap();

int main(int argc, char **argv) {
    if (argc < 2) {
        void (*volatile entry)(void) = osp_game_main;
        return entry != nullptr ? 0 : 1;
    }
    if (std::strcmp(argv[1], "byte_order") == 0)
        return osp_check_byte_order();
    if (std::strcmp(argv[1], "formats") == 0)
        return osp_check_formats();
    if (std::strcmp(argv[1], "order") == 0)
        return osp_check_order();
    if (std::strcmp(argv[1], "heap") == 0)
        return osp_check_heap();
    std::fprintf(stderr, "osp_game_test: no check called %s\n", argv[1]);
    return 2;
}
