#pragma once
// PureC hosted libc: math. Userspace MAY use SSE and x87 (kernel switches
// FPU state per thread); only -mgeneral-regs-only targets (kernel/kmod)
// forbid it. Everything below is implemented in math.c and libm.c; the
// transcendental functions are accurate to 1-2 ULP.

#define HUGE_VAL (__builtin_huge_val())
#define HUGE_VALF (__builtin_huge_valf())
#define HUGE_VALL (__builtin_huge_vall())
#ifndef INFINITY
#define INFINITY (__builtin_huge_valf())
#endif
#ifndef NAN
#define NAN (__builtin_nanf(""))
#endif

#define M_E 2.71828182845904523536
#define M_LOG2E 1.44269504088896340736
#define M_LOG10E 0.434294481903251827651
#define M_LN2 0.693147180559945309417
#define M_LN10 2.30258509299404568402
#define M_PI 3.14159265358979323846
#define M_PI_2 1.57079632679489661923
#define M_PI_4 0.785398163397448309616
#define M_1_PI 0.318309886183790671538
#define M_2_PI 0.636619772367581343076
#define M_SQRT2 1.41421356237309504880
#define M_SQRT1_2 0.707106781186547524401

#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4

#define FP_ILOGB0 (-2147483647 - 1)
#define FP_ILOGBNAN (-2147483647 - 1)

typedef float float_t;
typedef double double_t;

#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define isnormal(x) __builtin_isnormal(x)
#define signbit(x) __builtin_signbit(x)
#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x)

#ifdef __cplusplus
extern "C" {
#endif
double fabs(double value);
double floor(double value);
double ceil(double value);
double trunc(double value);
double round(double value);
double rint(double value);
double nearbyint(double value);
long lround(double value);
long long llround(double value);
long lrint(double value);
long long llrint(double value);
double fmod(double left, double right);
double ldexp(double value, int exponent);
double scalbn(double value, int exponent);
double frexp(double value, int *exponent);
double modf(double value, double *whole);
double copysign(double value, double sign);
double fmax(double left, double right);
double fmin(double left, double right);
double fdim(double left, double right);
double nan(const char *tag);

double sqrt(double value);
double cbrt(double value);
double hypot(double x, double y);
double pow(double base, double exponent);
double exp(double value);
double exp2(double value);
double expm1(double value);
double log(double value);
double log2(double value);
double log10(double value);
double log1p(double value);
double sin(double value);
double cos(double value);
double tan(double value);
double asin(double value);
double acos(double value);
double atan(double value);
double atan2(double y, double x);
double sinh(double value);
double cosh(double value);
double tanh(double value);
double asinh(double value);
double acosh(double value);
double atanh(double value);
double erf(double value);
double erfc(double value);
double lgamma(double value);
double tgamma(double value);
double fma(double x, double y, double z);
double remainder(double x, double y);
double remquo(double x, double y, int *quotient);
double nextafter(double x, double y);
double nexttoward(double x, long double y);
int ilogb(double value);
double logb(double value);
double scalbln(double value, long exponent);

extern int signgam;

float fabsf(float value);
float floorf(float value);
float ceilf(float value);
float truncf(float value);
float roundf(float value);
float rintf(float value);
float nearbyintf(float value);
long lroundf(float value);
long long llroundf(float value);
long lrintf(float value);
float fmodf(float left, float right);
float ldexpf(float value, int exponent);
float scalbnf(float value, int exponent);
float frexpf(float value, int *exponent);
float modff(float value, float *whole);
float copysignf(float value, float sign);
float fmaxf(float left, float right);
float fminf(float left, float right);
float fdimf(float left, float right);
float nanf(const char *tag);

float sqrtf(float value);
float cbrtf(float value);
float hypotf(float x, float y);
float powf(float base, float exponent);
float expf(float value);
float exp2f(float value);
float expm1f(float value);
float logf(float value);
float log2f(float value);
float log10f(float value);
float log1pf(float value);
float sinf(float value);
float cosf(float value);
float tanf(float value);
float asinf(float value);
float acosf(float value);
float atanf(float value);
float atan2f(float y, float x);
float sinhf(float value);
float coshf(float value);
float tanhf(float value);
float asinhf(float value);
float acoshf(float value);
float atanhf(float value);
float erff(float value);
float erfcf(float value);
float lgammaf(float value);
float tgammaf(float value);
float fmaf(float x, float y, float z);
float remainderf(float x, float y);
float remquof(float x, float y, int *quotient);
float nextafterf(float x, float y);
float nexttowardf(float x, long double y);
int ilogbf(float value);
float logbf(float value);
float scalblnf(float value, long exponent);
long long llrintf(float value);

long double fabsl(long double value);
long double floorl(long double value);
long double ceill(long double value);
long double truncl(long double value);
long double roundl(long double value);
long double rintl(long double value);
long double nearbyintl(long double value);
long lroundl(long double value);
long long llroundl(long double value);
long lrintl(long double value);
long long llrintl(long double value);
long double fmodl(long double x, long double y);
long double remainderl(long double x, long double y);
long double remquol(long double x, long double y, int *quotient);
long double ldexpl(long double value, int exponent);
long double scalbnl(long double value, int exponent);
long double scalblnl(long double value, long exponent);
long double frexpl(long double value, int *exponent);
long double modfl(long double value, long double *whole);
long double copysignl(long double value, long double sign);
long double fmaxl(long double x, long double y);
long double fminl(long double x, long double y);
long double fdiml(long double x, long double y);
long double fmal(long double x, long double y, long double z);
long double nanl(const char *tag);
long double nextafterl(long double x, long double y);
long double nexttowardl(long double x, long double y);
int ilogbl(long double value);
long double logbl(long double value);

long double sqrtl(long double value);
long double cbrtl(long double value);
long double hypotl(long double x, long double y);
long double powl(long double base, long double exponent);
long double expl(long double value);
long double exp2l(long double value);
long double expm1l(long double value);
long double logl(long double value);
long double log2l(long double value);
long double log10l(long double value);
long double log1pl(long double value);
long double sinl(long double value);
long double cosl(long double value);
long double tanl(long double value);
long double asinl(long double value);
long double acosl(long double value);
long double atanl(long double value);
long double atan2l(long double y, long double x);
long double sinhl(long double value);
long double coshl(long double value);
long double tanhl(long double value);
long double asinhl(long double value);
long double acoshl(long double value);
long double atanhl(long double value);
long double erfl(long double value);
long double erfcl(long double value);
long double lgammal(long double value);
long double tgammal(long double value);
#ifdef __cplusplus
}
#endif
