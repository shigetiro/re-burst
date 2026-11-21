// osp_asm's checks (sonarlib's docs/steps/pso-7a.md, Tests): the C fallbacks of the game's assembly, called on fixed
// inputs. Exact where the result is exact; otherwise against values worked from the assembly by hand.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace osp_asm {

extern int failures;

inline uint32_t bits_of(float x) {
    uint32_t bits;
    std::memcpy(&bits, &x, sizeof bits);
    return bits;
}

inline uint64_t bits_of(double x) {
    uint64_t bits;
    std::memcpy(&bits, &x, sizeof bits);
    return bits;
}

inline void fail(const char* what, double got, double want) {
    ++failures;
    std::printf("%s: %a, not %a\n", what, got, want);
}

// The same bits.
inline void exact(const char* what, float got, float want) {
    if (bits_of(got) != bits_of(want))
        fail(what, got, want);
}

inline void exact(const char* what, double got, double want) {
    if (bits_of(got) != bits_of(want))
        fail(what, got, want);
}

inline void exact(const char* what, int64_t got, int64_t want) {
    if (got != want) {
        ++failures;
        std::printf("%s: %lld, not %lld\n", what, static_cast<long long>(got), static_cast<long long>(want));
    }
}

// Within ulps units in the last place of a float.
inline void near(const char* what, float got, float want, uint32_t ulps) {
    const int64_t a = bits_of(got), b = bits_of(want);
    if ((got < 0) != (want < 0) || (a > b ? a - b : b - a) > ulps)
        fail(what, got, want);
}

// Each group's checks, one file each.
void test_musyx();
void test_matrix_stack();
void test_matrix_node();
void test_chunk();

} // namespace osp_asm
