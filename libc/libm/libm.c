// PureC hosted libc: libm. Transcendental functions run on the x87 FPU in
// extended precision (the kernel saves x87/SSE state per thread and starts
// every thread with the default 64-bit-mantissa control word), then round to
// double. sqrt uses SSE. Results are within 1-2 ULP of the exact value.
// sin/cos/tan reduce their argument with a split pi/2 (Cody-Waite, about
// 160 bits) up to 3.3e9; beyond that FPREM1 against a 66-bit pi is used and
// the absolute error grows with the magnitude.

#include "../include/hosted/math.h"
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LIBM_LOG1P_LIMIT 0.29L
#define LIBM_TRIG_LIMIT 3.3e9
#define LIBM_PIO2_1 0x6487ed51p-30L
#define LIBM_PIO2_2 0x85a308d3p-65L
#define LIBM_PIO2_3 0x98cc517p-96L
#define LIBM_PIO2_4 0x6e0e689481270445p-166L
#define LIBM_2_OVER_PI 0xa2f9836e4e441529p-64L
#define LIBM_EXP_MAX 709.782712893384
#define LIBM_EXP_MIN -745.1332191019412
#define LIBM_TWO_52 4503599627370496.0

static uint64_t bits_of(double value) {
    union { double d; uint64_t u; } c = {value};
    return c.u;
}

static double from_bits(uint64_t bits) {
    union { double d; uint64_t u; } c;
    c.u = bits;
    return c.d;
}

static bool is_nan(double x) { return x != x; }
static bool is_inf(double x) { return !is_nan(x) && is_nan(x - x); }
static bool negative_bit(double x) { return (bits_of(x) >> 63) != 0; }

static double make_nan(void) { return from_bits(0x7FF8000000000000ULL); }
static double make_inf(bool negative) {
    return from_bits(negative ? 0xFFF0000000000000ULL : 0x7FF0000000000000ULL);
}

static long double x87_log2e(void) { long double r; __asm__("fldl2e" : "=t"(r)); return r; }
static long double x87_ln2(void) { long double r; __asm__("fldln2" : "=t"(r)); return r; }
static long double x87_lg2(void) { long double r; __asm__("fldlg2" : "=t"(r)); return r; }
static long double x87_pi(void) { long double r; __asm__("fldpi" : "=t"(r)); return r; }

static long double x87_rint(long double x) {
    long double r;
    __asm__("frndint" : "=t"(r) : "0"(x));
    return r;
}

static long double x87_sqrt(long double x) {
    long double r;
    __asm__("fsqrt" : "=t"(r) : "0"(x));
    return r;
}

static long double x87_f2xm1(long double x) {
    long double r;
    __asm__("f2xm1" : "=t"(r) : "0"(x));
    return r;
}

static long double x87_yl2x(long double x, long double y) {
    long double r;
    __asm__("fyl2x" : "=t"(r) : "0"(x), "u"(y) : "st(1)");
    return r;
}

static long double x87_yl2xp1(long double x, long double y) {
    long double r;
    __asm__("fyl2xp1" : "=t"(r) : "0"(x), "u"(y) : "st(1)");
    return r;
}

static long double x87_atan2(long double y, long double x) {
    long double r;
    __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)");
    return r;
}

static long double x87_sin(long double x) {
    long double r;
    __asm__("fsin" : "=t"(r) : "0"(x));
    return r;
}

static long double x87_cos(long double x) {
    long double r;
    __asm__("fcos" : "=t"(r) : "0"(x));
    return r;
}

static long double x87_tan(long double x) {
    long double r;
    __asm__("fptan; fstp %%st(0)" : "=t"(r) : "0"(x));
    return r;
}

static long double x87_remainder(long double x, long double y) {
    long double r;
    __asm__ volatile("1: fprem1\n\tfnstsw %%ax\n\ttestb $4, %%ah\n\tjnz 1b"
                     : "=t"(r) : "0"(x), "u"(y) : "ax", "cc");
    return r;
}

static long double x87_remainder_trunc(long double x, long double y) {
    long double r;
    __asm__ volatile("1: fprem\n\tfnstsw %%ax\n\ttestb $4, %%ah\n\tjnz 1b"
                     : "=t"(r) : "0"(x), "u"(y) : "ax", "cc");
    return r;
}

static long double trig_reduce(long double x, int *quadrant) {
    if (x > LIBM_TRIG_LIMIT || x < -LIBM_TRIG_LIMIT) {
        long double r = x87_remainder(x, 2.0L * x87_pi());
        long double steps = x87_rint(r / (0.5L * x87_pi()));
        *quadrant = (int)((long)steps & 3);
        return r - steps * (0.5L * x87_pi());
    }
    long double v = x;
    long double n = x87_rint(v * LIBM_2_OVER_PI);
    long double r = v - n * LIBM_PIO2_1;
    r -= n * LIBM_PIO2_2;
    r -= n * LIBM_PIO2_3;
    r -= n * LIBM_PIO2_4;
    *quadrant = (int)((long)n & 3);
    return r;
}

double sqrt(double x) {
    double r;
    __asm__("sqrtsd %1, %0" : "=x"(r) : "x"(x));
    return r;
}

static double exp_core(long double t) {
    long double n = x87_rint(t);
    long double fraction = t - n;
    long double scaled = 1.0L + x87_f2xm1(fraction);
    return ldexp((double)scaled, (int)n);
}

double exp(double x) {
    if (is_nan(x)) return x;
    if (x > LIBM_EXP_MAX) return make_inf(false);
    if (x < LIBM_EXP_MIN) return 0.0;
    return exp_core((long double)x * x87_log2e());
}

double exp2(double x) {
    if (is_nan(x)) return x;
    if (x >= 1024.0) return make_inf(false);
    if (x < -1075.0) return 0.0;
    return exp_core((long double)x);
}

double expm1(double x) {
    if (is_nan(x)) return x;
    if (x > LIBM_EXP_MAX) return make_inf(false);
    if (x < -40.0) return -1.0;
    long double t = (long double)x * x87_log2e();
    if (t > -1.0L && t < 1.0L)
        return (double)x87_f2xm1(t);
    return exp(x) - 1.0;
}

