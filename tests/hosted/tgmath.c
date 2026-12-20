#include <tgmath.h>
static_assert(_Generic(sqrt(4.0f), float: 1, default: 0));
static_assert(_Generic(sqrt(4), double: 1, default: 0));
static_assert(_Generic(sqrt(4.0L), long double: 1, default: 0));
static_assert(_Generic(pow(2.0f, 3), double: 1, default: 0));
static_assert(_Generic(pow(2.0f, 3.0f), float: 1, default: 0));
static_assert(_Generic(pow(2.0fi, 3.0), double _Complex: 1, default: 0));
static_assert(_Generic(fabs(2.0fi), float: 1, default: 0));
int main(void) {
    int n = 4, exponent;
    if (sqrt(n++) != 2 || n != 5) return 1;
    if (pow(2.0f, 3) != 8 || fma(2.0f, 3.0f, 4.0L) != 10) return 2;
    if (creal(sqrt(-4.0 + 0.0i)) != 0 || cimag(sqrt(-4.0 + 0.0i)) != 2) return 3;
    if (frexp(4.0f, &exponent) != 0.5f || exponent != 3) return 4;
    return 0;
}
