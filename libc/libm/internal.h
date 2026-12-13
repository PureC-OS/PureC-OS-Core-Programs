// PureC libm: общая кухня для всех функций. Битовый доступ к числам,
// ошибки (errno + FE-флаги разом, как math_errhandling = MATH_ERRNO |
// MATH_ERREXCEPT) и сужение double -> float без потери errno.

#ifndef PC_LIBM_INTERNAL_H
#define PC_LIBM_INTERNAL_H

#include <stdint.h>
#include "../include/hosted/errno.h"
#include "../include/hosted/math.h"

#define PCM_HIDDEN __attribute__((visibility("hidden")))

static inline uint64_t asu64(double x)
{
    union { double d; uint64_t u; } v = { x };
    return v.u;
}

static inline double asf64(uint64_t u)
{
    union { uint64_t u; double d; } v = { u };
    return v.d;
}

static inline uint32_t asu32(float x)
{
    union { float f; uint32_t u; } v = { x };
    return v.u;
}

static inline float asf32(uint32_t u)
{
    union { uint32_t u; float f; } v = { u };
    return v.f;
}

// Компилятор любит выкидывать «бесполезные» вычисления, а нам они нужны
// ради флагов. volatile — и хрен он что выкинет.
static inline void force_eval(double x)
{
    volatile double y = x;
    (void)y;
}

// Все возвращают готовый результат, так что пишется просто
// `return pcm_overflow(sign);`. sign != 0 значит отрицательный.
PCM_HIDDEN double pcm_domain(double x);      // NaN, FE_INVALID, EDOM (NaN на входе пропускает молча)
PCM_HIDDEN double pcm_pole(uint32_t sign);   // ±inf, FE_DIVBYZERO, ERANGE
PCM_HIDDEN double pcm_overflow(uint32_t sign);  // ±inf, FE_OVERFLOW, ERANGE
PCM_HIDDEN double pcm_underflow(uint32_t sign); // ±0, FE_UNDERFLOW, ERANGE
PCM_HIDDEN double pcm_check_tiny(double y);  // ERANGE, если y субнормаль или 0

// double -> float с правильными errno: переполнение/антипереполнение,
// случившиеся именно при сужении, иначе потерялись бы.
PCM_HIDDEN float pcm_narrowf(double y);

#endif
