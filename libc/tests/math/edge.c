#include <errno.h>
#include <fenv.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "funcs.h"
#include "test.h"

TEST_DEFINE_COUNTERS

#define I FE_INVALID
#define Z FE_DIVBYZERO
#define O FE_OVERFLOW
#define U FE_UNDERFLOW
#define ANY (-1)
#define FE_CHECKED (FE_INVALID | FE_DIVBYZERO | FE_OVERFLOW | FE_UNDERFLOW)

#define INF INFINITY
#define QN NAN
#define PI 0x1.921fb54442d18p1
#define PI_2 0x1.921fb54442d18p0
#define PI_4 0x1.921fb54442d18p-1
#define PI3_4 0x1.2d97c7f3321d2p1

struct edge {
    const char *fn;
    double x, y;
    double want;
    int flags;
};

#define E1(f, x, w, fl) { #f, x, 0, w, fl }
#define E2(f, x, y, w, fl) { #f, x, y, w, fl }

/* C11 Annex F special cases, plus a few exact results every libm has to hit. */
static const struct edge edges[] = {
    E1(sqrt, -0.0, -0.0, 0), E1(sqrt, INF, INF, 0), E1(sqrt, -1, QN, I), E1(sqrt, -INF, QN, I),
    E1(sqrt, QN, QN, 0), E1(sqrt, 4, 2, 0), E1(sqrt, 0x1p-1074, 0x1p-537, 0),

    E1(sin, 0.0, 0.0, 0), E1(sin, -0.0, -0.0, 0), E1(sin, INF, QN, I), E1(sin, -INF, QN, I), E1(sin, QN, QN, 0),
    E1(cos, 0.0, 1, 0), E1(cos, -0.0, 1, 0), E1(cos, INF, QN, I), E1(cos, -INF, QN, I),
    E1(tan, 0.0, 0.0, 0), E1(tan, -0.0, -0.0, 0), E1(tan, INF, QN, I), E1(tan, -INF, QN, I),

    E1(asin, 0.0, 0.0, 0), E1(asin, -0.0, -0.0, 0), E1(asin, 2, QN, I), E1(asin, -2, QN, I), E1(asin, 1, PI_2, ANY),
    E1(acos, 1, 0.0, 0), E1(acos, 2, QN, I), E1(acos, -2, QN, I), E1(acos, -1, PI, ANY),
    E1(atan, 0.0, 0.0, 0), E1(atan, -0.0, -0.0, 0), E1(atan, INF, PI_2, ANY), E1(atan, -INF, -PI_2, ANY),

    E2(atan2, 0.0, -0.0, PI, ANY), E2(atan2, -0.0, -0.0, -PI, ANY),
    E2(atan2, 0.0, 0.0, 0.0, 0), E2(atan2, -0.0, 0.0, -0.0, 0),
    E2(atan2, 0.0, -1, PI, ANY), E2(atan2, -0.0, -1, -PI, ANY),
    E2(atan2, 0.0, 1, 0.0, 0), E2(atan2, -0.0, 1, -0.0, 0),
    E2(atan2, -1, 0.0, -PI_2, ANY), E2(atan2, -1, -0.0, -PI_2, ANY),
    E2(atan2, 1, 0.0, PI_2, ANY), E2(atan2, 1, -0.0, PI_2, ANY),
    E2(atan2, 1, -INF, PI, ANY), E2(atan2, -1, -INF, -PI, ANY),
    E2(atan2, 1, INF, 0.0, 0), E2(atan2, -1, INF, -0.0, 0),
    E2(atan2, INF, 1, PI_2, ANY), E2(atan2, -INF, 1, -PI_2, ANY),
    E2(atan2, INF, -INF, PI3_4, ANY), E2(atan2, -INF, -INF, -PI3_4, ANY),
    E2(atan2, INF, INF, PI_4, ANY), E2(atan2, -INF, INF, -PI_4, ANY),

    E1(acosh, 1, 0.0, 0), E1(acosh, 0.5, QN, I), E1(acosh, INF, INF, 0), E1(acosh, -INF, QN, I),
    E1(asinh, 0.0, 0.0, 0), E1(asinh, -0.0, -0.0, 0), E1(asinh, INF, INF, 0), E1(asinh, -INF, -INF, 0),
    E1(atanh, 0.0, 0.0, 0), E1(atanh, -0.0, -0.0, 0), E1(atanh, 1, INF, Z), E1(atanh, -1, -INF, Z),
    E1(atanh, 2, QN, I),
    E1(cosh, 0.0, 1, 0), E1(cosh, -0.0, 1, 0), E1(cosh, INF, INF, 0), E1(cosh, -INF, INF, 0),
    E1(cosh, 1000, INF, O),
    E1(sinh, 0.0, 0.0, 0), E1(sinh, -0.0, -0.0, 0), E1(sinh, INF, INF, 0), E1(sinh, -INF, -INF, 0),
    E1(sinh, -1000, -INF, O),
    E1(tanh, 0.0, 0.0, 0), E1(tanh, -0.0, -0.0, 0), E1(tanh, INF, 1, 0), E1(tanh, -INF, -1, 0),

    E1(exp, 0.0, 1, 0), E1(exp, -0.0, 1, 0), E1(exp, -INF, 0.0, 0), E1(exp, INF, INF, 0),
    E1(exp, 1000, INF, O), E1(exp, -1000, 0.0, U), E1(exp, QN, QN, 0),
    E1(exp2, 0.0, 1, 0), E1(exp2, -INF, 0.0, 0), E1(exp2, INF, INF, 0), E1(exp2, 1024, INF, O),
    E1(exp2, -1075, 0.0, U), E1(exp2, -1074, 0x1p-1074, 0), E1(exp2, 10, 1024, 0),
    E1(expm1, 0.0, 0.0, 0), E1(expm1, -0.0, -0.0, 0), E1(expm1, -INF, -1, 0), E1(expm1, INF, INF, 0),
    E1(expm1, 1000, INF, O),

    E1(log, 0.0, -INF, Z), E1(log, -0.0, -INF, Z), E1(log, 1, 0.0, 0), E1(log, -1, QN, I),
    E1(log, -INF, QN, I), E1(log, INF, INF, 0), E1(log, QN, QN, 0),
    E1(log2, 0.0, -INF, Z), E1(log2, 1, 0.0, 0), E1(log2, -1, QN, I), E1(log2, INF, INF, 0),
    E1(log2, 8, 3, 0), E1(log2, 0x1p-1074, -1074, 0), E1(log2, 0x1p1023, 1023, 0),
    E1(log10, 0.0, -INF, Z), E1(log10, 1, 0.0, 0), E1(log10, -1, QN, I), E1(log10, 1000, 3, 0),
    E1(log10, 1e22, 22, 0),
    E1(log1p, 0.0, 0.0, 0), E1(log1p, -0.0, -0.0, 0), E1(log1p, -1, -INF, Z), E1(log1p, -2, QN, I),
    E1(log1p, INF, INF, 0),

    E1(cbrt, 0.0, 0.0, 0), E1(cbrt, -0.0, -0.0, 0), E1(cbrt, INF, INF, 0), E1(cbrt, -INF, -INF, 0),
    E1(cbrt, 27, 3, 0), E1(cbrt, -8, -2, 0), E1(cbrt, 0x1p-1074, 0x1p-358, 0),

    E2(hypot, INF, QN, INF, 0), E2(hypot, QN, -INF, INF, 0), E2(hypot, 3, 4, 5, 0),
    E2(hypot, -0.0, -0.0, 0.0, 0), E2(hypot, DBL_MAX, DBL_MAX, INF, O),
    E2(hypot, 0x1p-1074, 0x1p-1074, 0x1p-1074, U),

    E2(pow, 0.0, -3, INF, Z), E2(pow, -0.0, -3, -INF, Z), E2(pow, 0.0, -2, INF, Z), E2(pow, -0.0, -2, INF, Z),
    E2(pow, 0.0, -INF, INF, ANY), E2(pow, -0.0, -INF, INF, ANY),
    E2(pow, 0.0, 3, 0.0, 0), E2(pow, -0.0, 3, -0.0, 0), E2(pow, -0.0, 2, 0.0, 0),
    E2(pow, -1, INF, 1, 0), E2(pow, -1, -INF, 1, 0), E2(pow, 1, QN, 1, 0), E2(pow, QN, 0.0, 1, 0),
    E2(pow, QN, -0.0, 1, 0), E2(pow, -2, 0.5, QN, I),
    E2(pow, 0.5, -INF, INF, 0), E2(pow, 2, -INF, 0.0, 0), E2(pow, 0.5, INF, 0.0, 0), E2(pow, 2, INF, INF, 0),
    E2(pow, -INF, -3, -0.0, 0), E2(pow, -INF, -2, 0.0, 0), E2(pow, -INF, 3, -INF, 0), E2(pow, -INF, 2, INF, 0),
    E2(pow, INF, -1, 0.0, 0), E2(pow, INF, 1, INF, 0),
    E2(pow, 10, 15, 1e15, 0), E2(pow, 10, 22, 1e22, 0), E2(pow, 2, -1074, 0x1p-1074, 0), E2(pow, -2, 3, -8, 0),
    E2(pow, 2, 1024, INF, O), E2(pow, -2, 1025, -INF, O), E2(pow, 2, -1080, 0.0, U), E2(pow, -2, -1075, -0.0, U),
    E2(pow, 4, 0.5, 2, 0), E2(pow, QN, 1, QN, 0),

    E2(fmod, 0.0, 3, 0.0, 0), E2(fmod, -0.0, 3, -0.0, 0), E2(fmod, INF, 1, QN, I), E2(fmod, 1, 0.0, QN, I),
    E2(fmod, 1, INF, 1, 0), E2(fmod, -5, 3, -2, 0), E2(fmod, 5.5, -2, 1.5, 0), E2(fmod, -6, 3, -0.0, 0),
    E2(fmod, 0x1p1023, 0x1p-1074, 0.0, 0),
    E2(remainder, 5, 3, -1, 0), E2(remainder, -6, 3, -0.0, 0), E2(remainder, 1, 0.0, QN, I),
    E2(remainder, INF, 1, QN, I), E2(remainder, 3, 2, -1, 0), E2(remainder, 5, 2, 1, 0),
    E2(remainder, 1, INF, 1, 0),

    E1(floor, -0.5, -1, 0), E1(floor, -0.0, -0.0, 0), E1(floor, INF, INF, 0), E1(floor, 0.5, 0.0, ANY),
    E1(floor, -0x1.fffffffffffffp51, -0x1p52, ANY), E1(floor, 1e300, 1e300, 0),
    E1(ceil, -0.5, -0.0, ANY), E1(ceil, 0.5, 1, ANY), E1(ceil, -0.0, -0.0, 0), E1(ceil, -INF, -INF, 0),
    E1(ceil, 0x1.fffffffffffffp51, 0x1p52, ANY),
    E1(trunc, -0.7, -0.0, ANY), E1(trunc, 0.7, 0.0, ANY), E1(trunc, 1e300, 1e300, 0), E1(trunc, -INF, -INF, 0),
    E1(round, 0.5, 1, ANY), E1(round, -0.5, -1, ANY), E1(round, 2.5, 3, ANY), E1(round, -0.0, -0.0, 0),
    E1(round, 0x1.fffffffffffffp-2, 0.0, ANY), E1(round, -0.25, -0.0, ANY),
    E1(round, 0x1.fffffffffffffp51, 0x1p52, ANY),
    E1(rint, 2.5, 2, ANY), E1(rint, 3.5, 4, ANY), E1(rint, -0.5, -0.0, ANY), E1(rint, -0.0, -0.0, 0),
    E1(nearbyint, 2.5, 2, 0), E1(nearbyint, -0.5, -0.0, 0),

    E2(copysign, 1, -0.0, -1, 0), E2(copysign, -INF, 1, INF, 0),
    E2(fmax, QN, 1, 1, 0), E2(fmax, 1, QN, 1, 0), E2(fmax, -0.0, 0.0, 0.0, 0), E2(fmax, 0.0, -0.0, 0.0, 0),
    E2(fmin, QN, 1, 1, 0), E2(fmin, 1, QN, 1, 0), E2(fmin, -0.0, 0.0, -0.0, 0), E2(fmin, 0.0, -0.0, -0.0, 0),
    E2(fdim, 5, 3, 2, 0), E2(fdim, 3, 5, 0.0, 0), E2(fdim, INF, INF, 0.0, 0), E2(fdim, QN, 1, QN, 0),

    E1(erf, 0.0, 0.0, 0), E1(erf, -0.0, -0.0, 0), E1(erf, INF, 1, 0), E1(erf, -INF, -1, 0),
    E1(erfc, INF, 0.0, 0), E1(erfc, -INF, 2, 0), E1(erfc, 30, 0.0, U),
    E1(tgamma, 0.0, INF, Z), E1(tgamma, -0.0, -INF, Z), E1(tgamma, -1, QN, I), E1(tgamma, -INF, QN, I),
    E1(tgamma, INF, INF, 0), E1(tgamma, 5, 24, 0), E1(tgamma, 172, INF, O),
    E1(lgamma, 1, 0.0, 0), E1(lgamma, 2, 0.0, 0), E1(lgamma, 0.0, INF, Z), E1(lgamma, -1, INF, Z),
    E1(lgamma, -INF, INF, 0), E1(lgamma, INF, INF, 0),
};

