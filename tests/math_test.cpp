// pre:burst's math: the game's own MSL, preburst_libm, through the SDK's <libc/math.h> as the game's code includes it,
// with sonar/legacy/libm.h forced in by sonar::legacy. The host's long double functions, which the header does not
// rename, give the results to compare with.
#include <libc/math.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace {

int failures = 0;

uint64_t bits_of(double x) {
    uint64_t bits;
    std::memcpy(&bits, &x, sizeof bits);
    return bits;
}

uint32_t bits_of(float x) {
    uint32_t bits;
    std::memcpy(&bits, &x, sizeof bits);
    return bits;
}

void fail(const char* what, double got, double want) {
    ++failures;
    std::printf("%s: %a, not %a\n", what, got, want);
}

// The same bits: the functions that only move bits, which read a double's words in the host's order.
void exact(const char* what, double got, double want) {
    if (bits_of(got) != bits_of(want))
        fail(what, got, want);
}

void exact(const char* what, float got, float want) {
    if (bits_of(got) != bits_of(want))
        fail(what, got, want);
}

// Within 2 units in the last place of the host's long double result, rounded.
template <typename T>
void close_to(const char* what, T got, long double want) {
    const T rounded = static_cast<T>(want);
    const auto a = static_cast<int64_t>(bits_of(got));
    const auto b = static_cast<int64_t>(bits_of(rounded));
    if ((got < 0) != (rounded < 0) || (a > b ? a - b : b - a) > 2)
        fail(what, static_cast<double>(got), static_cast<double>(rounded));
}

} // namespace

int main() {
    exact("floor(2.5)", floor(2.5), 2.0);
    exact("floor(-2.5)", floor(-2.5), -3.0);
    exact("floor(-0.0)", floor(-0.0), -0.0);
    exact("floor(1e300)", floor(1.0e300), 1.0e300);
    exact("ceil(2.1)", ceil(2.1), 3.0);
    exact("ceil(-2.1)", ceil(-2.1), -2.0);
    exact("fabs(-3.5)", fabs(-3.5), 3.5);
    exact("copysign(3, -1)", copysign(3.0, -1.0), -3.0);
    exact("copysign(-3, 0)", copysign(-3.0, 0.0), 3.0);
    int exponent = 0;
    exact("frexp(48)", frexp(48.0, &exponent), 0.75);
    if (exponent != 6) {
        ++failures;
        std::printf("frexp(48)'s exponent: %d, not 6\n", exponent);
    }
    exact("ldexp(0.75, 6)", ldexp(0.75, 6), 48.0);
    exact("ldexp(1, -1074)", ldexp(1.0, -1074), 0x1p-1074);
    double whole = 0.0;
    exact("modf(-3.75)", modf(-3.75, &whole), -0.75);
    exact("modf(-3.75)'s whole", whole, -3.0);
    exact("nextafter(1, 2)", nextafter(1.0, 2.0), 0x1.0000000000001p0);
    exact("nextafter(0, -1)", nextafter(0.0, -1.0), -0x1p-1074);

    for (const double x : {0.5, 1.0, -2.0, 3.0, 10.0, 100.0}) {
        close_to("sin", sin(x), sinl(x));
        close_to("cos", cos(x), cosl(x));
        close_to("tan", tan(x), tanl(x));
    }
    // Large argument range reduction: compare against exact values, since MinGW's x87 sinl/cosl/tanl use a 66-bit pi.
    close_to("sin(1e6)", sin(1.0e6), -0x1.6664b2568d867p-2L);
    close_to("cos(1e6)", cos(1.0e6), 0x1.df9df9906d32cp-1L);
    close_to("tan(1e6)", tan(1.0e6), -0x1.7e9768ab734c0p-2L);
    for (const double x : {0.3, 1.0, -5.0, 1.0e10})
        close_to("atan", atan(x), atanl(x));
    close_to("atan2(1, 2)", atan2(1.0, 2.0), atan2l(1.0L, 2.0L));
    close_to("atan2(-1, -2)", atan2(-1.0, -2.0), atan2l(-1.0L, -2.0L));
    close_to("atan2(3, -0.5)", atan2(3.0, -0.5), atan2l(3.0L, -0.5L));
    for (const double x : {0.3, -0.7, 0.99}) {
        close_to("acos", acos(x), acosl(x));
        close_to("asin", asin(x), asinl(x));
    }
    for (const double x : {0.5, 2.0, 10.0, 1.0e-5, 12345.678})
        close_to("log", log(x), logl(x));
    close_to("pow(2, 0.5)", pow(2.0, 0.5), powl(2.0L, 0.5L));
    close_to("pow(10, -3)", pow(10.0, -3.0), powl(10.0L, -3.0L));
    close_to("pow(1.5, 7.25)", pow(1.5, 7.25), powl(1.5L, 7.25L));
    // The double nearest 0.9, not the long double: 100 powers apart, they differ by about 20 units.
    close_to("pow(0.9, 100)", pow(0.9, 100.0), powl(0.9, 100.0L));

    // MSL's float forms, and the SDK's inline sqrtf and sqrt, which refine the console's frsqrte estimate.
    close_to("sinf(0.5)", sinf(0.5f), sinl(0.5L));
    close_to("cosf(2)", cosf(2.0f), cosl(2.0L));
    close_to("tanf(1)", tanf(1.0f), tanl(1.0L));
    close_to("powf(2, 0.5)", powf(2.0f, 0.5f), powl(2.0L, 0.5L));
    exact("floorf(-2.5)", floorf(-2.5f), -3.0f);
    close_to("sqrtf(2)", sqrtf(2.0f), sqrtl(2.0L));
    close_to("sqrt(9) on float", sqrt(9.0f), 3.0L);
    exact("sqrtf(0)", sqrtf(0.0f), 0.0f);

    // Out of range, acos returns MSL's NaN, the console's 0x7FFFFFFF as a double, not the host's.
    if (bits_of(acos(2.0)) != 0x7FFFFFFFE0000000u) {
        ++failures;
        std::printf("acos(2): 0x%016llx, not MSL's NaN 0x7FFFFFFFE0000000\n",
                    static_cast<unsigned long long>(bits_of(acos(2.0))));
    }

    if (failures != 0) {
        std::printf("preburst_math: %d failed\n", failures);
        return 1;
    }
    std::printf("preburst_math: passed\n");
    return 0;
}