static double log_with_scale(double x, long double scale) {
    if (is_nan(x)) return x;
    if (x < 0.0) return make_nan();
    if (x == 0.0) return make_inf(true);
    if (is_inf(x)) return x;
    long double v = x;
    long double near_one = v - 1.0L;
    if (near_one > -LIBM_LOG1P_LIMIT && near_one < LIBM_LOG1P_LIMIT)
        return (double)x87_yl2xp1(near_one, scale);
    return (double)x87_yl2x(v, scale);
}

double log(double x) { return log_with_scale(x, x87_ln2()); }
double log2(double x) { return log_with_scale(x, 1.0L); }
double log10(double x) { return log_with_scale(x, x87_lg2()); }

double log1p(double x) {
    if (is_nan(x)) return x;
    if (x < -1.0) return make_nan();
    if (x == -1.0) return make_inf(true);
    if (is_inf(x)) return x;
    long double v = x;
    if (v > -LIBM_LOG1P_LIMIT && v < LIBM_LOG1P_LIMIT)
        return (double)x87_yl2xp1(v, x87_ln2());
    return (double)x87_yl2x(1.0L + v, x87_ln2());
}

static bool is_integer(double y) {
    if (y >= LIBM_TWO_52 || y <= -LIBM_TWO_52) return true;
    return y == trunc(y);
}

static bool is_odd_integer(double y) {
    if (y >= 9007199254740992.0 || y <= -9007199254740992.0) return false;
    if (!is_integer(y)) return false;
    return fmod(y, 2.0) != 0.0;
}

double pow(double x, double y) {
    if (y == 0.0) return 1.0;
    if (x == 1.0) return 1.0;
    if (is_nan(x) || is_nan(y)) return make_nan();
    bool neg_x = negative_bit(x);
    bool odd = is_odd_integer(y);
    if (x == 0.0) {
        if (y < 0.0) return make_inf(neg_x && odd);
        return (neg_x && odd) ? -0.0 : 0.0;
    }
    if (is_inf(y)) {
        double ax = fabs(x);
        if (ax == 1.0) return 1.0;
        bool grow = (ax > 1.0) == (y > 0.0);
        return grow ? make_inf(false) : 0.0;
    }
    if (is_inf(x)) {
        if (neg_x) {
            if (y < 0.0) return (odd) ? -0.0 : 0.0;
            return make_inf(odd);
        }
        return y < 0.0 ? 0.0 : make_inf(false);
    }
    if (neg_x && !is_integer(y)) return make_nan();
    long double t = x87_yl2x((long double)fabs(x), (long double)y);
    double magnitude;
    if (t >= 1024.0L) magnitude = make_inf(false);
    else if (t < -1076.0L) magnitude = 0.0;
    else magnitude = exp_core(t);
    return (neg_x && odd) ? -magnitude : magnitude;
}

double sin(double x) {
    if (is_nan(x) || is_inf(x)) return make_nan();
    if (x == 0.0) return x;
    int q;
    long double r = trig_reduce(x, &q);
    switch (q) {
        case 0: return (double)x87_sin(r);
        case 1: return (double)x87_cos(r);
        case 2: return -(double)x87_sin(r);
        default: return -(double)x87_cos(r);
    }
}

double cos(double x) {
    if (is_nan(x) || is_inf(x)) return make_nan();
    int q;
    long double r = trig_reduce(x, &q);
    switch (q) {
        case 0: return (double)x87_cos(r);
        case 1: return -(double)x87_sin(r);
        case 2: return -(double)x87_cos(r);
        default: return (double)x87_sin(r);
    }
}

double tan(double x) {
    if (is_nan(x) || is_inf(x)) return make_nan();
    if (x == 0.0) return x;
    int q;
    long double r = trig_reduce(x, &q);
    long double t = x87_tan(r);
    return (q & 1) ? (double)(-1.0L / t) : (double)t;
}

double atan2(double y, double x) {
    if (is_nan(x) || is_nan(y)) return make_nan();
    return (double)x87_atan2((long double)y, (long double)x);
}

double atan(double x) {
    if (is_nan(x)) return x;
    return (double)x87_atan2((long double)x, 1.0L);
}

static long double complement_root(double x) {
    long double v = x;
    return x87_sqrt((1.0L - v) * (1.0L + v));
}

double asin(double x) {
    if (is_nan(x) || x > 1.0 || x < -1.0) return make_nan();
    return (double)x87_atan2((long double)x, complement_root(x));
}

double acos(double x) {
    if (is_nan(x) || x > 1.0 || x < -1.0) return make_nan();
    return (double)x87_atan2(complement_root(x), (long double)x);
}

double sinh(double x) {
    if (is_nan(x) || is_inf(x) || x == 0.0) return x;
    double a = fabs(x);
    double r;
    if (a > 709.0) {
        double half = exp(a / 2.0);
        r = half * (0.5 * half);
    } else if (a > 22.0) {
        r = 0.5 * exp(a);
    } else {
        double em1 = expm1(a);
        r = 0.5 * (em1 + em1 / (em1 + 1.0));
    }
    return negative_bit(x) ? -r : r;
}

double cosh(double x) {
    if (is_nan(x)) return x;
    double a = fabs(x);
    if (is_inf(a)) return a;
    if (a > 709.0) {
        double half = exp(a / 2.0);
        return half * (0.5 * half);
    }
    double e = exp(a);
    return 0.5 * (e + 1.0 / e);
}

double tanh(double x) {
    if (is_nan(x) || x == 0.0) return x;
    double a = fabs(x);
    double r;
    if (a > 22.0) {
        r = 1.0;
    } else {
        double em1 = expm1(2.0 * a);
        r = em1 / (em1 + 2.0);
    }
    return negative_bit(x) ? -r : r;
}

double cbrt(double x) {
    if (is_nan(x) || is_inf(x) || x == 0.0) return x;
    long double a = fabs(x);
    long double r = (long double)exp_core(x87_yl2x(a, 1.0L) / 3.0L);
    r = r - (r * r * r - a) / (3.0L * r * r);
    return negative_bit(x) ? -(double)r : (double)r;
}

double hypot(double x, double y) {
    if (is_inf(x) || is_inf(y)) return make_inf(false);
    if (is_nan(x) || is_nan(y)) return make_nan();
    long double lx = x, ly = y;
    return (double)x87_sqrt(lx * lx + ly * ly);
}