static int same(double got, double want)
{
    if (isnan(want))
        return isnan(got);
    return memcmp(&got, &want, sizeof got) == 0;
}

static const char *flag_str(int f, char *buf)
{
    buf[0] = 0;
    if (f & FE_INVALID) strcat(buf, "I");
    if (f & FE_DIVBYZERO) strcat(buf, "Z");
    if (f & FE_OVERFLOW) strcat(buf, "O");
    if (f & FE_UNDERFLOW) strcat(buf, "U");
    if (!buf[0]) strcat(buf, "-");
    return buf;
}

static int flag_fails, errno_fails;

static const char *errno_str(int e)
{
    return e == 0 ? "0" : e == EDOM ? "EDOM" : e == ERANGE ? "ERANGE" : "?";
}

static void check(const char *what, double got, double want, int got_fl, int want_fl)
{
    char a[8], b[8];
    int got_errno = errno;
    if (!same(got, want)) {
        TEST_FAIL("%-28s = %a, want %a", what, got, want);
        return;
    }
    if (want_fl != ANY && (got_fl & FE_CHECKED) != want_fl) {
        flag_fails++;
        TEST_FAIL("%-28s flags %s, want %s", what, flag_str(got_fl, a), flag_str(want_fl, b));
        return;
    }
    if (want_fl != ANY) {
        int want_errno = (want_fl & I) ? EDOM : (want_fl & (Z | O | U)) ? ERANGE : 0;
        if (got_errno != want_errno) {
            errno_fails++;
            TEST_FAIL("%-28s errno %s, want %s", what, errno_str(got_errno), errno_str(want_errno));
            return;
        }
    }
    TEST_PASS();
}

