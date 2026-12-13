#include <string.h>
#include "funcs.h"

static int pc_mpfr_lgamma(mpfr_ptr r, mpfr_srcptr a, mpfr_rnd_t m)
{
    int sign;
    return mpfr_lgamma(r, &sign, a, m);
}

static int pc_mpfr_floor(mpfr_ptr r, mpfr_srcptr a, mpfr_rnd_t m) { return mpfr_floor(r, a); }
static int pc_mpfr_ceil(mpfr_ptr r, mpfr_srcptr a, mpfr_rnd_t m) { return mpfr_ceil(r, a); }
static int pc_mpfr_trunc(mpfr_ptr r, mpfr_srcptr a, mpfr_rnd_t m) { return mpfr_trunc(r, a); }
static int pc_mpfr_round(mpfr_ptr r, mpfr_srcptr a, mpfr_rnd_t m) { return mpfr_round(r, a); }
static int pc_mpfr_rint(mpfr_ptr r, mpfr_srcptr a, mpfr_rnd_t m) { return mpfr_rint(r, a, MPFR_RNDN); }

const struct math_fn math_fns[] = {
#define X1(n, m, lo, hi, lim) \
    { #n, 1, { (void *)pc_##n, (void *)pc_##n##f, (void *)pc_##n##l }, m, 0, lo, hi, 0, 0, lim },
#define X2(n, m, l1, h1, l2, h2, lim) \
    { #n, 2, { (void *)pc_##n, (void *)pc_##n##f, (void *)pc_##n##l }, 0, m, l1, h1, l2, h2, lim },
#include "funcs.def"
#undef X1
#undef X2
};

const int math_fn_count = sizeof(math_fns) / sizeof(math_fns[0]);

const struct math_fn *math_fn_find(const char *name)
{
    for (int i = 0; i < math_fn_count; i++)
        if (strcmp(math_fns[i].name, name) == 0)
            return &math_fns[i];
    return 0;
}
