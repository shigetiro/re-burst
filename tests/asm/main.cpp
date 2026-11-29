// preburst_asm: each C fallback of the game's assembly called on fixed inputs (asm_test.h).
#include "asm_test.h"

int preburst_asm::failures = 0;

int main() {
    preburst_asm::test_musyx();
    preburst_asm::test_matrix_stack();
    preburst_asm::test_matrix_node();
    preburst_asm::test_chunk();
    if (preburst_asm::failures != 0) {
        std::printf("%d failed\n", preburst_asm::failures);
        return 1;
    }
    std::printf("preburst_asm: ok\n");
    return 0;
}