static void run_table(void)
{
    for (size_t i = 0; i < sizeof edges / sizeof edges[0]; i++) {
        const struct edge *e = &edges[i];
        const struct math_fn *f = math_fn_find(e->fn);
        char what[96];
        if (!f || !f->impl[T_DOUBLE]) {
            TEST_FAIL("%s: missing", e->fn);
            continue;
        }
        volatile double x = e->x, y = e->y, r;
        if (f->nargs == 1)
            snprintf(what, sizeof what, "%s(%a)", e->fn, e->x);
        else
            snprintf(what, sizeof what, "%s(%a, %a)", e->fn, e->x, e->y);
        feclearexcept(FE_ALL_EXCEPT);
        errno = 0;
        if (f->nargs == 1)
            r = ((double (*)(double))f->impl[T_DOUBLE])(x);
        else
            r = ((double (*)(double, double))f->impl[T_DOUBLE])(x, y);
        check(what, r, e->want, fetestexcept(FE_ALL_EXCEPT), e->flags);
    }
}

#define NEED(fn) if (!fn) { TEST_FAIL(#fn ": missing"); return; }

static void run_misc(void)
{
    double ip, r;
    int e, q;

    NEED(pc_modf);
    r = pc_modf(INF, &ip);       check("modf(inf) frac", r, 0.0, 0, ANY);   check("modf(inf) int", ip, INF, 0, ANY);
    r = pc_modf(-INF, &ip);      check("modf(-inf) frac", r, -0.0, 0, ANY); check("modf(-inf) int", ip, -INF, 0, ANY);
    r = pc_modf(-3.0, &ip);      check("modf(-3) frac", r, -0.0, 0, ANY);   check("modf(-3) int", ip, -3, 0, ANY);
    r = pc_modf(-3.5, &ip);      check("modf(-3.5) frac", r, -0.5, 0, ANY); check("modf(-3.5) int", ip, -3, 0, ANY);
    r = pc_modf(QN, &ip);        check("modf(nan) frac", r, QN, 0, ANY);    check("modf(nan) int", ip, QN, 0, ANY);

    NEED(pc_frexp);
    r = pc_frexp(0x1p-1074, &e); check("frexp(0x1p-1074)", r, 0.5, 0, ANY);
    if (e != -1073) TEST_FAIL("frexp(0x1p-1074) exp = %d, want -1073", e); else TEST_PASS();
    r = pc_frexp(-0.0, &e);      check("frexp(-0)", r, -0.0, 0, ANY);
    if (e != 0) TEST_FAIL("frexp(-0) exp = %d, want 0", e); else TEST_PASS();

    NEED(pc_ldexp);
    feclearexcept(FE_ALL_EXCEPT); errno = 0; r = pc_ldexp(1, -1075);
    check("ldexp(1, -1075)", r, 0.0, fetestexcept(FE_ALL_EXCEPT), U);
    feclearexcept(FE_ALL_EXCEPT); errno = 0; r = pc_ldexp(1, 1024);
    check("ldexp(1, 1024)", r, INF, fetestexcept(FE_ALL_EXCEPT), O);
    feclearexcept(FE_ALL_EXCEPT); errno = 0; r = pc_ldexp(0x1.8p-1023, -52);
    check("ldexp(0x1.8p-1023, -52)", r, 0x1p-1074, fetestexcept(FE_ALL_EXCEPT), U);
    r = pc_ldexp(-0.0, 5);       check("ldexp(-0, 5)", r, -0.0, 0, ANY);
    r = pc_ldexp(0x1p-1074, 1074); check("ldexp(0x1p-1074, 1074)", r, 1, 0, ANY);
    r = pc_ldexp(1, INT_MIN);    check("ldexp(1, INT_MIN)", r, 0.0, 0, ANY);
    r = pc_ldexp(0x1p-1074, INT_MAX); check("ldexp(min, INT_MAX)", r, INF, 0, ANY);

    NEED(pc_ilogb);
    if (pc_ilogb(0.0) != FP_ILOGB0) TEST_FAIL("ilogb(0) = %d", pc_ilogb(0.0)); else TEST_PASS();
    if (pc_ilogb(QN) != FP_ILOGBNAN) TEST_FAIL("ilogb(nan) = %d", pc_ilogb(QN)); else TEST_PASS();
    if (pc_ilogb(INF) != INT_MAX) TEST_FAIL("ilogb(inf) = %d", pc_ilogb(INF)); else TEST_PASS();
    if (pc_ilogb(0x1p-1074) != -1074) TEST_FAIL("ilogb(0x1p-1074) = %d", pc_ilogb(0x1p-1074)); else TEST_PASS();
    NEED(pc_logb);
    feclearexcept(FE_ALL_EXCEPT); errno = 0; r = pc_logb(0.0);
    check("logb(0)", r, -INF, fetestexcept(FE_ALL_EXCEPT), Z);
    r = pc_logb(-INF);           check("logb(-inf)", r, INF, 0, ANY);
    r = pc_logb(0x1p-1074);      check("logb(0x1p-1074)", r, -1074, 0, ANY);

    NEED(pc_lrint);
    feclearexcept(FE_ALL_EXCEPT); (void)pc_lrint(QN);
    if (!fetestexcept(FE_INVALID)) TEST_FAIL("lrint(nan) does not raise FE_INVALID"); else TEST_PASS();
    feclearexcept(FE_ALL_EXCEPT); (void)pc_lrint(1e30);
    if (!fetestexcept(FE_INVALID)) TEST_FAIL("lrint(1e30) does not raise FE_INVALID"); else TEST_PASS();
    if (pc_lrint(2.5) != 2) TEST_FAIL("lrint(2.5) = %ld", pc_lrint(2.5)); else TEST_PASS();
    NEED(pc_lround);
    if (pc_lround(2.5) != 3) TEST_FAIL("lround(2.5) = %ld", pc_lround(2.5)); else TEST_PASS();
    if (pc_lround(-2.5) != -3) TEST_FAIL("lround(-2.5) = %ld", pc_lround(-2.5)); else TEST_PASS();
    feclearexcept(FE_ALL_EXCEPT); (void)pc_lround(INF);
    if (!fetestexcept(FE_INVALID)) TEST_FAIL("lround(inf) does not raise FE_INVALID"); else TEST_PASS();
    NEED(pc_llround);
    if (pc_llround(-0.5) != -1) TEST_FAIL("llround(-0.5) = %lld", pc_llround(-0.5)); else TEST_PASS();

    NEED(pc_remquo);
    r = pc_remquo(5, 3, &q);     check("remquo(5, 3)", r, -1, 0, ANY);
    if ((q & 7) != 2) TEST_FAIL("remquo(5, 3) quo = %d, want ...010", q); else TEST_PASS();
    r = pc_remquo(-7, 2, &q);    check("remquo(-7, 2)", r, 1, 0, ANY);
    if (q >= 0 || (-q & 7) != 4) TEST_FAIL("remquo(-7, 2) quo = %d, want -(...100)", q); else TEST_PASS();

    NEED(pc_nextafter);
    feclearexcept(FE_ALL_EXCEPT); errno = 0; r = pc_nextafter(0.0, 1);
    check("nextafter(0, 1)", r, 0x1p-1074, fetestexcept(FE_ALL_EXCEPT), U);
    r = pc_nextafter(1, 2);      check("nextafter(1, 2)", r, 0x1.0000000000001p0, 0, ANY);
    r = pc_nextafter(1, 0);      check("nextafter(1, 0)", r, 0x1.fffffffffffffp-1, 0, ANY);
    r = pc_nextafter(-0.0, 0.0); check("nextafter(-0, +0)", r, 0.0, 0, ANY);
    feclearexcept(FE_ALL_EXCEPT); errno = 0; r = pc_nextafter(DBL_MAX, INF);
    check("nextafter(DBL_MAX, inf)", r, INF, fetestexcept(FE_ALL_EXCEPT), O);

    NEED(pc_fma);
    r = pc_fma(1 + 0x1p-52, 1 - 0x1p-52, -1); check("fma(1+e, 1-e, -1)", r, -0x1p-104, 0, ANY);
    r = pc_fma(0x1p-1074, 0.5, 0.0); check("fma(min, 0.5, 0)", r, 0.0, 0, ANY);
    r = pc_fma(0x1p-1074, 3, 0x1p-1074); check("fma subnormal", r, 0x1p-1072, 0, ANY);
    feclearexcept(FE_ALL_EXCEPT); errno = 0; r = pc_fma(INF, 0.0, 1);
    check("fma(inf, 0, 1)", r, QN, fetestexcept(FE_ALL_EXCEPT), I);
    r = pc_fma(DBL_MAX, 2, -DBL_MAX); check("fma(max, 2, -max)", r, DBL_MAX, 0, ANY);

    NEED(pc_nan);
    r = pc_nan("");
    if (!isnan(r)) TEST_FAIL("nan(\"\") is not a NaN"); else TEST_PASS();
    r = pc_nan("0x123");
    uint64_t bits;
    memcpy(&bits, &r, sizeof bits);
    if ((bits & 0xfffffffffffffull) != (0x8000000000000ull | 0x123)) TEST_FAIL("nan(\"0x123\") payload = %#llx", (unsigned long long)bits);
    else TEST_PASS();
}

static void run_missing(void)
{
    static const char *type_name[T_COUNT] = { "", "f", "l" };
    for (int i = 0; i < math_fn_count; i++)
        for (int t = 0; t < T_COUNT; t++) {
            if (math_fns[i].impl[t]) TEST_PASS();
            else TEST_FAIL("%s%s: missing (declared in math.h?)", math_fns[i].name, type_name[t]);
        }
}

int main(void)
{
    run_table();
    run_misc();
    run_missing();
    if (flag_fails || errno_fails)
        printf("\n(%d failures are FE_* flags only, %d errno only)\n", flag_fails, errno_fails);
    return test_summary("math edge");
}
