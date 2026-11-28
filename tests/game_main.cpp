// The whole game in one program: its units with the port's overrides, the seams, its math library and sonarlib's
// kits, linked with every name defined. Run alone, it checks that much and that the game's static constructors run, as
// they will before the port's entry (osp_link); main calls nothing of the game's and only keeps its entry,
// osp_game_main, in the program. With a check's name, it runs that check of the game's own functions, which need
// nothing of its boot: byte_order (tests/game_byte_order.cpp, osp_byte_order), formats (tests/game_formats.cpp,
// osp_formats), order (tests/game_order.cpp, osp_order), heap, the game's operator new and delete on the heap seam
// (tests/game_heap.cpp, osp_heap), adx and adx_disc (tests/game_adx.cpp, osp_adx and osp_adx_disc), prs and prs_disc
// (tests/game_prs.cpp, osp_prs and osp_prs_disc), and ninja_bml_disc, ninja_shapes_disc and ninja_afs_disc
// (tests/game_ninja.cpp, osp_ninja_bml_disc, osp_ninja_shapes_disc and osp_ninja_afs_disc); the checks named _disc are
// given the player's disc folder.
#include "types.h"

#include <cstdio>
#include <cstring>

// A global array the decomp aligns below 16 bytes keeps the host's 16, which its extern's users store by
// (include/types.h); one the decomp aligns further keeps that.
[[maybe_unused]] static char osp_aligned_array[0x20] ATTRIBUTE_ALIGN(4);
[[maybe_unused]] static char osp_wider_array[0x20] ATTRIBUTE_ALIGN(32);
static_assert(__alignof__(osp_aligned_array) >= 16, "ATTRIBUTE_ALIGN lowers a global array's alignment");
static_assert(__alignof__(osp_wider_array) == 32, "ATTRIBUTE_ALIGN drops the decomp's alignment");

void osp_game_main(void);
int osp_check_byte_order();
int osp_check_formats();
int osp_check_order();
int osp_check_heap();
int osp_check_adx();
int osp_check_adx_disc(const char *dir);
int osp_check_prs();
int osp_check_prs_disc(const char *dir);
int osp_check_ninja_bml_disc(const char *dir);
int osp_check_ninja_shapes_disc(const char *dir);
int osp_check_ninja_afs_disc(const char *dir);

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
    if (std::strcmp(argv[1], "adx") == 0)
        return osp_check_adx();
    if (std::strcmp(argv[1], "prs") == 0)
        return osp_check_prs();
    struct DiscCheck {
        const char *name;
        int (*check)(const char *dir);
    };
    static const DiscCheck disc_checks[] = {
        {"adx_disc", osp_check_adx_disc},
        {"prs_disc", osp_check_prs_disc},
        {"ninja_bml_disc", osp_check_ninja_bml_disc},
        {"ninja_shapes_disc", osp_check_ninja_shapes_disc},
        {"ninja_afs_disc", osp_check_ninja_afs_disc},
    };
    for (const DiscCheck &disc_check : disc_checks) {
        if (std::strcmp(argv[1], disc_check.name) != 0)
            continue;
        if (argc < 3) {
            std::fprintf(stderr, "osp_game_test: %s needs the disc's folder\n", argv[1]);
            return 2;
        }
        return disc_check.check(argv[2]);
    }
    std::fprintf(stderr, "osp_game_test: no check called %s\n", argv[1]);
    return 2;
}
