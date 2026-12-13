#include "internal.h"

static void set_errno(int e)
{
    errno = e;
}

double pcm_domain(double x)
{
    if (x != x)
        return x + x;
    set_errno(EDOM);
    volatile double z = 0.0;
    return z / z;
}

double pcm_pole(uint32_t sign)
{
    set_errno(ERANGE);
    volatile double z = 0.0;
    return (sign ? -1.0 : 1.0) / z;
}

double pcm_overflow(uint32_t sign)
{
    set_errno(ERANGE);
    volatile double big = 0x1p1023;
    return (sign ? -big : big) * big;
}

double pcm_underflow(uint32_t sign)
{
    set_errno(ERANGE);
    volatile double tiny = 0x1p-1022;
    return (sign ? -tiny : tiny) * tiny;
}

double pcm_check_tiny(double y)
{
    if (y == 0.0 || (asu64(y) & 0x7ff0000000000000ull) == 0)
        set_errno(ERANGE);
    return y;
}

float pcm_narrowf(double y)
{
    float r = (float)y;
    uint32_t top = (asu32(r) >> 23) & 0xff;
    if (top == 0xff && (asu32(r) & 0x7fffff) == 0 && (asu64(y) & 0x7fffffffffffffffull) != 0x7ff0000000000000ull)
        set_errno(ERANGE);
    else if (top == 0 && y != 0.0 && (double)r != y)
        set_errno(ERANGE);
    return r;
}
