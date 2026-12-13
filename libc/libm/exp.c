// exp и exp2. Схема Танга: x = k*ln2/N + r, |r| <= ln2/(2N), N = 128.
// exp(x) = 2^(k/N) * e^r, 2^(k/N) = 2^(k>>7) * tab[k&127], а e^r - 1 —
// Тейлор 5-й степени: на таком крошечном r хвост ~1e-19, Ремез не нужен.
// Итоговая ошибка ~0.502 ULP.

#include "exp_data.h"

#define N PCM_EXP_N
#define T pcm_exp_data.tab
#define SHIFT 0x1.8p52

#define EXP_OVF 0x1.62e42fefa39efp+9
#define EXP_UFL -0x1.74910d52d3052p+9

// e^r - 1 = r + r^2/2! + r^3/3! + r^4/4! + r^5/5!
#define E2 0.5
#define E3 0x1.5555555555555p-3
#define E4 0x1.5555555555555p-5
#define E5 0x1.1111111111111p-7

// 2^r - 1 = sum (ln2)^n r^n / n!
#define B1 0x1.62e42fefa39efp-1
#define B2 0x1.ebfbdff82c58fp-3
#define B3 0x1.c6b08d704a0c0p-5
#define B4 0x1.3b2ab6fba4e77p-7
#define B5 0x1.5d87fe78a6731p-10

// Результат у границы диапазона: масштаб 2^(k>>7) сам в double не влезает.
// Сверху сдвигаем на 2^1009, снизу на 2^-1022 и аккуратно округляем сразу
// в сетку субнормалей, без двойного округления.
static double scale_special(double tmp, uint64_t sbits, int positive)
{
    if (positive) {
        double scale = asf64(sbits - (1009ull << 52));
        double y = 0x1p1009 * (scale + scale * tmp);
        if (y == INFINITY)
            errno = ERANGE;
        return y;
    }
    double scale = asf64(sbits + (1022ull << 52));
    double y = scale + scale * tmp;
    if (y < 1.0) {
        double y0 = y;
        double lo = scale - y + scale * tmp;
        double hi = 1.0 + y;
        lo = 1.0 - hi + y + lo;
        y = (hi + lo) - 1.0;
        if (y == 0.0)
            y = 0.0;
        if (tmp != 0.0 || y != y0) {
            force_eval(0x1p-1022 * 0x1p-1022);
            errno = ERANGE;
        }
    }
    return 0x1p-1022 * y;
}

static inline double finish(double tmp, uint64_t ki, int special, int positive)
{
    uint64_t j = ki % N;
    uint64_t sbits = asu64(T[j].hi) + ((ki - j) << (52 - PCM_EXP_BITS));
    tmp += T[j].tail;
    if (special)
        return scale_special(tmp, sbits, positive);
    double scale = asf64(sbits);
    return scale + scale * tmp;
}

double exp(double x)
{
    uint64_t ix = asu64(x);
    uint32_t top = (ix >> 52) & 0x7ff;
    int special = 0;

    // |x| < 2^-54 или |x| >= 512 (сюда же inf и NaN)
    if (top - 0x3c9 >= 0x408 - 0x3c9) {
        if (top < 0x3c9)
            return 1.0 + x;
        if (top == 0x7ff)
            return ix == 0xfff0000000000000ull ? 0.0 : x + 1.0;
        if (x > EXP_OVF)
            return pcm_overflow(0);
        if (x < EXP_UFL)
            return pcm_underflow(0);
        special = 1;
    }

    double kd = x * pcm_exp_data.invln2n + SHIFT;
    uint64_t ki = asu64(kd);
    kd -= SHIFT;
    double r = x - kd * pcm_exp_data.ln2hi_n - kd * pcm_exp_data.ln2lo_n;
    double r2 = r * r;
    double tmp = r + r2 * (E2 + r * E3) + r2 * r2 * (E4 + r * E5);
    return finish(tmp, ki, special, kd > 0);
}

double exp2(double x)
{
    uint64_t ix = asu64(x);
    uint32_t top = (ix >> 52) & 0x7ff;
    int special = 0;

    if (top - 0x3c9 >= 0x408 - 0x3c9) {
        if (top < 0x3c9)
            return 1.0 + x;
        if (top == 0x7ff)
            return ix == 0xfff0000000000000ull ? 0.0 : x + 1.0;
        if (x >= 1024.0)
            return pcm_overflow(0);
        if (x <= -1075.0)
            return pcm_underflow(0);
        special = 1;
    }

    // x*N точно (степень двойки), r = x - k/N тоже точно.
    double kd = x * N + SHIFT;
    uint64_t ki = asu64(kd);
    kd -= SHIFT;
    double r = x - kd * (1.0 / N);
    double r2 = r * r;
    double tmp = r * B1 + r2 * (B2 + r * B3) + r2 * r2 * (B4 + r * B5);
    return finish(tmp, ki, special, kd > 0);
}

float expf(float x)
{
    return pcm_narrowf(exp(x));
}

float exp2f(float x)
{
    return pcm_narrowf(exp2(x));
}