double copysign(double x, double y) {
    uint64_t bits = (bits_of(x) & 0x7FFFFFFFFFFFFFFFULL) |
                    (bits_of(y) & 0x8000000000000000ULL);
    return from_bits(bits);
}

double scalbn(double x, int n) { return ldexp(x, n); }

double rint(double x) {
    if (is_nan(x) || is_inf(x)) return x;
    double a = fabs(x);
    if (a >= LIBM_TWO_52) return x;
    double r = (double)x87_rint((long double)x);
    return r == 0.0 ? copysign(0.0, x) : r;
}

double nearbyint(double x) { return rint(x); }

double round(double x) {
    if (is_nan(x) || is_inf(x)) return x;
    double a = fabs(x);
    if (a >= LIBM_TWO_52) return x;
    double t = trunc(a);
    if (a - t >= 0.5) t += 1.0;
    return copysign(t, x);
}

long lround(double x) { return (long)round(x); }
long long llround(double x) { return (long long)round(x); }
long lrint(double x) { return (long)rint(x); }
long long llrint(double x) { return (long long)rint(x); }

double fmax(double a, double b) {
    if (is_nan(a)) return b;
    if (is_nan(b)) return a;
    if (a == b) return negative_bit(a) ? b : a;
    return a > b ? a : b;
}

double fmin(double a, double b) {
    if (is_nan(a)) return b;
    if (is_nan(b)) return a;
    if (a == b) return negative_bit(a) ? a : b;
    return a < b ? a : b;
}

double fmod(double x, double y) {
    if (is_nan(x) || is_nan(y) || is_inf(x) || y == 0.0) return make_nan();
    if (is_inf(y) || x == 0.0) return x;
    long double r = x87_remainder_trunc((long double)x, (long double)y);
    double result = (double)r;
    return result == 0.0 ? copysign(0.0, x) : result;
}

double fdim(double a, double b) {
    if (is_nan(a) || is_nan(b)) return make_nan();
    return a > b ? a - b : 0.0;
}

double nan(const char *tag) {
    (void)tag;
    return make_nan();
}

#define FLOAT_WRAP1(name) \
    float name##f(float x) { return (float)name((double)x); }
#define FLOAT_WRAP2(name) \
    float name##f(float x, float y) { return (float)name((double)x, (double)y); }

FLOAT_WRAP1(sin)
FLOAT_WRAP1(cos)
FLOAT_WRAP1(tan)
FLOAT_WRAP1(asin)
FLOAT_WRAP1(acos)
FLOAT_WRAP1(atan)
FLOAT_WRAP1(sinh)
FLOAT_WRAP1(cosh)
FLOAT_WRAP1(tanh)
FLOAT_WRAP1(exp)
FLOAT_WRAP1(exp2)
FLOAT_WRAP1(expm1)
FLOAT_WRAP1(log)
FLOAT_WRAP1(log2)
FLOAT_WRAP1(log10)
FLOAT_WRAP1(log1p)
FLOAT_WRAP1(sqrt)
FLOAT_WRAP1(cbrt)
FLOAT_WRAP1(fabs)
FLOAT_WRAP1(floor)
FLOAT_WRAP1(ceil)
FLOAT_WRAP1(trunc)
FLOAT_WRAP1(round)
FLOAT_WRAP1(rint)
FLOAT_WRAP1(nearbyint)
FLOAT_WRAP2(atan2)
FLOAT_WRAP2(pow)
FLOAT_WRAP2(fmod)
FLOAT_WRAP2(hypot)
FLOAT_WRAP2(copysign)
FLOAT_WRAP2(fmax)
FLOAT_WRAP2(fmin)
FLOAT_WRAP2(fdim)

float ldexpf(float x, int n) { return (float)ldexp((double)x, n); }
float scalbnf(float x, int n) { return (float)ldexp((double)x, n); }

float frexpf(float x, int *exponent) {
    return (float)frexp((double)x, exponent);
}

float modff(float x, float *whole) {
    double integral;
    double fraction = modf((double)x, &integral);
    *whole = (float)integral;
    return (float)fraction;
}

long lroundf(float x) { return lround((double)x); }
long long llroundf(float x) { return llround((double)x); }
long lrintf(float x) { return lrint((double)x); }
float nanf(const char *tag) { return (float)nan(tag); }

#define LDBL_LN2_HI 0xb17217f7d1cfp-48L
#define LDBL_LN2_LO 0xf35793c7673007e6p-113L
#define LDBL_2_OVER_SQRTPI 0x906eba8214db688dp-63L
#define LDBL_1_OVER_SQRTPI 0x906eba8214db688dp-64L
#define LDBL_HALF_LN_2PI 0xeb3f8e4325f5a535p-64L
#define LDBL_SQRT_HALF 0xb504f333f9de6484p-64L
#define LDBL_SPLIT 4294967297.0L
#define LDBL_MANT_TOP 0x8000000000000000ULL

union ld_bits {
    long double v;
    struct {
        uint64_t m;
        uint16_t se;
    } p;
};

static uint64_t ld_mant(long double x) {
    union ld_bits b;
    b.v = x;
    return b.p.m;
}

static unsigned ld_exp(long double x) {
    union ld_bits b;
    b.v = x;
    return b.p.se & 0x7FFFu;
}

static bool ld_neg(long double x) {
    union ld_bits b;
    b.v = x;
    return (b.p.se & 0x8000u) != 0;
}

static bool ld_is_nan(long double x) { return x != x; }
static bool ld_is_inf(long double x) { return !ld_is_nan(x) && ld_is_nan(x - x); }
static long double ld_nan(void) { return __builtin_nanl(""); }
static long double ld_inf(bool negative) { return negative ? -__builtin_infl() : __builtin_infl(); }

static long double x87_scale(long double x, long double n) {
    long double r;
    __asm__("fscale" : "=t"(r) : "0"(x), "u"(n));
    return r;
}

static long double x87_round_mode(long double x, unsigned short mode) {
    unsigned short saved;
    unsigned short changed;
    long double r;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    changed = (unsigned short)((saved & ~0x0C00u) | mode);
    __asm__ volatile("fldcw %2\n\tfrndint\n\tfldcw %3"
                     : "=t"(r) : "0"(x), "m"(changed), "m"(saved));
    return r;
}

