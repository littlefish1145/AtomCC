void __atom_dec_begin(void) {
    __atom_dec_round_mode = __atom_round_mode();
    __atom_dec_exceptions = 0;
}
int __atom_dec_end(void) {
    int m = __atom_dec_exceptions;
    if (m) {
        __atom_dec_exceptions = 0;
        __atom_fp_raise(m);
    }
    return 0;
}
void __atom_dec_add32(unsigned int *a, unsigned int *b, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    __atom_dec_add(0, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &r, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_sub32(unsigned int *a, unsigned int *b, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    __atom_dec_sub(0, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &r, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_mul32(unsigned int *a, unsigned int *b, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    __atom_dec_mul(0, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &r, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_div32(unsigned int *a, unsigned int *b, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    __atom_dec_div(0, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &r, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

int __atom_dec_eq32(unsigned int *a, unsigned int *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    c = __atom_dec_cmp(&x, &y);
    return (__atom_dec_end(), c == 0);
}

int __atom_dec_ne32(unsigned int *a, unsigned int *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    c = __atom_dec_cmp(&x, &y);
    return (__atom_dec_end(), c != 0);
}

int __atom_dec_lt32(unsigned int *a, unsigned int *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), c == -1);
}

int __atom_dec_gt32(unsigned int *a, unsigned int *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), c == 1);
}

int __atom_dec_le32(unsigned int *a, unsigned int *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), (c == -1 || c == 0));
}

int __atom_dec_ge32(unsigned int *a, unsigned int *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_decode(0, 0, (unsigned long)(*b), &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), (c == 1 || c == 0));
}

int __atom_dec_truth32(unsigned int *a) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    return (__atom_dec_end(), __atom_dec_truth(&x));
}

