// The matrix stack's node functions of pso/system/MatrixStack and matrix_apply_translation of pso/math/MatrixTranslate,
// on fixed inputs. Their values are worked from the assembly: a row of a 3x4 matrix times (x, y, z, w) is summed in
// pairs, ps0 = m2 * z + round(m0 * x) fused and ps1 = m3 * w + round(m1 * y) fused, then ps0 + ps1, so the inputs are
// small integers, where every order is exact, and a few chosen where the console's order shows.
#include "asm_test.h"

#include "pso/math/AngleLookup.h"
#include "pso/system/MatrixStack.h"
#include "pso/math/MatrixTranslate.h"

#include <cmath>

extern "C" {
extern uintptr_t current_matrix;
f32 normalize_vector(Vec *v);
}

namespace {

using osp_asm::exact;
using osp_asm::near;

float from_bits(uint32_t bits) {
    float f;
    std::memcpy(&f, &bits, sizeof f);
    return f;
}

void exact_matrix(const char *what, const float *got, const float (&want)[12]) {
    char name[96];
    for (int i = 0; i < 12; ++i) {
        std::snprintf(name, sizeof name, "%s [%d][%d]", what, i / 4, i % 4);
        exact(name, got[i], want[i]);
    }
}

// 1, 2, 3, 4 / 5, 6, 7, 8 / 9, 10, 11, 12.
const float kCounting[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};

// Row 0 sums 2^24 + 0 in ps0 and 1 * 1 + 1 = 2 in ps1, so a pair sum gives 2^24 + 2 where a sum from the left gives
// 2^24 (each + 1 a tie, to even). Row 1's ps0 is (1 + 2^-12)^2 - 1 fused, 2^-11 + 2^-24, which rounding the product
// first would make 2^-11. Row 2 is its w alone.
const float kOrder[12] = {0x1p24f, 1, 0, 1, -1, 0, 0x1.001p0f, 0, 0, 0, 0, 5};
const float kOrderPoint[3] = {1, 1, 0x1.001p0f};

void test_push_matrix() {
    float stack[36] = {};
    const uint32_t top[12] = {
        0x3f800000, 0xc0000000, 0x3f000000, 0x7149f2ca, // 1, -2, 0.5, 1e30
        0xc0500000, 0x00000001, 0x7f800001, 0x80000000, // -3.25, the least denormal, a signaling NaN, -0
        0x40e00000, 0x41000000, 0x80400000, 0x41400000, // 7, 8, a negative denormal, 12
    };
    std::memcpy(stack, top, sizeof top);
    current_matrix = reinterpret_cast<uintptr_t>(stack);

    exact("push_matrix result", static_cast<int64_t>(push_matrix()), 1);
    exact("push_matrix current_matrix", static_cast<int64_t>(current_matrix - reinterpret_cast<uintptr_t>(stack)),
          0x30);
    // psq_st through qr0 keeps every bit but a denormal's, which it stores as a zero of its sign.
    const float copy[12] = {
        1, -2, 0.5f, 1e30f, -3.25f, 0.0f, from_bits(0x7f800001), -0.0f, 7, 8, -0.0f, 12,
    };
    exact_matrix("push_matrix copy", stack + 12, copy);
    for (int i = 0; i < 12; ++i)
        exact("push_matrix source", static_cast<int64_t>(osp_asm::bits_of(stack[i])), static_cast<int64_t>(top[i]));
    for (int i = 24; i < 36; ++i)
        exact("push_matrix above", stack[i], 0.0f);

    // Again, from the copy.
    exact("push_matrix again", static_cast<int64_t>(push_matrix()), 1);
    exact("push_matrix again current_matrix",
          static_cast<int64_t>(current_matrix - reinterpret_cast<uintptr_t>(stack)), 0x60);
    exact_matrix("push_matrix again copy", stack + 24, copy);
}

void test_transforms() {
    float m[12];
    Vec out;
    std::memcpy(m, kCounting, sizeof m);
    current_matrix = reinterpret_cast<uintptr_t>(m);

    // (1, 2, 3, 1): 1 + 4 + 9 + 4 = 18, 5 + 12 + 21 + 8 = 46, 9 + 20 + 33 + 12 = 74.
    const f32 point[3] = {1, 2, 3};
    transform_point_by_current_matrix(point, &out);
    exact("transform_point x", out.x, 18.0f);
    exact("transform_point y", out.y, 46.0f);
    exact("transform_point z", out.z, 74.0f);

    // (1, 2, 3, 0): 1 + 4 + 9 = 14, 5 + 12 + 21 = 38, 9 + 20 + 33 = 62.
    const Vec v = {1, 2, 3};
    rotate_vector_by_current_matrix(&v, &out);
    exact("rotate_vector x", out.x, 14.0f);
    exact("rotate_vector y", out.y, 38.0f);
    exact("rotate_vector z", out.z, 62.0f);
    exact_matrix("transforms leave the matrix", m, kCounting);

    std::memcpy(m, kOrder, sizeof m);
    transform_point_by_current_matrix(kOrderPoint, &out);
    exact("transform_point pairs x", out.x, 0x1.000002p24f);
    exact("transform_point fused y", out.y, 0x1.0008p-11f);
    exact("transform_point z", out.z, 5.0f);

    // w = 0: row 0's ps1 is 1 * 0 + 1 = 1, and 2^24 + 1 is a tie, to even 2^24. Row 2 is +0 + +0.
    const Vec w0 = {1, 1, 0x1.001p0f};
    rotate_vector_by_current_matrix(&w0, &out);
    exact("rotate_vector tie x", out.x, 0x1p24f);
    exact("rotate_vector fused y", out.y, 0x1.0008p-11f);
    exact("rotate_vector z", out.z, 0.0f);
}

void test_translations() {
    float m[12];
    std::memcpy(m, kCounting, sizeof m);
    current_matrix = reinterpret_cast<uintptr_t>(m);

    // The translation column becomes each row times (1, 2, 3, 1); the rest is kept.
    const float translated[12] = {1, 2, 3, 18, 5, 6, 7, 46, 9, 10, 11, 74};
    const f32 v[3] = {1, 2, 3};
    post_translate_matrix(v);
    exact_matrix("post_translate_matrix", m, translated);
    exact("post_translate_matrix current_matrix", static_cast<int64_t>(current_matrix - reinterpret_cast<uintptr_t>(m)),
          0);

    std::memcpy(m, kOrder, sizeof m);
    post_translate_matrix(kOrderPoint);
    const float ordered[12] = {0x1p24f, 1, 0, 0x1.000002p24f, -1, 0, 0x1.001p0f, 0x1.0008p-11f, 0, 0, 0, 5};
    exact_matrix("post_translate_matrix order", m, ordered);

    // matrix_apply_translation takes the matrix and the point as arguments, and its w is Unit01's 1.
    float a[3][4];
    std::memcpy(a, kCounting, sizeof a);
    matrix_apply_translation(a, 1, 2, 3);
    exact_matrix("matrix_apply_translation", &a[0][0], translated);
    std::memcpy(a, kOrder, sizeof a);
    matrix_apply_translation(a, 1, 1, 0x1.001p0f);
    exact_matrix("matrix_apply_translation order", &a[0][0], ordered);
}

void test_scale() {
    float m[12];
    std::memcpy(m, kCounting, sizeof m);
    current_matrix = reinterpret_cast<uintptr_t>(m);

    // Columns 0, 1 and 2 times 2, 3 and 4; the translation is kept.
    const f32 s[3] = {2, 3, 4};
    scale_current_matrix(s);
    const float scaled[12] = {2, 6, 12, 4, 10, 18, 28, 8, 18, 30, 44, 12};
    exact_matrix("scale_current_matrix", m, scaled);

    // b = 1 + 2^-12 + 2^-23 scaled by 1 + 2^-12 is 1 + 2^-11 + 2^-23 + 2^-24 + 2^-35: ps_mul rounds it to nearest,
    // 1 + 2^-11 + 2^-22, and the z column's double fmul keeps it exact for psq_st to truncate, 1 + 2^-11 + 2^-23.
    const float b[12] = {0x1.001002p0f, 0x1.001002p0f, 0x1.001002p0f, 7, 1, 1, 1, 8, 9, 10, 11, 12};
    std::memcpy(m, b, sizeof m);
    const f32 t[3] = {0x1.001p0f, 0x1.001p0f, 0x1.001p0f};
    scale_current_matrix(t);
    const float rounded[12] = {
        0x1.002004p0f, 0x1.002004p0f, 0x1.002002p0f, 7,
        0x1.001p0f,    0x1.001p0f,    0x1.001p0f,    8,
        0x1.2012p3f,   0x1.4014p3f,   0x1.6016p3f,   12, // 9, 10 and 11 times 1 + 2^-12, exact
    };
    exact_matrix("scale_current_matrix rounding", m, rounded);
}

// Each nonzero angle's entry (s, c) turns every row (a, b, m) of the matrix's left 3x3, its translation kept:
//   ang[2], Z: (a c + b s, b c - a s, m);  ang[1], Y: (a c - m s, b, m c + a s);  ang[0], X: (a, b c + m s, m c - b s).
// zxy == 0 applies Z, Y, X; zxy != 0 Y, X, Z. An angle's entry is its low 16 bits; 0 is skipped. The entries are dyadic
// rather than a rotation's, so each lane is told apart and every product and sum is exact.
void test_rotate() {
    SinCosPair table[4] = {
        {NAN, NAN}, // never read: an angle of 0 is skipped
        {0.5f, 2.0f},
        {-1.0f, 0.5f},
        {0.25f, 1.5f},
    };
    sin_cos_table = table;
    float m[12];
    current_matrix = reinterpret_cast<uintptr_t>(m);

    // Entries 3, 2 and 1, the high halves ignored.
    const s32 ang[3] = {0x00030003, static_cast<s32>(0xffff0002), 0x7fff0001};

    // Row 0: Z (1, 2, 3) to (2 + 1, 4 - 0.5, 3) = (3, 3.5, 3); Y to (1.5 + 3, 3.5, 1.5 - 3) = (4.5, 3.5, -1.5);
    // X to (4.5, 5.25 - 0.375, -2.25 - 0.875) = (4.5, 4.875, -3.125). Rows 1 and 2 alike.
    std::memcpy(m, kCounting, sizeof m);
    rotate_matrix_by_node_angles(ang, 0);
    const float zyx[12] = {4.5f, 4.875f, -3.125f, 4, 13.5f, 11.875f, -16.625f, 8, 22.5f, 18.875f, -30.125f, 12};
    exact_matrix("rotate_matrix_by_node_angles z, y, x", m, zyx);

    // Row 0: Y (1, 2, 3) to (0.5 + 3, 2, 1.5 - 1) = (3.5, 2, 0.5); X to (3.5, 3 + 0.125, 0.75 - 0.5) = (3.5, 3.125,
    // 0.25); Z to (7 + 1.5625, 6.25 - 1.75, 0.25) = (8.5625, 4.5, 0.25). Rows 1 and 2 alike.
    std::memcpy(m, kCounting, sizeof m);
    rotate_matrix_by_node_angles(ang, 1);
    const float yxz[12] = {8.5625f, 4.5f, 0.25f, 4, 23.3125f, 12.5f, -3.75f, 8, 38.0625f, 20.5f, -7.75f, 12};
    exact_matrix("rotate_matrix_by_node_angles y, x, z", m, yxz);

    // Angles 0x10000 and 0, entry 0, are skipped; Z alone with entry 1: (a, b) to (2 a + b / 2, 2 b - a / 2).
    const s32 z_only[3] = {0x10000, 0, 0x20001};
    std::memcpy(m, kCounting, sizeof m);
    rotate_matrix_by_node_angles(z_only, 0);
    const float z[12] = {3, 3.5f, 3, 4, 13, 9.5f, 7, 8, 23, 15.5f, 11, 12};
    exact_matrix("rotate_matrix_by_node_angles z", m, z);
}

void test_normalize() {
    // (1, 2, 2) has length 3. The scale is frsqrte(9), within 1/4096 of 1/3, so each component is within 4096 ulps of
    // 1/3 or 2/3; the length is fres of that estimate, a second estimate, so within 8192 ulps of 3.
    Vec v = {1, 2, 2};
    const f32 length = normalize_vector(&v);
    near("normalize_vector length", length, 3.0f, 8192);
    near("normalize_vector x", v.x, 1.0f / 3.0f, 4096);
    near("normalize_vector y", v.y, 2.0f / 3.0f, 4096);
    near("normalize_vector z", v.z, 2.0f / 3.0f, 4096);
    // One estimate scales all three, and doubling is exact.
    exact("normalize_vector y = 2 x", v.y, 2 * v.x);
    exact("normalize_vector z = y", v.z, v.y);
}

} // namespace

void osp_asm::test_matrix_node() {
    const uintptr_t saved = current_matrix;
    test_push_matrix();
    test_transforms();
    test_translations();
    test_scale();
    test_rotate();
    test_normalize();
    current_matrix = saved;
}
