#ifndef ATOMCC_DECIMAL_CORE_H
#define ATOMCC_DECIMAL_CORE_H

struct __atom_dec {
    int sign;
    int kind; /* 0 finite, 1 infinity, 2 quiet NaN, 3 signaling NaN */
    int exp;
    int len;
    unsigned char d[12200]; /* little-endian decimal digits */
};

void __atom_dec_muldigits(unsigned char *d, int *plen, unsigned long mul);
int __atom_dec_prec(int k);
int __atom_dec_qmin(int k);
int __atom_dec_qmax(int k);
int __atom_dec_bias(int k);
void __atom_dec_trim(struct __atom_dec *x);
void __atom_dec_copy(struct __atom_dec *dst, struct __atom_dec *src);
void __atom_dec_limbs_to_digits(unsigned int *l, struct __atom_dec *x);
void __atom_dec_digits_to_limbs(struct __atom_dec *x, unsigned int *l);
void __atom_dec_decode(int k, unsigned long hi, unsigned long lo, struct __atom_dec *x);
void __atom_dec_encode(int k, struct __atom_dec *x, unsigned long *hi, unsigned long *lo);
int __atom_dec_cmpmag(struct __atom_dec *a, struct __atom_dec *b);
void __atom_dec_addmag(struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r);
void __atom_dec_submag(struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r);
void __atom_dec_mulmag(struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r);
void __atom_dec_finish(int k, struct __atom_dec *x, int sticky);
void __atom_dec_add(int k, struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r);
void __atom_dec_neg(struct __atom_dec *x);
void __atom_dec_sub(int k, struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r);
void __atom_dec_mul(int k, struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r);
int __atom_dec_cmp(struct __atom_dec *a, struct __atom_dec *b);
void __atom_dec_div(int k, struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r);
void __atom_dec_zero(struct __atom_dec *x);
void __atom_dec_from_uint(int k, unsigned long v, struct __atom_dec *r);
void __atom_dec_from_sint(int k, long v, struct __atom_dec *r);
unsigned long __atom_dec_to_uint(int k, struct __atom_dec *x);
long __atom_dec_to_sint(int k, struct __atom_dec *x);
int __atom_dec_truth(struct __atom_dec *x);
unsigned long __atom_dec_ld_bits_hi(long double v);
unsigned long __atom_dec_ld_bits_lo(long double v);
long double __atom_dec_ld_from_bits(unsigned long hi, unsigned long lo);
long double __atom_dec_p10(int bit);
long double __atom_dec_to_ld(int k, struct __atom_dec *x);
double __atom_dec_to_double(int k, struct __atom_dec *x);
float __atom_dec_to_float(int k, struct __atom_dec *x);
void __atom_dec_from_ld(int k, long double v, struct __atom_dec *r);
void __atom_dec_from_double(int k, double v, struct __atom_dec *r);
void __atom_dec_from_float(int k, float v, struct __atom_dec *r);

#endif