static long double x87_exponent(long double x) {
    long double significand;
    long double exponent;
    __asm__("fxtract" : "=t"(significand), "=u"(exponent) : "0"(x));
    (void)significand;
    return exponent;
}

static long double two_sum(long double a, long double b, long double *error) {
    long double s = a + b;
    long double bb = s - a;
    *error = (a - (s - bb)) + (b - bb);
    return s;
}

static void ld_split(long double a, long double *hi, long double *lo) {
    long double c = a * LDBL_SPLIT;
    *hi = c - (c - a);
    *lo = a - *hi;
}

static long double two_product(long double a, long double b, long double *error) {
    long double p = a * b;
    long double ah, al, bh, bl;
    ld_split(a, &ah, &al);
    ld_split(b, &bh, &bl);
    *error = ((ah * bh - p) + ah * bl + al * bh) + al * bl;
    return p;
}

long double fabsl(long double x) {
    long double r;
    __asm__("fabs" : "=t"(r) : "0"(x));
    return r;
}

long double copysignl(long double x, long double y) {
    union ld_bits a, b;
    a.v = x;
    b.v = y;
    a.p.se = (uint16_t)((a.p.se & 0x7FFFu) | (b.p.se & 0x8000u));
    return a.v;
}

long double sqrtl(long double x) { return x87_sqrt(x); }
long double floorl(long double x) { return x87_round_mode(x, 0x0400); }
long double ceill(long double x) { return x87_round_mode(x, 0x0800); }
long double truncl(long double x) { return x87_round_mode(x, 0x0C00); }
long double rintl(long double x) { return x87_rint(x); }

long double nearbyintl(long double x) {
    struct { unsigned char bytes[28]; } env;
    long double r;
    __asm__ volatile("fnstenv %1\n\tfrndint\n\tfldenv %1" : "=t"(r), "=m"(env) : "0"(x));
    return r;
}

long double roundl(long double x) {
    if (ld_is_nan(x) || ld_is_inf(x)) return x;
    long double a = fabsl(x);
    if (a >= 0x1p63L) return x;
    long double t = truncl(a);
    if (a - t >= 0.5L) t += 1.0L;
    return copysignl(t, x);
}

long lroundl(long double x) { return (long)roundl(x); }
long long llroundl(long double x) { return (long long)roundl(x); }
long lrintl(long double x) { return (long)rintl(x); }
long long llrintl(long double x) { return (long long)rintl(x); }

long double fmodl(long double x, long double y) {
    if (ld_is_nan(x) || ld_is_nan(y)) return x + y;
    if (ld_is_inf(x) || y == 0.0L) return ld_nan();
    if (ld_is_inf(y) || x == 0.0L) return x;
    long double r = x87_remainder_trunc(x, y);
    return r == 0.0L ? copysignl(0.0L, x) : r;
}

long double remainderl(long double x, long double y) {
    if (ld_is_nan(x) || ld_is_nan(y)) return x + y;
    if (ld_is_inf(x) || y == 0.0L) return ld_nan();
    if (ld_is_inf(y) || x == 0.0L) return x;
    long double r = x87_remainder(x, y);
    return r == 0.0L ? copysignl(0.0L, x) : r;
}

long double remquol(long double x, long double y, int *quotient) {
    *quotient = 0;
    if (ld_is_nan(x) || ld_is_nan(y)) return x + y;
    if (ld_is_inf(x) || y == 0.0L) return ld_nan();
    if (ld_is_inf(y) || x == 0.0L) return x;
    long double ax = fabsl(x);
    long double ay = fabsl(y);
    long double ay8 = ay * 8.0L;
    long double base = ld_is_inf(ay8) ? ax : x87_remainder_trunc(ax, ay8);
    long double r = x87_remainder(base, ay);
    int n = (int)((long)x87_rint((base - r) / ay) & 7);
    *quotient = ld_neg(x) != ld_neg(y) ? -n : n;
    if (r == 0.0L) r = 0.0L;
    return ld_neg(x) ? -r : r;
}

long double ldexpl(long double x, int n) { return x87_scale(x, (long double)n); }
long double scalbnl(long double x, int n) { return x87_scale(x, (long double)n); }

long double scalblnl(long double x, long n) {
    if (n > 100000) n = 100000;
    if (n < -100000) n = -100000;
    return x87_scale(x, (long double)n);
}

long double frexpl(long double x, int *exponent) {
    *exponent = 0;
    if (x == 0.0L || ld_is_nan(x) || ld_is_inf(x)) return x;
    int adjust = 0;
    if (ld_exp(x) == 0) {
        x = x87_scale(x, 64.0L);
        adjust = -64;
    }
    union ld_bits b;
    b.v = x;
    *exponent = (int)(b.p.se & 0x7FFFu) - 16382 + adjust;
    b.p.se = (uint16_t)((b.p.se & 0x8000u) | 16382u);
    return b.v;
}

long double modfl(long double x, long double *whole) {
    long double t = truncl(x);
    *whole = t;
    if (ld_is_nan(x)) return x;
    if (ld_is_inf(x)) return copysignl(0.0L, x);
    return copysignl(x - t, x);
}

long double fmaxl(long double a, long double b) {
    if (ld_is_nan(a)) return b;
    if (ld_is_nan(b)) return a;
    if (a == b) return ld_neg(a) ? b : a;
    return a > b ? a : b;
}

long double fminl(long double a, long double b) {
    if (ld_is_nan(a)) return b;
    if (ld_is_nan(b)) return a;
    if (a == b) return ld_neg(a) ? a : b;
    return a < b ? a : b;
}

long double fdiml(long double a, long double b) {
    if (ld_is_nan(a) || ld_is_nan(b)) return a + b;
    return a > b ? a - b : 0.0L;
}

long double nanl(const char *tag) {
    (void)tag;
    return ld_nan();
}

long double logbl(long double x) {
    if (ld_is_nan(x)) return x;
    if (ld_is_inf(x)) return fabsl(x);
    if (x == 0.0L) return ld_inf(true);
    return x87_exponent(x);
}

int ilogbl(long double x) {
    if (ld_is_nan(x)) return FP_ILOGBNAN;
    if (x == 0.0L) return FP_ILOGB0;
    if (ld_is_inf(x)) return INT_MAX;
    return (int)x87_exponent(x);
}

