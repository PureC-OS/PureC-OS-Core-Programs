#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "funcs.h"
#include "test.h"

TEST_DEFINE_COUNTERS

#define REF_PREC 256
#define ERR_SPECIAL 1e9 /* wrong NaN/inf/sign of zero: worse than any ULP count */

static const struct { int prec, emin; const char *suffix; } fmt[T_COUNT] = {
    [T_DOUBLE] = { 53, -1074, "" },
    [T_FLOAT] = { 24, -149, "f" },
    [T_LDOUBLE] = { 64, -16445, "l" },
};

/* Inputs where libms usually go wrong: huge trig arguments, values next to
 * pi/2 multiples, 1, overflow/underflow thresholds, subnormals. */
static const double hard[] = {
    1e22, -1e22, 0x1p1023, -0x1p1023, 0x1.fffffffffffffp1023, 1e300, 6381956970095103.0 * 0x1p797,
    0x1.921fb54442d18p0, 0x1.921fb54442d18p1, 0x1.921fb54442d18p2, 0x1.921fb54442d18p10, 355, 103993,
    0x1p-1074, 0x1p-1022, 0x1.fffffffffffffp-1023, 1 - 0x1p-53, 1 + 0x1p-52, 0.5, 2, 3, 1e-300,
    709.782712893384, -708.3964185322641, -745.1332191019411, 88.72283905206835, -103.97207708399179,
    1e-8, 0x1p-27, 0x1p-60, 0.99999999, 170.6, 171.62, -0.5, -2.5, -170.5,
};

static uint64_t rng_state = 0x9e3779b97f4a7c15ull;

static uint64_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static long double random_bits(int t)
{
    for (;;) {
        uint64_t r = rng();
        if (t == T_DOUBLE) {
            double d;
            memcpy(&d, &r, sizeof d);
            if (isfinite(d)) return d;
        } else if (t == T_FLOAT) {
            uint32_t u = (uint32_t)r;
            float f;
            memcpy(&f, &u, sizeof f);
            if (isfinite(f)) return f;
        } else {
            unsigned exp = rng() % 0x7fff;
            union { long double v; struct { uint64_t m; uint16_t se; } p; } u = { 0 };
            u.p.m = exp ? (r | 1ull << 63) : (r & ~(1ull << 63));
            u.p.se = (uint16_t)(exp | (rng() & 1) << 15);
            return u.v;
        }
    }
}

static long double sample(int t, double lo, double hi)
{
    if (rng() & 1)
        return random_bits(t);
    long double u = (long double)(rng() >> 11) * 0x1p-53L;
    return lo + (hi - lo) * u;
}

static long double to_type(int t, long double v)
{
    if (t == T_DOUBLE) return (double)v;
    if (t == T_FLOAT) return (float)v;
    return v;
}

static long double call(const struct math_fn *f, int t, long double x, long double y)
{
    void *p = f->impl[t];
    if (f->nargs == 1) {
        if (t == T_DOUBLE) return ((double (*)(double))p)(x);
        if (t == T_FLOAT) return ((float (*)(float))p)(x);
        return ((long double (*)(long double))p)(x);
    }
    if (t == T_DOUBLE) return ((double (*)(double, double))p)(x, y);
    if (t == T_FLOAT) return ((float (*)(float, float))p)(x, y);
    return ((long double (*)(long double, long double))p)(x, y);
}

static mpfr_t ref, mx, my, diff;

/* Error of got against the exact value, in units of the last place of the
 * target format (subnormals included). */
static double ulp_error(int t, long double got)
{
    if (mpfr_nan_p(ref))
        return isnan(got) ? 0 : ERR_SPECIAL;
    if (isnan(got))
        return ERR_SPECIAL;

    long double rounded = t == T_DOUBLE ? mpfr_get_d(ref, MPFR_RNDN)
                        : t == T_FLOAT ? mpfr_get_flt(ref, MPFR_RNDN)
                        : mpfr_get_ld(ref, MPFR_RNDN);
    if (isinf(got) || isinf(rounded))
        return got == rounded ? 0 : ERR_SPECIAL;
    if (got == 0 && mpfr_zero_p(ref))
        return !signbit(got) == !mpfr_signbit(ref) ? 0 : ERR_SPECIAL;

    mpfr_set_ld(diff, got, MPFR_RNDN);
    mpfr_sub(diff, diff, ref, MPFR_RNDN);
    mpfr_abs(diff, diff, MPFR_RNDN);
    long e = mpfr_zero_p(ref) ? fmt[t].emin : mpfr_get_exp(ref) - fmt[t].prec;
    if (e < fmt[t].emin)
        e = fmt[t].emin;
    mpfr_mul_2si(diff, diff, -e, MPFR_RNDN);
    return mpfr_get_d(diff, MPFR_RNDU);
}

struct stats {
    long n, bad;
    double max;
    long double wx, wy, wgot;
};

static void measure(const struct math_fn *f, int t, long double x, long double y, struct stats *s)
{
    x = to_type(t, x);
    y = to_type(t, y);
    mpfr_set_ld(mx, x, MPFR_RNDN);
    mpfr_set_ld(my, y, MPFR_RNDN);
    if (f->nargs == 1) f->ref1(ref, mx, MPFR_RNDN);
    else f->ref2(ref, mx, my, MPFR_RNDN);

    long double got = call(f, t, x, y);
    double err = ulp_error(t, got);
    s->n++;
    if (err > f->ulp_limit)
        s->bad++;
    if (err > s->max || s->n == 1) {
        s->max = err;
        s->wx = x;
        s->wy = y;
        s->wgot = got;
    }
}

int main(int argc, char **argv)
{
    long n = getenv("MATH_N") ? atol(getenv("MATH_N")) : 20000;
    const char *only = argc > 1 ? argv[1] : NULL;

    mpfr_inits2(REF_PREC, ref, mx, my, diff, (mpfr_ptr)0);
    printf("%-14s %8s %12s %8s  worst case\n", "function", "samples", "max ulp", "> limit");

    for (int i = 0; i < math_fn_count; i++) {
        const struct math_fn *f = &math_fns[i];
        if (only && strcmp(only, f->name) != 0)
            continue;
        for (int t = 0; t < T_COUNT; t++) {
            char name[32];
            snprintf(name, sizeof name, "%s%s", f->name, fmt[t].suffix);
            if (!f->impl[t]) {
                TEST_FAIL("%-9s missing", name);
                continue;
            }
            struct stats s = { 0 };
            for (size_t h = 0; h < sizeof hard / sizeof hard[0]; h++) {
                measure(f, t, hard[h], 1.5, &s);
                if (f->nargs == 2)
                    measure(f, t, sample(t, f->lo1, f->hi1), hard[h], &s);
            }
            for (long k = 0; k < n; k++)
                measure(f, t, sample(t, f->lo1, f->hi1), sample(t, f->lo2, f->hi2), &s);

            printf("%-14s %8ld %12.3g %8ld  ", name, s.n, s.max, s.bad);
            if (s.max == 0) printf("-\n");
            else if (f->nargs == 1) printf("x=%La -> %La\n", s.wx, s.wgot);
            else printf("x=%La y=%La -> %La\n", s.wx, s.wy, s.wgot);
            if (s.bad) test_failed++;
            else test_passed++;
        }
    }
    mpfr_clears(ref, mx, my, diff, (mpfr_ptr)0);
    return test_summary("math ulp");
}
