// The chunk group's fallbacks: the color converters, the sine table's lookups, the vec3 functions and the chunk
// models' two vertex transforms, each against values worked from its assembly by hand.
#include "asm_test.h"

#include "types.h"
#include "pso/camera/TCameraCtrl_803D6538.h"
#include "pso/render/ChunkVertexJob.h"
#include "pso/system/MatrixOps.h"
#include "pso/system/NinjaTypes.h"
#include "pso/unk/text_803D853C.h"
#include <dolphin/gx/GXStruct.h>

#include <cstdio>

// data.cpp's stand-in, as it defines it. pso/math/AngleLookup.h declares it a SinCosPair *, which can't share a file
// with that, so the lookups are declared here as the header declares them.
extern "C" {
extern uintptr_t sin_cos_table;
f32 sin_table_lookup(s32 angle);
f32 cos_table_lookup(s32 angle);
}

// text_803E2F28.cpp's own, which no header declares.
struct ReorderedMatrix_803E3390;
extern "C" {
void transform_chunk_vertices_weighted(ChunkVertexJob *job, ReorderedMatrix_803E3390 *matrix, u32 accumulate);
void transform_chunk_vertices_pos_normal(ChunkVertexJob *job, ReorderedMatrix_803E3390 *matrix);
}

namespace {

using osp_asm::exact;
using osp_asm::near;

void exact_byte(const char *what, u8 got, int want) { exact(what, static_cast<int64_t>(got), want); }

// GQR1 is 0x08040804, u8 with a scale of 8: a store multiplies by 256, clamps to 0..255 and truncates; a load
// divides by 256. NJS_ARGB is a, r, g, b; GXColor r, g, b, a.
void test_colors() {
    NJS_ARGB argb = {0.0f, 255.0f / 256.0f, 0.5f, 1.0f};
    GXColor rgba = {7, 7, 7, 7};
    convert_color_f32_to_u8(&argb, &rgba);
    exact_byte("f32_to_u8 r", rgba.r, 255); // 255/256 * 256
    exact_byte("f32_to_u8 g", rgba.g, 128); // halfway: 0.5 * 256
    exact_byte("f32_to_u8 b", rgba.b, 255); // 1.0 * 256 = 256, past 255: clamped
    exact_byte("f32_to_u8 a", rgba.a, 0);

    argb = {-0.5f, 2.0f, 0.1f, 0.4999f};
    convert_color_f32_to_u8(&argb, &rgba);
    exact_byte("f32_to_u8 r past 255", rgba.r, 255); // 512, clamped
    exact_byte("f32_to_u8 g truncated", rgba.g, 25); // 0.1f is 0x3DCCCCCD, times 256 25.6000004: truncated
    exact_byte("f32_to_u8 b truncated", rgba.b, 127); // 0.4999f times 256 is 127.9744: truncated, not rounded
    exact_byte("f32_to_u8 a negative", rgba.a, 0);   // -128, clamped

    rgba = {255, 128, 1, 0};
    argb = {9.0f, 9.0f, 9.0f, 9.0f};
    convert_color_u8_to_f32(&rgba, &argb);
    exact("u8_to_f32 a", argb.a, 0.0f);
    exact("u8_to_f32 r", argb.r, 0.99609375f); // 255/256: not 1.0
    exact("u8_to_f32 g", argb.g, 0.5f);        // 128/256
    exact("u8_to_f32 b", argb.b, 0.00390625f); // 1/256

    rgba = {0, 255, 128, 255};
    convert_color_u8_to_f32(&rgba, &argb);
    exact("u8_to_f32 a 255", argb.a, 0.99609375f);
    exact("u8_to_f32 r 0", argb.r, 0.0f);
    exact("u8_to_f32 g 255", argb.g, 0.99609375f);
    exact("u8_to_f32 b 128", argb.b, 0.5f);
}

// 0x10000 {sin, cos} pairs: the sine of entry i is i and its cosine -i - 0.5, both exact as singles.
float sin_cos_pairs[0x10000 * 2];

void test_sin_cos() {
    for (int i = 0; i < 0x10000; ++i) {
        sin_cos_pairs[2 * i] = static_cast<float>(i);
        sin_cos_pairs[2 * i + 1] = -static_cast<float>(i) - 0.5f;
    }
    sin_cos_pairs[2 * 5] = -0.0f;
    sin_cos_table = reinterpret_cast<uintptr_t>(sin_cos_pairs);

    exact("sin 3", sin_table_lookup(3), 3.0f);
    exact("cos 3", cos_table_lookup(3), -3.5f);
    exact("sin 5", sin_table_lookup(5), -0.0f);                   // the sign kept
    exact("sin 0x12345", sin_table_lookup(0x12345), 9029.0f);     // the low 16 bits, 0x2345
    exact("sin 0x10000", sin_table_lookup(0x10000), 0.0f);        // entry 0
    exact("cos -1", cos_table_lookup(-1), -65535.5f);             // entry 0xFFFF
    exact("cos 0x7FFFFFFF", cos_table_lookup(0x7FFFFFFF), -65535.5f);
}

void test_vec3() {
    // ps_add of each lane, rounded to single.
    Vec v = {1.0f, 2.0f, 3.0f};
    Vec s = {0.5f, 0.25f, -3.0f};
    vec3_add_to(&v, &s);
    exact("add x", v.x, 1.5f);
    exact("add y", v.y, 2.25f);
    exact("add z", v.z, 0.0f); // 3 + -3 is +0
    // 1 + 2^-24 is a tie that rounds to even, 1; 1 + 2^-23 + 2^-24 a tie that rounds to even, 1 + 2^-22.
    v = {1.0f, 0x1.000002p0f, 0.0f};
    s = {0x1p-24f, 0x1p-24f, 0.0f};
    vec3_add_to(&v, &s);
    exact("add x tie", v.x, 1.0f);
    exact("add y tie", v.y, 0x1.000004p0f);
    exact("add z zero", v.z, 0.0f);

    // fmuls, then two fmadds.
    Vec a = {1.0f, 2.0f, 3.0f};
    Vec b = {4.0f, 5.0f, 6.0f};
    exact("dot", vec3_dot(&a, &b), 32.0f); // 4 + 10 + 18
    // x*x = 1 + 2^-11 + 2^-24 rounds to 1 + 2^-11 (a tie, to even) in fmuls; the last fmadds is fused, so z*z less
    // it leaves -2^-24, where exact arithmetic gives 0.
    a = {0x1.001p0f, 0.0f, 0x1.001p0f};
    b = {0x1.001p0f, 0.0f, -0x1.001p0f};
    exact("dot fused", vec3_dot(&a, &b), -0x1p-24f);

    // (1, 2, 3) x (4, 5, 6) = (2*6 - 3*5, 3*4 - 1*6, 1*5 - 2*4); the length is two estimates of about 12 bits each,
    // within 2^-11 of sqrt(54) = 7.3484692, under 2^13 ulps.
    Vec out = {9.0f, 9.0f, 9.0f};
    a = {1.0f, 2.0f, 3.0f};
    b = {4.0f, 5.0f, 6.0f};
    near("cross length", vec3_cross(&a, &b, &out), 7.34846923f, 1u << 13);
    exact("cross x", out.x, -3.0f);
    exact("cross y", out.y, 6.0f);
    exact("cross z", out.z, -3.0f);
    // Parallel vectors: x = a.y*b.z - fmuls(b.y, a.z), fused, is 2^-24 where exact arithmetic gives 0 (as for the
    // dot product above); the length is about 2^-24.
    a = {0.0f, 0x1.001p0f, 0x1.001p0f};
    b = {0.0f, 0x1.001p0f, 0x1.001p0f};
    near("cross length small", vec3_cross(&a, &b, &out), 0x1p-24f, 1u << 13);
    exact("cross x fused", out.x, 0x1p-24f);
    exact("cross y zero", out.y, 0.0f);
    exact("cross z zero", out.z, 0.0f);
}

// The current 3x4 in reorder_current_matrix_ps's pairs: (m00, m10) (m20, m01) (m11, m21) (m02, m12) (m22, m03)
// (m13, m23), for rows (1 2 3 | 10), (4 5 6 | 20), (7 8 9 | 30). A position is ((m0 x + m3) + m1 y) + m2 z and a
// normal (m0 nx + m1 ny) + m2 nz, each step a fused multiply-add rounded to single.
const float reordered[12] = {1, 4, 7, 2, 5, 8, 3, 6, 9, 10, 20, 30};

// An output vertex: position, normal and two pad words, which the transforms leave alone.
void check_out(const char *what, const float *slot, float x, float y, float z, float nx, float ny, float nz) {
    const float want[8] = {x, y, z, nx, ny, nz, 99.0f, 99.0f};
    for (int i = 0; i < 8; ++i) {
        char name[64];
        std::snprintf(name, sizeof name, "%s[%d]", what, i);
        exact(name, slot[i], want[i]);
    }
}

void fill(float *p, int n, float x) {
    for (int i = 0; i < n; ++i)
        p[i] = x;
}

// (16777215, 1, 0) rounds: x is 16777215 + 10 = 2^24 + 9, a tie, to 2^24 + 8, then + 2 is 16777226 (exact arithmetic
// gives 16777227, a tie to 16777228); y is 4 * 16777215 + 20 = 67108880, + 5 = 2^26 + 21 to 67108888; z is
// 7 * 16777215 + 30 = 117440535 to 117440536, + 8 = 117440544.
void test_pos_normal() {
    // Three records and the one after, which the pipeline reads.
    float in[4 * 6] = {
        1.0f, 2.0f, 3.0f, 1.0f, 0.0f, 0.0f,
        0.5f, -1.0f, 2.0f, 0.0f, 1.0f, -1.0f,
        16777215.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f,
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    };
    float out[3 * 8];
    fill(out, 3 * 8, 99.0f);
    ChunkVertexJob job = {reinterpret_cast<u8 *>(out), reinterpret_cast<u8 *>(in), 3};
    transform_chunk_vertices_pos_normal(&job, (ReorderedMatrix_803E3390 *)reordered);
    // 1 + 10 + 4 + 9, 4 + 20 + 10 + 18, 7 + 30 + 16 + 27; the normal is column 0.
    check_out("pos_normal 0", out + 0, 24.0f, 52.0f, 80.0f, 1.0f, 4.0f, 7.0f);
    // 0.5 + 10 - 2 + 6, 2 + 20 - 5 + 12, 3.5 + 30 - 8 + 18; the normal is column 1 less column 2.
    check_out("pos_normal 1", out + 8, 14.5f, 29.0f, 43.5f, -1.0f, -1.0f, -1.0f);
    check_out("pos_normal 2", out + 16, 16777226.0f, 67108888.0f, 117440544.0f, 3.0f, 6.0f, 9.0f);

    // One record: the loop not entered. The origin gives the translation; the normal is column 2.
    float one[2 * 6] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    fill(out, 8, 99.0f);
    job = {reinterpret_cast<u8 *>(out), reinterpret_cast<u8 *>(one), 1};
    transform_chunk_vertices_pos_normal(&job, (ReorderedMatrix_803E3390 *)reordered);
    check_out("pos_normal one", out, 10.0f, 20.0f, 30.0f, 3.0f, 6.0f, 9.0f);
}

// A weighted record: position, normal, the weight in s16 8.8 (GQR1 0x08070807) and the output's index.
struct WeightedRecord {
    float v[6];
    int16_t weight;
    uint16_t index;
};
static_assert(sizeof(WeightedRecord) == 0x1c, "a weighted record is 0x1c bytes");

void test_weighted() {
    float out[5 * 8];
    fill(out, 5 * 8, 99.0f);

    // Stored: each transformed vertex times its weight.
    WeightedRecord a[5] = {
        {{1.0f, 2.0f, 3.0f, 1.0f, 0.0f, 0.0f}, 0x100, 2},      // 1.0
        {{0.5f, -1.0f, 2.0f, 0.0f, 1.0f, -1.0f}, 0x80, 0},     // 0.5
        {{-8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}, -0x40, 3},     // -0.25
        {{16777215.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, 0xc0, 4}, // 0.75
        {},                                                   // read by the pipeline
    };
    ChunkVertexJob job = {reinterpret_cast<u8 *>(out), reinterpret_cast<u8 *>(a), 4};
    transform_chunk_vertices_weighted(&job, (ReorderedMatrix_803E3390 *)reordered, 0);
    // (14.5, 29, 43.5 | -1, -1, -1) times 0.5.
    check_out("weighted 0", out + 0, 7.25f, 14.5f, 21.75f, -0.5f, -0.5f, -0.5f);
    check_out("weighted 1 untouched", out + 8, 99.0f, 99.0f, 99.0f, 99.0f, 99.0f, 99.0f);
    check_out("weighted 2", out + 16, 24.0f, 52.0f, 80.0f, 1.0f, 4.0f, 7.0f);
    // (-8 + 10, -32 + 20, -56 + 30 | 3, 6, 9) times -0.25.
    check_out("weighted 3", out + 24, -0.5f, 3.0f, 6.5f, -0.75f, -1.5f, -2.25f);
    // (16777226, 67108888, 117440544) as for pos_normal, times 0.75: 12582919.5, a tie, to 12582920; 50331666, a tie
    // between multiples of 4, to 50331664; 88080408 exact.
    check_out("weighted 4", out + 32, 12582920.0f, 50331664.0f, 88080408.0f, 2.25f, 4.5f, 6.75f);

    // Accumulated: each transformed vertex times its weight plus the output, fused. Twice in a row to slot 0, which
    // the loop stores before it loads.
    WeightedRecord b[4] = {
        {{1.0f, 2.0f, 3.0f, 1.0f, 0.0f, 0.0f}, 0x40, 0},       // 0.25
        {{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}, 0x100, 0},      // 1.0
        {{16777215.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f}, 0xc0, 3}, // 0.75
        {},
    };
    job = {reinterpret_cast<u8 *>(out), reinterpret_cast<u8 *>(b), 3};
    transform_chunk_vertices_weighted(&job, (ReorderedMatrix_803E3390 *)reordered, 1);
    // (7.25, 14.5, 21.75 | -0.5 x3) + (24, 52, 80 | 1, 4, 7) * 0.25 + (10, 20, 30 | 3, 6, 9).
    check_out("accumulated 0", out + 0, 23.25f, 47.5f, 71.75f, 2.75f, 6.5f, 10.25f);
    check_out("accumulated 1 untouched", out + 8, 99.0f, 99.0f, 99.0f, 99.0f, 99.0f, 99.0f);
    check_out("accumulated 2 untouched", out + 16, 24.0f, 52.0f, 80.0f, 1.0f, 4.0f, 7.0f);
    // 16777226 * 0.75 - 0.5 fused is 12582919 (rounding the product first gives 12582920); 50331666 + 3 = 50331669
    // to 50331668; 88080408 + 6.5 = 88080414.5 to 88080416. The normal is 0: the output's.
    check_out("accumulated 3", out + 24, 12582919.0f, 50331668.0f, 88080416.0f, -0.75f, -1.5f, -2.25f);
    check_out("accumulated 4 untouched", out + 32, 12582920.0f, 50331664.0f, 88080408.0f, 2.25f, 4.5f, 6.75f);

    // One record each way: the loops not entered.
    WeightedRecord c[2] = {{{1.0f, 2.0f, 3.0f, 1.0f, 0.0f, 0.0f}, 0x100, 1}, {}};
    job = {reinterpret_cast<u8 *>(out), reinterpret_cast<u8 *>(c), 1};
    transform_chunk_vertices_weighted(&job, (ReorderedMatrix_803E3390 *)reordered, 0);
    check_out("weighted one", out + 8, 24.0f, 52.0f, 80.0f, 1.0f, 4.0f, 7.0f);
    WeightedRecord d[2] = {{{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}, 0x100, 1}, {}};
    job = {reinterpret_cast<u8 *>(out), reinterpret_cast<u8 *>(d), 1};
    transform_chunk_vertices_weighted(&job, (ReorderedMatrix_803E3390 *)reordered, 1);
    // (24, 52, 80 | 1, 4, 7) + (10, 20, 30 | 3, 6, 9).
    check_out("accumulated one", out + 8, 34.0f, 72.0f, 110.0f, 4.0f, 10.0f, 16.0f);
}

} // namespace

void osp_asm::test_chunk() {
    test_colors();
    test_sin_cos();
    test_vec3();
    test_pos_normal();
    test_weighted();
}
