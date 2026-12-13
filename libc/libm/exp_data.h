#ifndef PC_LIBM_EXP_DATA_H
#define PC_LIBM_EXP_DATA_H

#include "internal.h"

#define PCM_EXP_BITS 7
#define PCM_EXP_N (1 << PCM_EXP_BITS)

// tab[j]: 2^(j/N) = hi * (1 + tail)
PCM_HIDDEN extern const struct pcm_exp_data {
    double invln2n, ln2hi_n, ln2lo_n;
    struct { double tail, hi; } tab[PCM_EXP_N];
} pcm_exp_data;

#endif
