// osp_asm: each C fallback of the game's assembly called on fixed inputs (asm_test.h).
#include "asm_test.h"

int osp_asm::failures = 0;

int main() {
    osp_asm::test_musyx();
    osp_asm::test_matrix_stack();
    osp_asm::test_matrix_node();
    osp_asm::test_chunk();
    if (osp_asm::failures != 0) {
        std::printf("%d failed\n", osp_asm::failures);
        return 1;
    }
    std::printf("osp_asm: ok\n");
    return 0;
}