void __atom_dec_inc32(unsigned int *a, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec one; struct __atom_dec r;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_from_sint(0, 1, &one);
    __atom_dec_add(0, &x, &one, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &r, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_dec32(unsigned int *a, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec one; struct __atom_dec r;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_from_sint(0, 1, &one);
    __atom_dec_sub(0, &x, &one, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &r, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_add64(unsigned long *a, unsigned long *b, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    __atom_dec_add(1, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &r, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_sub64(unsigned long *a, unsigned long *b, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    __atom_dec_sub(1, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &r, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_mul64(unsigned long *a, unsigned long *b, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    __atom_dec_mul(1, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &r, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_div64(unsigned long *a, unsigned long *b, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    __atom_dec_div(1, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &r, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

int __atom_dec_eq64(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    c = __atom_dec_cmp(&x, &y);
    return (__atom_dec_end(), c == 0);
}

int __atom_dec_ne64(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    c = __atom_dec_cmp(&x, &y);
    return (__atom_dec_end(), c != 0);
}

int __atom_dec_lt64(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), c == -1);
}

int __atom_dec_gt64(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), c == 1);
}

int __atom_dec_le64(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), (c == -1 || c == 0));
}

int __atom_dec_ge64(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_decode(1, 0, *b, &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), (c == 1 || c == 0));
}

int __atom_dec_truth64(unsigned long *a) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(1, 0, *a, &x);
    return (__atom_dec_end(), __atom_dec_truth(&x));
}

void __atom_dec_inc64(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec one; struct __atom_dec r;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_from_sint(1, 1, &one);
    __atom_dec_add(1, &x, &one, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &r, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_dec64(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec one; struct __atom_dec r;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_from_sint(1, 1, &one);
    __atom_dec_sub(1, &x, &one, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &r, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_add128(unsigned long *a, unsigned long *b, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    __atom_dec_add(2, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &r, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_sub128(unsigned long *a, unsigned long *b, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    __atom_dec_sub(2, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &r, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_mul128(unsigned long *a, unsigned long *b, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    __atom_dec_mul(2, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &r, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_div128(unsigned long *a, unsigned long *b, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; struct __atom_dec r;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    __atom_dec_div(2, &x, &y, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &r, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

int __atom_dec_eq128(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    c = __atom_dec_cmp(&x, &y);
    return (__atom_dec_end(), c == 0);
}

int __atom_dec_ne128(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    c = __atom_dec_cmp(&x, &y);
    return (__atom_dec_end(), c != 0);
}

int __atom_dec_lt128(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), c == -1);
}

int __atom_dec_gt128(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), c == 1);
}

int __atom_dec_le128(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), (c == -1 || c == 0));
}

int __atom_dec_ge128(unsigned long *a, unsigned long *b) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec y; int c;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_decode(2, b[1], b[0], &y);
    c = __atom_dec_cmp(&x, &y);
    if (c == 2) __atom_dec_exceptions |= 0x01;
    return (__atom_dec_end(), (c == 1 || c == 0));
}

int __atom_dec_truth128(unsigned long *a) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(2, a[1], a[0], &x);
    return (__atom_dec_end(), __atom_dec_truth(&x));
}

void __atom_dec_inc128(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec one; struct __atom_dec r;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_from_sint(2, 1, &one);
    __atom_dec_add(2, &x, &one, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &r, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_dec128(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; struct __atom_dec one; struct __atom_dec r;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_from_sint(2, 1, &one);
    __atom_dec_sub(2, &x, &one, &r);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &r, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_c32_64(unsigned int *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_finish(1, &x, 0);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &x, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_c32_128(unsigned int *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    __atom_dec_finish(2, &x, 0);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &x, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_c64_32(unsigned long *a, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_finish(0, &x, 0);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &x, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_c64_128(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(1, 0, *a, &x);
    __atom_dec_finish(2, &x, 0);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &x, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_c128_32(unsigned long *a, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_finish(0, &x, 0);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &x, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_c128_64(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(2, a[1], a[0], &x);
    __atom_dec_finish(1, &x, 0);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &x, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_i2d32(long v, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_from_sint(0, v, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &x, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_u2d32(unsigned long v, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_from_uint(0, v, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &x, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_i2d64(long v, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_from_sint(1, v, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &x, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_u2d64(unsigned long v, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_from_uint(1, v, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &x, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_i2d128(long v, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_from_sint(2, v, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &x, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_u2d128(unsigned long v, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_from_uint(2, v, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &x, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_f2d32(unsigned int bits, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    union { unsigned int u; float f; } v; v.u = bits;
    __atom_dec_from_float(0, v.f, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &x, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_d2d32(unsigned long bits, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    union { unsigned long u; double f; } v; v.u = bits;
    __atom_dec_from_double(0, v.f, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &x, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_l2d32(long double *src, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_from_ld(0, *src, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(0, &x, &hi, &lo); *z = (unsigned int)lo; }
    __atom_dec_end();
}

void __atom_dec_f2d64(unsigned int bits, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    union { unsigned int u; float f; } v; v.u = bits;
    __atom_dec_from_float(1, v.f, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &x, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_d2d64(unsigned long bits, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    union { unsigned long u; double f; } v; v.u = bits;
    __atom_dec_from_double(1, v.f, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &x, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_l2d64(long double *src, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_from_ld(1, *src, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(1, &x, &hi, &lo); *z = lo; }
    __atom_dec_end();
}

void __atom_dec_f2d128(unsigned int bits, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    union { unsigned int u; float f; } v; v.u = bits;
    __atom_dec_from_float(2, v.f, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &x, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_d2d128(unsigned long bits, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    union { unsigned long u; double f; } v; v.u = bits;
    __atom_dec_from_double(2, v.f, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &x, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_l2d128(long double *src, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_from_ld(2, *src, &x);
    { unsigned long hi; unsigned long lo; __atom_dec_encode(2, &x, &hi, &lo); z[0] = lo; z[1] = hi; }
    __atom_dec_end();
}

void __atom_dec_32tof(unsigned int *a, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x; union { unsigned int u; float f; } v;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    v.f = __atom_dec_to_float(0, &x); *z = v.u;
    __atom_dec_end();
}

void __atom_dec_32tod(unsigned int *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; union { unsigned long u; double f; } v;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    v.f = __atom_dec_to_double(0, &x); *z = v.u;
    __atom_dec_end();
}

void __atom_dec_32told(unsigned int *a, long double *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    *z = __atom_dec_to_ld(0, &x);
    __atom_dec_end();
}

void __atom_dec_32toi(unsigned int *a, long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    *z = __atom_dec_to_sint(0, &x);
    __atom_dec_end();
}

void __atom_dec_32tou(unsigned int *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(0, 0, (unsigned long)(*a), &x);
    *z = __atom_dec_to_uint(0, &x);
    __atom_dec_end();
}

void __atom_dec_64tof(unsigned long *a, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x; union { unsigned int u; float f; } v;
    __atom_dec_decode(1, 0, *a, &x);
    v.f = __atom_dec_to_float(1, &x); *z = v.u;
    __atom_dec_end();
}

void __atom_dec_64tod(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; union { unsigned long u; double f; } v;
    __atom_dec_decode(1, 0, *a, &x);
    v.f = __atom_dec_to_double(1, &x); *z = v.u;
    __atom_dec_end();
}

void __atom_dec_64told(unsigned long *a, long double *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(1, 0, *a, &x);
    *z = __atom_dec_to_ld(1, &x);
    __atom_dec_end();
}

void __atom_dec_64toi(unsigned long *a, long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(1, 0, *a, &x);
    *z = __atom_dec_to_sint(1, &x);
    __atom_dec_end();
}

void __atom_dec_64tou(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(1, 0, *a, &x);
    *z = __atom_dec_to_uint(1, &x);
    __atom_dec_end();
}

void __atom_dec_128tof(unsigned long *a, unsigned int *z) {
    __atom_dec_begin();
    struct __atom_dec x; union { unsigned int u; float f; } v;
    __atom_dec_decode(2, a[1], a[0], &x);
    v.f = __atom_dec_to_float(2, &x); *z = v.u;
    __atom_dec_end();
}

void __atom_dec_128tod(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x; union { unsigned long u; double f; } v;
    __atom_dec_decode(2, a[1], a[0], &x);
    v.f = __atom_dec_to_double(2, &x); *z = v.u;
    __atom_dec_end();
}

void __atom_dec_128told(unsigned long *a, long double *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(2, a[1], a[0], &x);
    *z = __atom_dec_to_ld(2, &x);
    __atom_dec_end();
}

void __atom_dec_128toi(unsigned long *a, long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(2, a[1], a[0], &x);
    *z = __atom_dec_to_sint(2, &x);
    __atom_dec_end();
}

void __atom_dec_128tou(unsigned long *a, unsigned long *z) {
    __atom_dec_begin();
    struct __atom_dec x;
    __atom_dec_decode(2, a[1], a[0], &x);
    *z = __atom_dec_to_uint(2, &x);
    __atom_dec_end();
}
