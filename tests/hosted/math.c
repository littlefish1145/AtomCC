#include <math.h>
#include <stdio.h>
#include <stddef.h>
#include <limits.h>
#if __has_include(<stdckdint.h>)
#include <stdckdint.h>
#endif

void sort(double *, size_t);

int main(void) {
    double values[] = {sqrt(16), sqrt(4), sqrt(9)};
    sort(values, 3);
    if (values[0] != 2 || values[1] != 3 || values[2] != 4) return 1;
#if __has_include(<stdckdint.h>)
    long s;
    unsigned long u;
    int i = 2;
    if (!ckd_add(&s, LONG_MAX, 1) || s != LONG_MIN) return 2;
    if (ckd_add(&s, -1, 1UL) || s) return 3;
    if (!ckd_sub(&u, 0UL, 1) || u != ULONG_MAX) return 4;
    if (!ckd_mul(&s, LONG_MIN, -1) || s != LONG_MIN) return 5;
    if (ckd_mul(&s, -7, 6UL) || s != -42) return 6;
    if (!ckd_mul(&u, ULONG_MAX, ULONG_MAX) || u != 1) return 7;
    if (ckd_mul(&s, i++, 21) || s != 42 || i != 3) return 8;
#endif
    puts("sorted 3 values");
    return 0;
}
