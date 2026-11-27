// The matrix stack's fallbacks (GinjaDrawUtil, SceneFog) and three vector helpers (MatrixTransforms, MatrixVector).
// Pushes, identities, reorders and table reads are exact; the arithmetic is checked against values worked from the
// assembly by hand, on inputs where each single rounding is exact or easy to follow.
#include "asm_test.h"

#include "pso/math/AngleLookup.h"
#include "pso/math/MatrixTransforms.h"
#include "pso/math/MatrixVector.h"
#include "pso/render/GinjaDrawUtil.h"
#include "pso/render/RenderSbssGlobals.h"
#include "pso/render/SceneFog.h"

namespace {

using osp_asm::exact;

// The stack: three 3x4 matrices of 0x30 bytes, as the console's pushes step through them.
float stack[3][12];

// A full table, so any angle's low 16 bits index it; the tests fill the entries they use.
SinCosPair table[0x10000];

float from_bits(uint32_t bits) {
    float f;
    std::memcpy(&f, &bits, sizeof f);
    return f;
}

void set(float* m, const float (&values)[12]) {
    for (int i = 0; i < 12; ++i)
        m[i] = values[i];
}

void expect(const char* what, const float* m, const float (&want)[12]) {
    char name[96];
    for (int i = 0; i < 12; ++i) {
        std::snprintf(name, sizeof name, "%s [%d][%d]", what, i / 4, i % 4);
        exact(name, m[i], want[i]);
    }
}

void expect_top(const char* what, const float* m) {
    exact(what, static_cast<int64_t>(reinterpret_cast<uintptr_t>(current_matrix)),
          static_cast<int64_t>(reinterpret_cast<uintptr_t>(m)));
}

const float identity[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
const float counting[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
// counting's 12 floats column by column.
const float counting_reordered[12] = {1, 5, 9, 2, 6, 10, 3, 7, 11, 4, 8, 12};
const float garbage[12] = {9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9};

void test_identities() {
    set(stack[0], garbage);
    current_matrix = reinterpret_cast<GC_Mtx *>(stack[0]);
    identity_current_matrix_ps();
    expect("identity_current_matrix_ps", stack[0], identity);
    expect_top("identity_current_matrix_ps top", stack[0]);

    set(stack[0], counting);
    set(stack[1], garbage);
    push_identity_matrix_ps();
    expect("push_identity_matrix_ps", stack[1], identity);
    expect("push_identity_matrix_ps old top", stack[0], counting);
    expect_top("push_identity_matrix_ps top", stack[1]);
}

void test_reorders() {
    set(stack[0], counting);
    current_matrix = reinterpret_cast<GC_Mtx *>(stack[0]);
    reorder_current_matrix_ps();
    expect("reorder_current_matrix_ps", stack[0], counting_reordered);
    expect_top("reorder_current_matrix_ps top", stack[0]);

    set(stack[0], counting);
    set(stack[1], garbage);
    push_reordered_matrix_ps();
    expect("push_reordered_matrix_ps", stack[1], counting_reordered);
    expect("push_reordered_matrix_ps old top", stack[0], counting);
    expect_top("push_reordered_matrix_ps top", stack[1]);
}

void test_translate() {
    // Each row's m3 becomes (m0 * x + m2 * z) + (m1 * y + m3 * 1): ps_mul, ps_madd, then ps_sum0 adds the lanes.
    // Row 0: (0.5 + 6) + (0.5 + 4) = 11; row 1: (2.5 + 14) + (1.5 + 8) = 26; row 2: (4.5 + 22) + (2.5 + 12) = 41.
    set(stack[0], counting);
    current_matrix = reinterpret_cast<GC_Mtx *>(stack[0]);
    translate_current_matrix_ps(0.5f, 0.25f, 2.0f);
    expect("translate_current_matrix_ps", stack[0], {1, 2, 3, 11, 5, 6, 7, 26, 9, 10, 11, 41});
    expect_top("translate_current_matrix_ps top", stack[0]);

    // The lanes' order shows. x = 2^24, y = 1, z = 0. Row 0, all ones: (2^24 + 0) + (1 + 1) = 2^24 + 2, where adding
    // left to right would round 2^24 + 1 to 2^24 twice. Row 1, {0, 1, 0, 0.5}: (0 + 0) + (1 + 0.5) = 1.5. Row 2,
    // {2, 0, 0, -1}: (2^25 + 0) + (0 + -1) = 2^25 - 1, a tie between 2^25 - 2 and 2^25, to the even 2^25.
    set(stack[0], {1, 1, 1, 1, 0, 1, 0, 0.5f, 2, 0, 0, -1});
    translate_current_matrix_ps(16777216.0f, 1.0f, 0.0f);
    expect("translate_current_matrix_ps lanes", stack[0],
           {1, 1, 1, 16777218.0f, 0, 1, 0, 1.5f, 2, 0, 0, 33554432.0f});

    // ps_madd's fused add. Row 0, {1, 0, 1 - 2^-15, 0}, x = 1 + 2^-23, z = 2^-24 * (1 + 2^-15): m2 * z is
    // 2^-24 * (1 - 2^-30) exactly, so (1 + 2^-23) + 2^-24 - 2^-54 lies just under the tie and rounds down to
    // 1 + 2^-23 (0x3F800001); m2 * z rounded first would be 2^-24, a tie, to the even 1 + 2^-22. The other lane is
    // 0 * y + 0 = 0. Rows 1 and 2, {0, 0, 0, m3}: (0 + 0) + (0 + m3) = m3.
    const float m02 = from_bits(0x3F7FFE00), x = from_bits(0x3F800001), z = from_bits(0x33800100);
    set(stack[0], {1, 0, m02, 0, 0, 0, 0, 5, 0, 0, 0, -2});
    translate_current_matrix_ps(x, 1.0f, z);
    expect("translate_current_matrix_ps fused", stack[0], {1, 0, m02, from_bits(0x3F800001), 0, 0, 0, 5, 0, 0, 0, -2});
}

void test_sin_cos() {
    sin_cos_table = table;

    // clrlslwi r6, r3, 16, 3: the angle's low 16 bits index the 8-byte pairs.
    table[0x1234] = {0.25f, -0.875f};
    exact("lookup_sin_cos 0x1234", lookup_sin_cos(0x1234), 0.25f);
    exact("lookup_sin_cos 0x51234", lookup_sin_cos(0x51234), 0.25f);
    exact("lookup_sin_cos -0xEDCC", lookup_sin_cos(-0xEDCC), 0.25f);

    // With f9 = (s, c) and f8 = (c, -s), each row's (m1, m2) becomes (s * m2 + c * m1, c * m2 + -s * m1), the
    // products by f8 rounded first (ps_muls0) and the rest fused (ps_madds1). s = 0.25, c = -0.875.
    // Row 0, (1, 0): (c, -s) = (-0.875, -0.25), the cosine and the negated sine as read.
    // Row 1, (2, 4): (1 + -1.75, -3.5 + -0.5) = (-0.75, -4).
    // Row 2, (-3, 8): (2 + 2.625, -7 + 0.75) = (4.625, -6.25).
    set(stack[0], {7, 1, 0, 9, 3, 2, 4, 5, 6, -3, 8, 10});
    current_matrix = reinterpret_cast<GC_Mtx *>(stack[0]);
    rotate_current_matrix_x_ps(0x1234);
    expect("rotate_current_matrix_x_ps", stack[0], {7, -0.875f, -0.25f, 9, 3, -0.75f, -4, 5, 6, 4.625f, -6.25f, 10});
    expect_top("rotate_current_matrix_x_ps top", stack[0]);

    // The product rounded before the fused add. s = 2^-12, c = 1 + 2^-12 (bits 0x3F800800), angle -0xFEDD, which is
    // 0x0123 in its low 16 bits. Row 0, (1 + 2^-12, 2^-12): c * m1 = 1 + 2^-11 + 2^-24 rounds, a tie, to the even
    // 1 + 2^-11; then + s * m2 = 2^-24 is a tie again, so 1 + 2^-11 (0x3F801000), where the exact sum would be
    // 1 + 2^-11 + 2^-23. The other lane: -s * m1 = -(2^-12 + 2^-24) is exact and c * m2 cancels it to +0.
    // Row 1, (1, 0): (c, -s). Row 2, (0, 0): (0 + 0, 0 + -0) = (+0, +0).
    const float s = from_bits(0x39800000), c = from_bits(0x3F800800);
    table[0x0123] = {s, c};
    set(stack[0], {0, c, s, 0, 0, 1, 0, 0, 0, 0, 0, 0});
    rotate_current_matrix_x_ps(-0xFEDD);
    expect("rotate_current_matrix_x_ps rounding", stack[0], {0, from_bits(0x3F801000), 0, 0, 0, c, -s, 0, 0, 0, 0, 0});

    // ps_madds1's fused add. s = 1 - 2^-15 (0x3F7FFE00), c = 1, angle 0x18000. Row 0, (1 + 2^-23, 2^-24 * (1 + 2^-15)):
    // s * m2 = 2^-24 * (1 - 2^-30) exactly, and (1 + 2^-23) + 2^-24 - 2^-54 rounds down to 1 + 2^-23 (0x3F800001),
    // where s * m2 rounded first would tie up to 1 + 2^-22. The other lane: -s * m1 = -(1 - 2^-15 + 2^-23 - 2^-38)
    // rounds to -(1 - 2^-15 + 2^-23); adding c * m2 = 2^-24 + 2^-39 gives -(1 - 2^-15 + 2^-24 - 2^-39), which rounds
    // to -(1 - 2^-15 + 2^-24), 0xBF7FFE01. Rows 1 and 2, (0, 0): (+0, +0).
    const float s2 = from_bits(0x3F7FFE00), m1 = from_bits(0x3F800001), m2 = from_bits(0x33800100);
    table[0x8000] = {s2, 1.0f};
    set(stack[0], {0, m1, m2, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    rotate_current_matrix_x_ps(0x18000);
    expect("rotate_current_matrix_x_ps fused", stack[0],
           {0, from_bits(0x3F800001), from_bits(0xBF7FFE01), 0, 0, 0, 0, 0, 0, 0, 0, 0});
}

void test_vectors() {
    Vec v = {5, 7.5f, -1};
    const Vec sub = {1, 0.5f, 2};
    // r3 is never written, so the result is v.
    exact("subtract_vector result", static_cast<int64_t>(subtract_vector(&v, &sub) == &v), 1);
    exact("subtract_vector x", v.x, 4.0f);
    exact("subtract_vector y", v.y, 7.0f);
    exact("subtract_vector z", v.z, -3.0f);

    // 3^2 + 4^2 + 0^2 = 25, exact. frsqrte(25): 25 is 1.5625 * 2^4, so the exponent 2^-3 and, with the exponent's
    // low bit, index 0xC800: entry 25 {0x2665000, -0x3fa} at step 0 gives the fraction 0x2665000 / 2^26.
    // fres of that: exponent 2^2, index 0x4CCA: entry 19 {0x209e00, 0x18b} at step 202 gives 0x209e00 -
    // (0x18b * 202 + 1) / 2 = 0x200229, so 4 * (1 + 0x200229 / 2^23), bits 0x40A00229, 5.00026369.
    const Vec length = {3, 4, 0};
    exact("vector_length {3, 4, 0}", vector_length(&length), from_bits(0x40A00229));

    float m[3][4];
    set(&m[0][0], garbage);
    matrix_identity(m);
    expect("matrix_identity", &m[0][0], identity);
}

} // namespace

void osp_asm::test_matrix_stack() {
    test_identities();
    test_reorders();
    test_translate();
    test_sin_cos();
    test_vectors();
}
