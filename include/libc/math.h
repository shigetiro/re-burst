// sonar-shadow: portability
// The SDK's math.h on the host. sonar/legacy/libm.h, included first, gives the functions MSL's names and the host's own
// macros, which this header replaces with the SDK's:
// - the host's NAN, HUGE_VALF, INFINITY, FP_* constants, fpclassify, isfinite, fabs and fabsf are undefined first;
// - in C++ the declarations without bodies have C linkage, as the game's objects call them on the console;
// - sqrtf, sqrt and fmodf are inline in C++ and static inline in C, where CodeWarrior's extern inline would define
//   them in each unit; in C the SDK's float sqrt replaces the host compiler's built-in double one without a warning;
// - __fpclassifyf and __fpclassifyd return int, as MSL defines them, where long is wider on the host;
// - #pragma cplusplus, which the host's compilers do not know, is gone.
#ifndef PREBURST_LIBC_MATH_H
#define PREBURST_LIBC_MATH_H

#if defined(__cplusplus) && !defined(SONAR_LEGACY_LIBM_H)
// Host C++ tools (such as preburst-import) include decomp headers for struct layouts without sonar::legacy's math
// renames; use the host's C++ math headers directly so inline sqrt/sqrtf/fmodf never collide with libc++'s
// `using std::__math::sqrt`.
#include <cmath>
#include <math.h>
#else

#undef NAN
#undef HUGE_VALF
#undef INFINITY
#define NAN       (0.0f / 0.0f)
#define HUGE_VALF (1.0f / 0.0f)
#define INFINITY  (1.0f / 0.0f)

#ifdef __cplusplus
extern "C" {
#endif

double fabs(double x);
double sin(double x);
double cos(double x);

float sinf(float x);
float cosf(float x);
float tanf(float x);
float acosf(float x);
float powf(float x, float y);

double ldexp(double x, int exp);

double scalbn(double x, int n);

double copysign(double x, double y);

double floor(double x);

#ifdef __cplusplus
}
#define PREBURST_MATH_INLINE inline
#else
#define PREBURST_MATH_INLINE static inline
#endif

#ifdef PSO_SDK_COMPACT_MATH
#define PSO_MATH_LOCAL_CONST const
#else
#define PSO_MATH_LOCAL_CONST static const
#endif

PREBURST_MATH_INLINE float sqrtf(float x)
{
    PSO_MATH_LOCAL_CONST double _half = .5;
    PSO_MATH_LOCAL_CONST double _three = 3.0;
    volatile float y;
    if (x > 0.0f)
    {
        double guess = __frsqrte((double)x);
        guess = _half*guess*(_three - guess*guess*x);
        guess = _half*guess*(_three - guess*guess*x);
        guess = _half*guess*(_three - guess*guess*x);
        y = (float)(x*guess);
        return y ;
    }
    return x;
}

#ifndef __cplusplus
#pragma GCC diagnostic push
#ifdef __clang__
#pragma GCC diagnostic ignored "-Wincompatible-library-redeclaration"
#else
#pragma GCC diagnostic ignored "-Wbuiltin-declaration-mismatch"
#endif
#endif
PREBURST_MATH_INLINE float sqrt(float x)
{
    PSO_MATH_LOCAL_CONST double _half = .5;
    PSO_MATH_LOCAL_CONST double _three = 3.0;
    volatile float y;
    if (x > 0.0f)
    {
        double guess = __frsqrte((double)x);
        guess = _half*guess*(_three - guess*guess*x);
        guess = _half*guess*(_three - guess*guess*x);
        guess = _half*guess*(_three - guess*guess*x);
        y = (float)(x*guess);
        return y ;
    }
    return x;
}
#ifndef __cplusplus
#pragma GCC diagnostic pop
#endif

#undef PSO_MATH_LOCAL_CONST

#undef fabs
#undef fabsf
#define fabs(x) __fabs(x)
#define fabsf(x) __fabsf(x)

#ifdef __cplusplus
extern "C" {
#endif
int __fpclassifyf(float x);
int __fpclassifyd(double x);
#ifdef __cplusplus
}
#endif

#undef FP_NAN
#undef FP_INFINITE
#undef FP_ZERO
#undef FP_NORMAL
#undef FP_SUBNORMAL
#undef fpclassify
#undef isfinite
#define FP_NAN       1
#define FP_INFINITE  2
#define FP_ZERO      3
#define FP_NORMAL    4
#define FP_SUBNORMAL 5

#define fpclassify(x) (sizeof(x) == sizeof(float) ? __fpclassifyf((float)(x)) : __fpclassifyd((double)(x)))
#define isfinite(x) ((fpclassify(x) > FP_INFINITE))

PREBURST_MATH_INLINE float fmodf(float x, float m)
{
    float a = fabsf(m);
    float b = fabsf(x);
    if (a > b)
        return x;
    else
    {
        long long c = (long long)(x / m);
        return x - m * c;
    }
}

#undef PREBURST_MATH_INLINE

#endif

#endif