long double nextafterl(long double x, long double y) {
    if (ld_is_nan(x) || ld_is_nan(y)) return x + y;
    if (x == y) return y;
    union ld_bits b;
    if (x == 0.0L) {
        b.v = 0.0L;
        b.p.m = 1;
        b.p.se = ld_neg(y) ? 0x8000u : 0u;
        return b.v;
    }
    b.v = x;
    uint16_t sign = (uint16_t)(b.p.se & 0x8000u);
    uint16_t ex = (uint16_t)(b.p.se & 0x7FFFu);
    uint64_t m = b.p.m;
    bool up = (x < y) == (sign == 0);
    if (up) {
        m++;
        if (m == 0) {
            m = LDBL_MANT_TOP;
            ex++;
        } else if (ex == 0 && (m & LDBL_MANT_TOP)) {
            ex = 1;
        }
    } else if (ex > 1 && m == LDBL_MANT_TOP) {
        m = ~0ULL;
        ex--;
    } else if (ex == 1 && m == LDBL_MANT_TOP) {
        m = LDBL_MANT_TOP - 1;
        ex = 0;
    } else {
        m--;
    }
    b.p.m = m;
    b.p.se = (uint16_t)(sign | ex);
    return b.v;
}

long double nexttowardl(long double x, long double y) { return nextafterl(x, y); }

static long double round_to_odd(long double value, long double residual) {
    if (residual == 0.0L || (ld_mant(value) & 1)) return value;
    return nextafterl(value, ld_inf(residual < 0.0L));
}

long double fmal(long double x, long double y, long double z) {
    if (ld_is_nan(x) || ld_is_nan(y) || ld_is_nan(z) || ld_is_inf(x) || ld_is_inf(y)
        || ld_is_inf(z) || x == 0.0L || y == 0.0L)
        return x * y + z;
    long double p = x * y;
    long double ap = fabsl(p);
    if (ld_is_inf(p) || ap < 0x1p-16000L || fabsl(x) > 0x1p16000L || fabsl(y) > 0x1p16000L)
        return p + z;
    long double low, error;
    long double high = two_product(x, y, &low);
    long double sum = two_sum(high, z, &error);
    return sum + (low + error);
}

double fma(double x, double y, double z) {
    if (is_nan(x) || is_nan(y) || is_nan(z) || is_inf(x) || is_inf(y) || is_inf(z)
        || x == 0.0 || y == 0.0)
        return x * y + z;
    if (z == 0.0) return x * y;
    long double low, e1, e2, e3;
    long double high = two_product((long double)x, (long double)y, &low);
    long double s1 = two_sum(high, (long double)z, &e1);
    long double t = two_sum(low, e1, &e2);
    long double u = two_sum(s1, t, &e3);
    return (double)round_to_odd(u, e3 + e2);
}

float fmaf(float x, float y, float z) {
    if (x != x || y != y || z != z || x == 0.0f || y == 0.0f
        || is_inf((double)x) || is_inf((double)y) || is_inf((double)z))
        return x * y + z;
    long double error;
    long double sum = two_sum((long double)x * (long double)y, (long double)z, &error);
    return (float)round_to_odd(sum, error);
}

long double hypotl(long double x, long double y) {
    if (ld_is_inf(x) || ld_is_inf(y)) return ld_inf(false);
    if (ld_is_nan(x) || ld_is_nan(y)) return x + y;
    long double ax = fabsl(x);
    long double ay = fabsl(y);
    if (ax < ay) {
        long double t = ax;
        ax = ay;
        ay = t;
    }
    if (ay == 0.0L) return ax;
    int e = ilogbl(ax);
    long double sx = scalbnl(ax, -e);
    long double sy = scalbnl(ay, -e);
    return scalbnl(x87_sqrt(sx * sx + sy * sy), e);
}

long double expl(long double x) {
    if (ld_is_nan(x)) return x;
    if (x > 11357.0L) return ld_inf(false);
    if (x < -11400.0L) return 0.0L;
    long double n = x87_rint(x * x87_log2e());
    long double r = (x - n * LDBL_LN2_HI) - n * LDBL_LN2_LO;
    return x87_scale(1.0L + x87_f2xm1(r * x87_log2e()), n);
}

long double exp2l(long double x) {
    if (ld_is_nan(x)) return x;
    if (x >= 16384.0L) return ld_inf(false);
    if (x < -16446.0L) return 0.0L;
    long double n = x87_rint(x);
    return x87_scale(1.0L + x87_f2xm1(x - n), n);
}

long double expm1l(long double x) {
    if (ld_is_nan(x)) return x;
    if (x > 11357.0L) return ld_inf(false);
    if (x < -46.0L) return -1.0L;
    long double n = x87_rint(x * x87_log2e());
    if (n == 0.0L) return x87_f2xm1(x * x87_log2e());
    long double r = (x - n * LDBL_LN2_HI) - n * LDBL_LN2_LO;
    long double f = x87_f2xm1(r * x87_log2e());
    if (n > 64.0L) return x87_scale(1.0L + f, n);
    return x87_scale(f, n) + (x87_scale(1.0L, n) - 1.0L);
}

static long double ld_log_scaled(long double x, long double scale) {
    if (ld_is_nan(x)) return x;
    if (x < 0.0L) return ld_nan();
    if (x == 0.0L) return ld_inf(true);
    if (ld_is_inf(x)) return x;
    long double near_one = x - 1.0L;
    if (near_one > -LIBM_LOG1P_LIMIT && near_one < LIBM_LOG1P_LIMIT)
        return x87_yl2xp1(near_one, scale);
    return x87_yl2x(x, scale);
}

long double logl(long double x) { return ld_log_scaled(x, x87_ln2()); }
long double log2l(long double x) { return ld_log_scaled(x, 1.0L); }
long double log10l(long double x) { return ld_log_scaled(x, x87_lg2()); }

long double log1pl(long double x) {
    if (ld_is_nan(x)) return x;
    if (x < -1.0L) return ld_nan();
    if (x == -1.0L) return ld_inf(true);
    if (ld_is_inf(x)) return x;
    if (x > -LIBM_LOG1P_LIMIT && x < LIBM_LOG1P_LIMIT) return x87_yl2xp1(x, x87_ln2());
    long double u = 1.0L + x;
    return x87_yl2x(u, x87_ln2()) - ((u - 1.0L) - x) / u;
}

