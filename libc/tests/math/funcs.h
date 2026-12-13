#ifndef PC_MATH_FUNCS_H
#define PC_MATH_FUNCS_H

#include <mpfr.h>

typedef int (*mpfr1_fn)(mpfr_ptr, mpfr_srcptr, mpfr_rnd_t);
typedef int (*mpfr2_fn)(mpfr_ptr, mpfr_srcptr, mpfr_srcptr, mpfr_rnd_t);

enum { T_DOUBLE, T_FLOAT, T_LDOUBLE, T_COUNT };

struct math_fn {
    const char *name;
    int nargs;
    void *impl[T_COUNT];
    mpfr1_fn ref1;
    mpfr2_fn ref2;
    double lo1, hi1, lo2, hi2;
    double ulp_limit;
};

extern const struct math_fn math_fns[];
extern const int math_fn_count;
const struct math_fn *math_fn_find(const char *name);

/* Our libm, renamed to pc_* by objcopy. Weak, so a missing function shows up
 * as NULL instead of a link error. */
#define X1(n, m, lo, hi, lim) \
    extern double pc_##n(double) __attribute__((weak)); \
    extern float pc_##n##f(float) __attribute__((weak)); \
    extern long double pc_##n##l(long double) __attribute__((weak));
#define X2(n, m, l1, h1, l2, h2, lim) \
    extern double pc_##n(double, double) __attribute__((weak)); \
    extern float pc_##n##f(float, float) __attribute__((weak)); \
    extern long double pc_##n##l(long double, long double) __attribute__((weak));
#include "funcs.def"
#undef X1
#undef X2

extern double pc_ldexp(double, int) __attribute__((weak));
extern double pc_scalbn(double, int) __attribute__((weak));
extern double pc_modf(double, double *) __attribute__((weak));
extern double pc_frexp(double, int *) __attribute__((weak));
extern int pc_ilogb(double) __attribute__((weak));
extern double pc_logb(double) __attribute__((weak));
extern long pc_lrint(double) __attribute__((weak));
extern long pc_lround(double) __attribute__((weak));
extern long long pc_llround(double) __attribute__((weak));
extern double pc_remquo(double, double, int *) __attribute__((weak));
extern double pc_nextafter(double, double) __attribute__((weak));
extern double pc_fma(double, double, double) __attribute__((weak));
extern double pc_nan(const char *) __attribute__((weak));

#endif
