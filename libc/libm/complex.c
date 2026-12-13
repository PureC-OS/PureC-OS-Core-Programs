#include "../include/hosted/complex.h"

double creal(double _Complex z) { return __real__ z; }
float crealf(float _Complex z) { return __real__ z; }
long double creall(long double _Complex z) { return __real__ z; }

double cimag(double _Complex z) { return __imag__ z; }
float cimagf(float _Complex z) { return __imag__ z; }
long double cimagl(long double _Complex z) { return __imag__ z; }

double _Complex conj(double _Complex z) { return __builtin_complex(__real__ z, -__imag__ z); }
float _Complex conjf(float _Complex z) { return __builtin_complex(__real__ z, -__imag__ z); }
long double _Complex conjl(long double _Complex z) { return __builtin_complex(__real__ z, -__imag__ z); }

double _Complex cproj(double _Complex z)
{
    if (__builtin_isinf(__real__ z) || __builtin_isinf(__imag__ z))
        return __builtin_complex(__builtin_inf(), __builtin_copysign(0.0, __imag__ z));
    return z;
}

float _Complex cprojf(float _Complex z)
{
    if (__builtin_isinf(__real__ z) || __builtin_isinf(__imag__ z))
        return __builtin_complex(__builtin_inff(), __builtin_copysignf(0.0f, __imag__ z));
    return z;
}

long double _Complex cprojl(long double _Complex z)
{
    if (__builtin_isinf(__real__ z) || __builtin_isinf(__imag__ z))
        return __builtin_complex(__builtin_infl(), __builtin_copysignl(0.0L, __imag__ z));
    return z;
}
