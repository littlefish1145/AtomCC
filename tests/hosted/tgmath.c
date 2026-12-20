#include <tgmath.h>
static_assert(_Generic(sqrt(4.0f), float: 1, default: 0));
static_assert(_Generic(sqrt(4), double: 1, default: 0));
static_assert(_Generic(sqrt(4.0L), long double: 1, default: 0));
static_assert(_Generic(pow(2.0f, 3), double: 1, default: 0));
static_assert(_Generic(pow(2.0f, 3.0f), float: 1, default: 0));
static_assert(_Generic(pow(2.0fi, 3.0), double _Complex: 1, default: 0));
static_assert(_Generic(fabs(2.0fi), float: 1, default: 0));
#if __GLIBC_USE_IEC_60559_BFP_EXT_C23
#ifndef fadd
#error missing C23 narrowing macros
#endif
static_assert(_Generic(fadd(2, 3.0L), float: 1, default: 0));
static_assert(_Generic(dfma(2, 3.0f, 4.0L), double: 1, default: 0));
static_assert(_Generic(roundeven(2.0f), float: 1, default: 0));
#endif
#if __GLIBC_USE_ISOC23
static_assert(_Generic(fmaximum(2.0f, 3.0f), float: 1, default: 0));
#endif

int main(void) {
    int n = 4, exponent;
    if (sqrt(n++) != 2 || n != 5) return 1;
    if (pow(2.0f, 3) != 8 || fma(2.0f, 3.0f, 4.0L) != 10) return 2;
    if (creal(sqrt(-4.0 + 0.0i)) != 0 || cimag(sqrt(-4.0 + 0.0i)) != 2) return 3;
    if (frexp(4.0f, &exponent) != 0.5f || exponent != 3) return 4;
#if __GLIBC_USE_IEC_60559_BFP_EXT_C23
    long double wide = 0x1p60L + 1.0L;
    if (fadd(wide, -0x1p60L) != 1.0f) return 5;
    if (fsub(7, 4.0f) != 3.0f || dmul(2, 3.0L) != 6.0) return 6;
    if (fsqrt(n++ + 4) != 3.0f || n != 6 || dfma(2, 3, 4) != 10.0) return 7;
    if (roundeven(2.5f) != 2.0f) return 8;
#endif
#if __GLIBC_USE_ISOC23
    if (fmaximum(2.0f, 3.0f) != 3.0f) return 9;
#endif
#if __GLIBC_USE_IEC_60559_FUNCS_EXT_C23
    if (sinpi(0.5f) != 1.0f) return 10;
#endif
    return 0;
}