static bool ld_is_integer(long double y) {
    if (fabsl(y) >= 0x1p63L) return true;
    return truncl(y) == y;
}

static bool ld_is_odd_integer(long double y) {
    if (fabsl(y) >= 0x1p64L) return false;
    if (!ld_is_integer(y)) return false;
    return fmodl(y, 2.0L) != 0.0L;
}

long double powl(long double x, long double y) {
    if (y == 0.0L) return 1.0L;
    if (x == 1.0L) return 1.0L;
    if (ld_is_nan(x) || ld_is_nan(y)) return x + y;
    bool neg_x = ld_neg(x);
    bool odd = ld_is_odd_integer(y);
    if (x == 0.0L) {
        if (y < 0.0L) return ld_inf(neg_x && odd);
        return (neg_x && odd) ? -0.0L : 0.0L;
    }
    if (ld_is_inf(y)) {
        long double ax = fabsl(x);
        if (ax == 1.0L) return 1.0L;
        return ((ax > 1.0L) == (y > 0.0L)) ? ld_inf(false) : 0.0L;
    }
    if (ld_is_inf(x)) {
        if (neg_x) {
            if (y < 0.0L) return odd ? -0.0L : 0.0L;
            return ld_inf(odd);
        }
        return y < 0.0L ? 0.0L : ld_inf(false);
    }
    if (neg_x && !ld_is_integer(y)) return ld_nan();
    bool negate = neg_x && odd;
    int e;
    long double m = frexpl(fabsl(x), &e);
    if (m < LDBL_SQRT_HALF) {
        m *= 2.0L;
        e--;
    }
    long double near_one = m - 1.0L;
    long double l = (near_one > -LIBM_LOG1P_LIMIT && near_one < LIBM_LOG1P_LIMIT)
                        ? x87_yl2xp1(near_one, 1.0L) : x87_yl2x(m, 1.0L);
    long double estimate = y * ((long double)e + l);
    if (estimate > 16400.0L) return negate ? ld_inf(true) : ld_inf(false);
    if (estimate < -16500.0L) return negate ? -0.0L : 0.0L;
    long double p1 = 0.0L, q1 = 0.0L, p2 = 0.0L, q2 = 0.0L;
    if (e != 0) p1 = two_product(y, (long double)e, &q1);
    if (l != 0.0L) p2 = two_product(y, l, &q2);
    long double se;
    long double s = two_sum(p1, p2, &se);
    long double lo = se + q1 + q2;
    long double hi = s + lo;
    lo -= hi - s;
    long double n = x87_rint(hi);
    long double f = (hi - n) + lo;
    long double r = x87_scale(1.0L + x87_f2xm1(f), n);
    return negate ? -r : r;
}

long double cbrtl(long double x) {
    if (ld_is_nan(x) || ld_is_inf(x) || x == 0.0L) return x;
    int e;
    long double m = frexpl(fabsl(x), &e);
    int rem = e % 3;
    if (rem < 0) rem += 3;
    int k = (e - rem) / 3;
    m = x87_scale(m, (long double)rem);
    long double r = exp2l(x87_yl2x(m, 1.0L) / 3.0L);
    r -= (r * r * r - m) / (3.0L * r * r);
    r -= (r * r * r - m) / (3.0L * r * r);
    r = x87_scale(r, (long double)k);
    return ld_neg(x) ? -r : r;
}

long double sinl(long double x) {
    if (ld_is_nan(x) || ld_is_inf(x)) return x - x;
    if (x == 0.0L) return x;
    int q;
    long double r = trig_reduce(x, &q);
    switch (q) {
        case 0: return x87_sin(r);
        case 1: return x87_cos(r);
        case 2: return -x87_sin(r);
        default: return -x87_cos(r);
    }
}

long double cosl(long double x) {
    if (ld_is_nan(x) || ld_is_inf(x)) return x - x;
    int q;
    long double r = trig_reduce(x, &q);
    switch (q) {
        case 0: return x87_cos(r);
        case 1: return -x87_sin(r);
        case 2: return -x87_cos(r);
        default: return x87_sin(r);
    }
}

long double tanl(long double x) {
    if (ld_is_nan(x) || ld_is_inf(x)) return x - x;
    if (x == 0.0L) return x;
    int q;
    long double t = x87_tan(trig_reduce(x, &q));
    return (q & 1) ? -1.0L / t : t;
}

long double atan2l(long double y, long double x) {
    if (ld_is_nan(x) || ld_is_nan(y)) return x + y;
    return x87_atan2(y, x);
}

long double atanl(long double x) {
    if (ld_is_nan(x)) return x;
    return x87_atan2(x, 1.0L);
}

static long double ld_complement_root(long double x) {
    return x87_sqrt((1.0L - x) * (1.0L + x));
}

long double asinl(long double x) {
    if (ld_is_nan(x) || x > 1.0L || x < -1.0L) return ld_nan();
    return x87_atan2(x, ld_complement_root(x));
}

long double acosl(long double x) {
    if (ld_is_nan(x) || x > 1.0L || x < -1.0L) return ld_nan();
    return x87_atan2(ld_complement_root(x), x);
}

long double sinhl(long double x) {
    if (ld_is_nan(x) || ld_is_inf(x) || x == 0.0L) return x;
    long double a = fabsl(x);
    long double r;
    if (a > 11356.0L) {
        long double half = expl(a * 0.5L);
        r = half * (0.5L * half);
    } else if (a > 23.0L) {
        r = 0.5L * expl(a);
    } else {
        long double em1 = expm1l(a);
        r = 0.5L * (em1 + em1 / (em1 + 1.0L));
    }
    return ld_neg(x) ? -r : r;
}

long double coshl(long double x) {
    if (ld_is_nan(x)) return x;
    long double a = fabsl(x);
    if (ld_is_inf(a)) return a;
    if (a > 11356.0L) {
        long double half = expl(a * 0.5L);
        return half * (0.5L * half);
    }
    if (a > 23.0L) return 0.5L * expl(a);
    long double e = expl(a);
    return 0.5L * (e + 1.0L / e);
}

long double tanhl(long double x) {
    if (ld_is_nan(x) || x == 0.0L) return x;
    long double a = fabsl(x);
    long double r;
    if (a > 23.0L) {
        r = 1.0L;
    } else {
        long double em1 = expm1l(2.0L * a);
        r = em1 / (em1 + 2.0L);
    }
    return ld_neg(x) ? -r : r;
}

long double asinhl(long double x) {
    if (ld_is_nan(x) || ld_is_inf(x) || x == 0.0L) return x;
    long double a = fabsl(x);
    long double r;
    if (a > 0x1p32L) {
        r = logl(a) + x87_ln2();
    } else if (a > 2.0L) {
        r = logl(2.0L * a + 1.0L / (x87_sqrt(a * a + 1.0L) + a));
    } else {
        long double t = a * a;
        r = log1pl(a + t / (1.0L + x87_sqrt(1.0L + t)));
    }
    return ld_neg(x) ? -r : r;
}

long double acoshl(long double x) {
    if (ld_is_nan(x)) return x;
    if (x < 1.0L) return ld_nan();
    if (ld_is_inf(x)) return x;
    if (x > 0x1p32L) return logl(x) + x87_ln2();
    if (x > 2.0L) return logl(2.0L * x - 1.0L / (x + x87_sqrt(x * x - 1.0L)));
    long double t = x - 1.0L;
    return log1pl(t + x87_sqrt(2.0L * t + t * t));
}

long double atanhl(long double x) {
    if (ld_is_nan(x)) return x;
    long double a = fabsl(x);
    if (a > 1.0L) return ld_nan();
    if (a == 1.0L) return ld_inf(ld_neg(x));
    long double r;
    if (a < 0.5L) r = 0.5L * log1pl(2.0L * a + 2.0L * a * a / (1.0L - a));
    else r = 0.5L * log1pl(2.0L * a / (1.0L - a));
    return ld_neg(x) ? -r : r;
}

static long double erf_series(long double x) {
    long double x2 = x * x;
    long double term = x;
    long double sum = x;
    for (long n = 1; n < 100000; n++) {
        term *= -x2 / (long double)n;
        long double add = term / (long double)(2 * n + 1);
        sum += add;
        if (fabsl(add) <= fabsl(sum) * 0x1p-66L) break;
    }
    return sum * LDBL_2_OVER_SQRTPI;
}

static long double erfc_fraction(long double x) {
    long double tiny = 0x1p-16000L;
    long double f = x;
    long double c = x;
    long double d = 0.0L;
    for (long k = 1; k < 100000; k++) {
        long double a = 0.5L * (long double)k;
        d = x + a * d;
        if (d == 0.0L) d = tiny;
        d = 1.0L / d;
        c = x + a / c;
        if (c == 0.0L) c = tiny;
        long double delta = c * d;
        f *= delta;
        if (fabsl(delta - 1.0L) < 0x1p-65L) break;
    }
    long double low;
    long double high = two_product(x, x, &low);
    return expl(-high) * (1.0L - low) * LDBL_1_OVER_SQRTPI / f;
}

long double erfl(long double x) {
    if (ld_is_nan(x)) return x;
    long double a = fabsl(x);
    long double r;
    if (a < 2.0L) return erf_series(x);
    if (a > 110.0L) r = 1.0L;
    else r = 1.0L - erfc_fraction(a);
    return ld_neg(x) ? -r : r;
}

long double erfcl(long double x) {
    if (ld_is_nan(x)) return x;
    if (x < 0.5L) return 1.0L - erfl(x);
    if (x > 110.0L) return 0.0L;
    return erfc_fraction(x);
}

static long double ld_sinpi(long double x) {
    long double r = fmodl(x, 2.0L);
    if (r < -1.0L) r += 2.0L;
    else if (r > 1.0L) r -= 2.0L;
    if (r > 0.5L) r = 1.0L - r;
    else if (r < -0.5L) r = -1.0L - r;
    return x87_sin(x87_pi() * r);
}

static long double stirling_lgamma(long double x) {
    long double inv = 1.0L / x;
    long double inv2 = inv * inv;
    long double series = inv * (1.0L / 12.0L + inv2 * (-1.0L / 360.0L + inv2 * (1.0L / 1260.0L
                         + inv2 * (-1.0L / 1680.0L + inv2 * (1.0L / 1188.0L
                         + inv2 * (-691.0L / 360360.0L + inv2 * (1.0L / 156.0L
                         + inv2 * (-3617.0L / 122400.0L))))))));
    return (x - 0.5L) * logl(x) - x + LDBL_HALF_LN_2PI + series;
}

static const long double lgamma_two_series[] = {
    0xd8773039049e70b6p-65L,
    0xa51a6625307d3231p-65L,
    -0x89f000d2abb03409p-67L,
    0xa8991563ec241b60p-69L,
    -0xf2027e10c7af8c37p-71L,
    0xbd6eb756db617ea5p-72L,
    -0x9c562e15fc703e76p-73L,
    0x859b57c31cb745f3p-74L,
    -0xe9fea63b697e3e38p-76L,
    0xd093d878beb2d19dp-77L,
    -0xbc6f2debe40f7797p-78L,
    0xac06e77337581126p-79L,
    -0x9e5e4b1e7112142bp-80L,
    0x92cbd1cf9a555c81p-81L,
    -0x88d975bb3caa08e4p-82L,
    0x803266f5917879d0p-83L,
    -0xf13006c9e7e975dap-85L,
    0xe3b5dd9f83d26bb3p-86L,
    -0xd7ad365dfc54bb2cp-87L,
    0xccdc9e1038587a06p-88L,
    -0xc31639a6f9f56366p-89L,
    0xba34ed667d6e6593p-90L,
    -0xb21a54223d75681bp-91L,
    0xaaad43bffe9614f1p-92L,
    -0xa3d8b3c92c68720ap-93L,
    0x9d8ae9597e085e28p-94L,
    -0x97b4d4fd5f1efcbdp-95L,
    0x92499519ba1a620cp-96L,
    -0x8d3e13761291e29fp-97L,
    0x8888b7349f6cbc72p-98L,
    -0x8421265e2a1ec141p-99L,
    0x80001371fb227a6bp-100L,
    -0xf83e28a7e4f8505dp-102L,
    0xf0f1013557e6bd3bp-103L,
    -0xea0eab72f7170ebcp-104L,
    0xe38e3fb78871b5fep-105L,
    -0xdd67cd13de44d6b6p-106L,
    0xd79438c5086b7141p-107L,
    -0xd20d22b01f2dad3bp-108L,
    0xccccce038b77458cp-109L,
    -0xc7ce0d46fcebbf31p-110L,
    0xc30c314694482663p-111L,
    -0xbe82fa618e2b02e3p-112L,
    0xba2e8bdab5d2533ap-113L,
    -0xb60b60da6b22b35ep-114L,
    0xb21642e011ece444p-115L,
    -0xae4c416c12f4e4d2p-116L
};

static long double lgamma_near_two(long double z) {
    size_t count = sizeof(lgamma_two_series) / sizeof(lgamma_two_series[0]);
    long double sum = 0.0L;
    while (count > 0) {
        count--;
        sum = sum * z + lgamma_two_series[count];
    }
    return sum * z;
}

static long double lgamma_positive(long double x) {
    if (x >= 20.0L) return stirling_lgamma(x);
    if (x < 0.5L) return lgamma_near_two(x) - (logl(x) + log1pl(x));
    if (x < 1.5L) return lgamma_near_two(x - 1.0L) - log1pl(x - 1.0L);
    long double product = 1.0L;
    while (x >= 2.5L) {
        x -= 1.0L;
        product *= x;
    }
    return logl(product) + lgamma_near_two(x - 2.0L);
}

static long double lgamma_core(long double x, int *sign) {
    *sign = 1;
    if (ld_is_nan(x)) return x;
    if (ld_is_inf(x)) return ld_inf(false);
    if (x <= 0.0L && truncl(x) == x) {
        if (x == 0.0L && ld_neg(x)) *sign = -1;
        return ld_inf(false);
    }
    if (x < 0.0L && x > -100.0L) {
        long double z = x;
        long double denominator = 1.0L;
        while (z < 1.5L) {
            denominator *= z;
            z += 1.0L;
        }
        if (denominator < 0.0L) *sign = -1;
        return lgamma_near_two(z - 2.0L) - logl(fabsl(denominator));
    }
    if (x < 0.0L) {
        long double s = ld_sinpi(x);
        if (s < 0.0L) *sign = -1;
        return logl(x87_pi() / fabsl(s)) - lgamma_positive(1.0L - x);
    }
    return lgamma_positive(x);
}

int signgam;

long double lgammal(long double x) {
    int sign;
    long double r = lgamma_core(x, &sign);
    signgam = sign;
    return r;
}

long double tgammal(long double x) {
    if (ld_is_nan(x)) return x;
    if (x == 0.0L) return ld_inf(ld_neg(x));
    if (ld_is_inf(x)) return x > 0.0L ? x : ld_nan();
    if (x < 0.0L && truncl(x) == x) return ld_nan();
    if (x > 1755.5L) return ld_inf(false);
    if (x < -1760.0L) return fmodl(floorl(x), 2.0L) != 0.0L ? -0.0L : 0.0L;
    long double z = x;
    long double numerator = 1.0L;
    long double denominator = 1.0L;
    while (z >= 2.5L) {
        z -= 1.0L;
        numerator *= z;
    }
    while (z < 1.5L) {
        denominator *= z;
        z += 1.0L;
    }
    return numerator / denominator * expl(lgamma_near_two(z - 2.0L));
}

double asinh(double x) { return (double)asinhl((long double)x); }
double acosh(double x) { return (double)acoshl((long double)x); }
double atanh(double x) { return (double)atanhl((long double)x); }
double erf(double x) { return (double)erfl((long double)x); }
double erfc(double x) { return (double)erfcl((long double)x); }
double lgamma(double x) { return (double)lgammal((long double)x); }
double tgamma(double x) { return (double)tgammal((long double)x); }
double remainder(double x, double y) { return (double)remainderl((long double)x, (long double)y); }

double remquo(double x, double y, int *quotient) {
    return (double)remquol((long double)x, (long double)y, quotient);
}

double nextafter(double x, double y) {
    if (is_nan(x) || is_nan(y)) return x + y;
    if (x == y) return y;
    if (x == 0.0) return copysign(from_bits(1), y);
    uint64_t bits = bits_of(x);
    if ((x < y) == !negative_bit(x)) bits++;
    else bits--;
    return from_bits(bits);
}

double nexttoward(double x, long double y) {
    if (is_nan(x) || ld_is_nan(y)) return (double)((long double)x + y);
    if ((long double)x == y) return (double)y;
    return nextafter(x, make_inf((long double)x > y));
}

int ilogb(double x) { return ilogbl((long double)x); }
double logb(double x) { return (double)logbl((long double)x); }

double scalbln(double x, long n) {
    if (n > 100000) n = 100000;
    if (n < -100000) n = -100000;
    return ldexp(x, (int)n);
}

FLOAT_WRAP1(asinh)
FLOAT_WRAP1(acosh)
FLOAT_WRAP1(atanh)
FLOAT_WRAP1(erf)
FLOAT_WRAP1(erfc)
FLOAT_WRAP1(lgamma)
FLOAT_WRAP1(tgamma)
FLOAT_WRAP1(logb)
FLOAT_WRAP2(remainder)

float remquof(float x, float y, int *quotient) {
    return (float)remquol((long double)x, (long double)y, quotient);
}

static uint32_t float_bits(float value) {
    union { float f; uint32_t u; } c = {value};
    return c.u;
}

static float float_from_bits(uint32_t bits) {
    union { float f; uint32_t u; } c;
    c.u = bits;
    return c.f;
}

float nextafterf(float x, float y) {
    if (x != x || y != y) return x + y;
    if (x == y) return y;
    if (x == 0.0f) return copysignf(float_from_bits(1), y);
    uint32_t bits = float_bits(x);
    if ((x < y) == ((bits >> 31) == 0)) bits++;
    else bits--;
    return float_from_bits(bits);
}

float nexttowardf(float x, long double y) {
    if (x != x || ld_is_nan(y)) return (float)((long double)x + y);
    if ((long double)x == y) return (float)y;
    return nextafterf(x, (long double)x > y ? -__builtin_inff() : __builtin_inff());
}

int ilogbf(float x) { return ilogbl((long double)x); }
float scalblnf(float x, long n) { return (float)scalbln((double)x, n); }
long long llrintf(float x) { return llrint((double)x); }
