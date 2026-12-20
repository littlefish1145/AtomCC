/* Shared IEEE 754-2008 BID decimal engine for constants and runtime helpers. */

#include "decimal_core.h"

static int __atom_dec_round_mode;
int __atom_dec_exceptions;

int __atom_dec_should_round(int sign, int rdigit, int tail, int odd) {
    int dropped = rdigit != 0 || tail;
    int mode = __atom_dec_round_mode;
    if (mode == 1) return sign && dropped;
    if (mode == 2) return !sign && dropped;
    if (mode == 3) return 0;
    return rdigit > 5 || (rdigit == 5 && (tail || odd));
}

void __atom_dec_muldigits(unsigned char *d, int *plen, unsigned long mul) {
    unsigned long carry = 0;
    int len = *plen;
    int i = 0;
    while (i < len) {
        unsigned long v = (unsigned long)d[i] * mul + carry;
        d[i] = (unsigned char)(v % 10);
        carry = v / 10;
        i = i + 1;
    }
    while (carry && len < 12190) {
        d[len] = (unsigned char)(carry % 10);
        carry = carry / 10;
        len = len + 1;
    }
    *plen = len;
}

int __atom_dec_prec(int k) {
    if (k == 0) return 7;
    if (k == 1) return 16;
    return 34;
}

int __atom_dec_qmin(int k) {
    if (k == 0) return -101;
    if (k == 1) return -398;
    return -6176;
}

int __atom_dec_qmax(int k) {
    if (k == 0) return 90;
    if (k == 1) return 369;
    return 6111;
}

int __atom_dec_bias(int k) {
    if (k == 0) return 101;
    if (k == 1) return 398;
    return 6176;
}

void __atom_dec_trim(struct __atom_dec *x) {
    while (x->len > 0 && x->d[x->len - 1] == 0) x->len = x->len - 1;
}

void __atom_dec_copy(struct __atom_dec *dst, struct __atom_dec *src) {
    dst->sign = src->sign;
    dst->kind = src->kind;
    dst->exp = src->exp;
    dst->len = src->len;
    int i = 0;
    while (i < src->len) {
        dst->d[i] = src->d[i];
        i = i + 1;
    }
}

void __atom_dec_limbs_to_digits(unsigned int *l, struct __atom_dec *x) {
    x->len = 0;
    while (l[0] || l[1] || l[2] || l[3]) {
        unsigned long rem = 0;
        int i = 3;
        while (i >= 0) {
            unsigned long v = (rem << 32) | (unsigned long)l[i];
            l[i] = (unsigned int)(v / 10);
            rem = v % 10;
            i = i - 1;
        }
        if (x->len < 176) {
            x->d[x->len] = (unsigned char)rem;
            x->len = x->len + 1;
        }
    }
}

void __atom_dec_digits_to_limbs(struct __atom_dec *x, unsigned int *l) {
    l[0] = 0;
    l[1] = 0;
    l[2] = 0;
    l[3] = 0;
    int i = x->len - 1;
    while (i >= 0) {
        unsigned long carry = x->d[i];
        int j = 0;
        while (j < 4) {
            unsigned long v = (unsigned long)l[j] * 10 + carry;
            l[j] = (unsigned int)(v & 0xffffffffUL);
            carry = v >> 32;
            j = j + 1;
        }
        i = i - 1;
    }
}

void __atom_dec_decode(int k, unsigned long hi, unsigned long lo, struct __atom_dec *x) {
    x->sign = 0;
    x->kind = 0;
    x->exp = 0;
    x->len = 0;
    unsigned long u = lo;
    unsigned long h = hi;
    int comb = 0;
    int sign = 0;
    unsigned int l[4];
    l[0] = 0;
    l[1] = 0;
    l[2] = 0;
    l[3] = 0;
    if (k == 0) {
        u = lo & 0xffffffffUL;
        sign = (int)((u >> 31) & 1);
        comb = (int)((u >> 26) & 31);
        x->sign = sign;
        if (comb == 30) {
            x->kind = 1;
            return;
        }
        if (comb == 31) {
            x->kind = (u & 0x02000000UL) ? 3 : 2;
            return;
        }
        unsigned long c;
        unsigned long e;
        if ((u & 0x60000000UL) == 0x60000000UL) {
            e = (u >> 21) & 255;
            c = (1UL << 23) | (u & ((1UL << 21) - 1));
        } else {
            e = (u >> 23) & 255;
            c = u & ((1UL << 23) - 1);
        }
        l[0] = (unsigned int)(c & 0xffffffffUL);
        x->exp = (int)e - 101;
    } else if (k == 1) {
        sign = (int)((u >> 63) & 1);
        comb = (int)((u >> 58) & 31);
        x->sign = sign;
        if (comb == 30) {
            x->kind = 1;
            return;
        }
        if (comb == 31) {
            x->kind = (u & 0x0200000000000000UL) ? 3 : 2;
            return;
        }
        unsigned long c;
        unsigned long e;
        if ((u & 0x6000000000000000UL) == 0x6000000000000000UL) {
            e = (u >> 51) & 1023;
            c = (1UL << 53) | (u & ((1UL << 51) - 1));
        } else {
            e = (u >> 53) & 1023;
            c = u & ((1UL << 53) - 1);
        }
        l[0] = (unsigned int)(c & 0xffffffffUL);
        l[1] = (unsigned int)(c >> 32);
        x->exp = (int)e - 398;
    } else {
        sign = (int)((h >> 63) & 1);
        comb = (int)((h >> 58) & 31);
        x->sign = sign;
        if (comb == 30) {
            x->kind = 1;
            return;
        }
        if (comb == 31) {
            x->kind = (h & 0x0200000000000000UL) ? 3 : 2;
            return;
        }
        unsigned long e = (h >> 49) & 16383;
        unsigned long chi = h & ((1UL << 49) - 1);
        l[0] = (unsigned int)(lo & 0xffffffffUL);
        l[1] = (unsigned int)(lo >> 32);
        l[2] = (unsigned int)(chi & 0xffffffffUL);
        l[3] = (unsigned int)(chi >> 32);
        x->exp = (int)e - 6176;
    }
    __atom_dec_limbs_to_digits(l, x);
    if (x->len > __atom_dec_prec(k)) x->len = 0;
}

void __atom_dec_encode(int k, struct __atom_dec *x, unsigned long *hi, unsigned long *lo) {
    unsigned long sign = x->sign ? 1UL : 0UL;
    *hi = 0;
    *lo = 0;
    if (x->kind != 0) {
        unsigned long top;
        if (x->kind == 1) top = 0x7800000000000000UL;
        else if (x->kind == 2) top = 0x7c00000000000000UL;
        else top = 0x7e00000000000000UL;
        if (k == 0) *lo = (sign << 31) | (top >> 32);
        else if (k == 1) *lo = (sign << 63) | top;
        else {
            *hi = (sign << 63) | top;
            *lo = 0;
        }
        return;
    }
    unsigned int l[4];
    __atom_dec_digits_to_limbs(x, l);
    int e;
    if (k == 0) {
        unsigned long c = (unsigned long)l[0];
        e = x->exp + 101;
        unsigned long u = sign << 31;
        if (c >= (1UL << 23)) u = u | 0x60000000UL | (((unsigned long)e & 255) << 21) | (c & ((1UL << 21) - 1));
        else u = u | (((unsigned long)e & 255) << 23) | c;
        *lo = u & 0xffffffffUL;
    } else if (k == 1) {
        unsigned long c = ((unsigned long)l[1] << 32) | (unsigned long)l[0];
        e = x->exp + 398;
        unsigned long u = sign << 63;
        if (c >= (1UL << 53)) u = u | 0x6000000000000000UL | (((unsigned long)e & 1023) << 51) | (c & ((1UL << 51) - 1));
        else u = u | (((unsigned long)e & 1023) << 53) | c;
        *lo = u;
    } else {
        unsigned long chi = ((unsigned long)l[3] << 32) | (unsigned long)l[2];
        unsigned long clo = ((unsigned long)l[1] << 32) | (unsigned long)l[0];
        e = x->exp + 6176;
        *hi = (sign << 63) | (((unsigned long)e & 16383) << 49) | chi;
        *lo = clo;
    }
}

int __atom_dec_cmpmag(struct __atom_dec *a, struct __atom_dec *b) {
    if (a->len != b->len) return a->len < b->len ? -1 : 1;
    int i = a->len - 1;
    while (i >= 0) {
        if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
        i = i - 1;
    }
    return 0;
}

void __atom_dec_addmag(struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r) {
    int n = a->len > b->len ? a->len : b->len;
    int carry = 0;
    int i = 0;
    while (i < n || carry) {
        int v = carry;
        if (i < a->len) v = v + a->d[i];
        if (i < b->len) v = v + b->d[i];
        r->d[i] = (unsigned char)(v % 10);
        carry = v / 10;
        i = i + 1;
    }
    r->len = i;
    r->kind = 0;
    r->exp = 0;
    r->sign = 0;
}

/* Requires |a| >= |b|. */
void __atom_dec_submag(struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r) {
    int borrow = 0;
    int i = 0;
    while (i < a->len) {
        int v = a->d[i] - borrow;
        if (i < b->len) v = v - b->d[i];
        if (v < 0) {
            v = v + 10;
            borrow = 1;
        } else borrow = 0;
        r->d[i] = (unsigned char)v;
        i = i + 1;
    }
    r->len = a->len;
    r->kind = 0;
    r->exp = 0;
    r->sign = 0;
    __atom_dec_trim(r);
}

void __atom_dec_mulmag(struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r) {
    int n = a->len + b->len + 2;
    if (n > 176) n = 176;
    int i = 0;
    while (i < n) {
        r->d[i] = 0;
        i = i + 1;
    }
    r->len = n;
    r->kind = 0;
    r->exp = 0;
    r->sign = 0;
    i = 0;
    while (i < a->len) {
        int carry = 0;
        int j = 0;
        while (j < b->len) {
            int pos = i + j;
            if (pos < 176) {
                int v = (int)r->d[pos] + (int)a->d[i] * (int)b->d[j] + carry;
                r->d[pos] = (unsigned char)(v % 10);
                carry = v / 10;
            }
            j = j + 1;
        }
        int k = i + b->len;
        while (carry && k < 176) {
            int v = (int)r->d[k] + carry;
            r->d[k] = (unsigned char)(v % 10);
            carry = v / 10;
            k = k + 1;
        }
        i = i + 1;
    }
    __atom_dec_trim(r);
}

void __atom_dec_finish(int k, struct __atom_dec *x, int sticky) {
    if (x->kind != 0) return;
    int p = __atom_dec_prec(k);
    int qmin = __atom_dec_qmin(k);
    int qmax = __atom_dec_qmax(k);
    __atom_dec_trim(x);
    int was_nonzero = x->len != 0;
    int lost = 0;
    while (x->len > 0) {
        int drop = 0;
        if (x->len > p) drop = x->len - p;
        if (x->exp < qmin && qmin - x->exp > drop) drop = qmin - x->exp;
        if (!drop) break;
        if (drop >= x->len) {
            int rdigit = 0;
            int tail = sticky;
            int i;
            if (drop == x->len) {
                rdigit = (int)x->d[x->len - 1];
                i = 0;
                while (i < x->len - 1) {
                    if (x->d[i]) tail = 1;
                    i = i + 1;
                }
            }
            if (rdigit || tail) lost = 1;
            x->len = 0;
            x->exp = x->exp + drop;
            sticky = 0;
            if (__atom_dec_should_round(x->sign, rdigit, tail, 0)) {
                x->len = 1;
                x->d[0] = 1;
            }
        } else {
            int rdigit = (int)x->d[drop - 1];
            int tail = sticky;
            int i = 0;
            while (i < drop - 1) {
                if (x->d[i]) tail = 1;
                i = i + 1;
            }
            if (rdigit || tail) lost = 1;
            int odd = (int)x->d[drop] & 1;
            int up = __atom_dec_should_round(x->sign, rdigit, tail, odd);
            i = 0;
            while (i < x->len - drop) {
                x->d[i] = x->d[i + drop];
                i = i + 1;
            }
            x->len = x->len - drop;
            x->exp = x->exp + drop;
            sticky = 0;
            if (up) {
                i = 0;
                while (i < x->len) {
                    if (x->d[i] < 9) {
                        x->d[i] = (unsigned char)(x->d[i] + 1);
                        break;
                    }
                    x->d[i] = 0;
                    i = i + 1;
                }
                if (i == x->len) {
                    x->d[x->len] = 1;
                    x->len = x->len + 1;
                }
            }
        }
    }
    if (lost) __atom_dec_exceptions |= 0x20;
    if (x->len == 0) {
        if (was_nonzero && lost) __atom_dec_exceptions |= 0x10;
        if (x->exp < qmin) x->exp = qmin;
        if (x->exp > qmax) x->exp = qmax;
        return;
    }
    if (x->exp == qmin && x->len < p && lost) __atom_dec_exceptions |= 0x10;
    if (x->exp > qmax) {
        while (x->exp > qmax && x->len < p) {
            int i = x->len - 1;
            while (i >= 0) {
                x->d[i + 1] = x->d[i];
                i = i - 1;
            }
            x->d[0] = 0;
            x->len = x->len + 1;
            x->exp = x->exp - 1;
        }
        if (x->exp > qmax) {
            __atom_dec_exceptions |= 0x28;
            int mode = __atom_dec_round_mode;
            int inf = 1;
            if (mode == 3) inf = 0;
            else if (mode == 1) inf = x->sign;
            else if (mode == 2) inf = !x->sign;
            if (inf) {
                x->kind = 1;
                x->len = 0;
                x->exp = 0;
            } else {
                int i = 0;
                while (i < p) {
                    x->d[i] = 9;
                    i = i + 1;
                }
                x->len = p;
                x->exp = qmax;
            }
        }
    }
}

void __atom_dec_add(int k, struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r) {
    r->sign = 0;
    r->kind = 0;
    r->exp = 0;
    r->len = 0;
    if (a->kind >= 2 || b->kind >= 2) {
        if (a->kind == 3 || b->kind == 3) __atom_dec_exceptions |= 0x01;
        r->kind = 2;
        return;
    }
    if (a->kind == 1 || b->kind == 1) {
        if (a->kind == 1 && b->kind == 1 && a->sign != b->sign) {
            __atom_dec_exceptions |= 0x01;
            r->kind = 2;
            return;
        }
        r->kind = 1;
        r->sign = a->kind == 1 ? a->sign : b->sign;
        return;
    }
    if (a->len == 0 && b->len == 0) {
        r->exp = a->exp < b->exp ? a->exp : b->exp;
        r->sign = a->sign == b->sign ? a->sign : 0;
        __atom_dec_finish(k, r, 0);
        return;
    }
    struct __atom_dec aa;
    struct __atom_dec bb;
    __atom_dec_copy(&aa, a);
    __atom_dec_copy(&bb, b);
    __atom_dec_trim(&aa);
    __atom_dec_trim(&bb);
    if (aa.len == 0) {
        __atom_dec_copy(r, &bb);
        __atom_dec_finish(k, r, 0);
        return;
    }
    if (bb.len == 0) {
        __atom_dec_copy(r, &aa);
        __atom_dec_finish(k, r, 0);
        return;
    }
    int q = aa.exp < bb.exp ? aa.exp : bb.exp;
    int diff = aa.exp - bb.exp;
    if (diff > 110 || diff < -110) {
        if (diff > 0) __atom_dec_copy(r, &aa);
        else __atom_dec_copy(r, &bb);
        int p = __atom_dec_prec(k);
        while (r->len > 0 && r->len < p) {
            int i = r->len - 1;
            while (i >= 0) {
                r->d[i + 1] = r->d[i];
                i = i - 1;
            }
            r->d[0] = 0;
            r->len = r->len + 1;
            r->exp = r->exp - 1;
        }
        __atom_dec_finish(k, r, 0);
        return;
    }
    if (diff > 0) {
        int n = aa.len + diff;
        if (n > 170) n = 170;
        if (n > aa.len) {
            int i = aa.len - 1;
            while (i >= 0) {
                aa.d[i + diff] = aa.d[i];
                i = i - 1;
            }
            i = 0;
            while (i < diff && i < 170) {
                aa.d[i] = 0;
                i = i + 1;
            }
            aa.len = n;
        }
    } else if (diff < 0) {
        int d = -diff;
        int n = bb.len + d;
        if (n > 170) n = 170;
        if (n > bb.len) {
            int i = bb.len - 1;
            while (i >= 0) {
                bb.d[i + d] = bb.d[i];
                i = i - 1;
            }
            i = 0;
            while (i < d && i < 170) {
                bb.d[i] = 0;
                i = i + 1;
            }
            bb.len = n;
        }
    }
    aa.exp = q;
    bb.exp = q;
    if (aa.sign == bb.sign) {
        __atom_dec_addmag(&aa, &bb, r);
        r->sign = aa.sign;
    } else {
        int c = __atom_dec_cmpmag(&aa, &bb);
        if (c >= 0) {
            __atom_dec_submag(&aa, &bb, r);
            r->sign = aa.sign;
        } else {
            __atom_dec_submag(&bb, &aa, r);
            r->sign = bb.sign;
        }
        if (r->len == 0) r->sign = 0;
    }
    r->exp = q;
    __atom_dec_finish(k, r, 0);
}

void __atom_dec_neg(struct __atom_dec *x) {
    if (x->kind == 0 || x->kind == 1) x->sign = !x->sign;
    else x->sign = !x->sign;
}

void __atom_dec_sub(int k, struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r) {
    struct __atom_dec bb;
    __atom_dec_copy(&bb, b);
    __atom_dec_neg(&bb);
    __atom_dec_add(k, a, &bb, r);
}

void __atom_dec_mul(int k, struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r) {
    r->sign = 0;
    r->kind = 0;
    r->exp = 0;
    r->len = 0;
    if (a->kind >= 2 || b->kind >= 2) {
        if (a->kind == 3 || b->kind == 3) __atom_dec_exceptions |= 0x01;
        r->kind = 2;
        return;
    }
    if (a->kind == 1 || b->kind == 1) {
        if ((a->kind == 0 && a->len == 0) || (b->kind == 0 && b->len == 0)) {
            __atom_dec_exceptions |= 0x01;
            r->kind = 2;
            return;
        }
        r->kind = 1;
        r->sign = a->sign ^ b->sign;
        return;
    }
    r->sign = a->sign ^ b->sign;
    if (a->len == 0 || b->len == 0) {
        r->exp = a->exp + b->exp;
        __atom_dec_finish(k, r, 0);
        return;
    }
    __atom_dec_mulmag(a, b, r);
    r->sign = a->sign ^ b->sign;
    r->exp = a->exp + b->exp;
    __atom_dec_finish(k, r, 0);
}

int __atom_dec_cmp(struct __atom_dec *a, struct __atom_dec *b) {
    if (a->kind >= 2 || b->kind >= 2) {
        if (a->kind == 3 || b->kind == 3) __atom_dec_exceptions |= 0x01;
        return 2;
    }
    if (a->kind == 1 || b->kind == 1) {
        if (a->kind == 1 && b->kind == 1) {
            if (a->sign == b->sign) return 0;
            return a->sign ? -1 : 1;
        }
        if (a->kind == 1) return a->sign ? -1 : 1;
        return b->sign ? 1 : -1;
    }
    int az = a->len == 0;
    int bz = b->len == 0;
    if (az && bz) return 0;
    if (a->sign != b->sign) return a->sign ? -1 : 1;
    if (az) return a->sign ? 1 : -1;
    if (bz) return b->sign ? -1 : 1;
    int ea = a->exp + a->len - 1;
    int eb = b->exp + b->len - 1;
    int res = 0;
    if (ea != eb) res = ea < eb ? -1 : 1;
    else {
        int n = a->len > b->len ? a->len : b->len;
        int i = 0;
        while (i < n) {
            int da = i < a->len ? a->d[a->len - 1 - i] : 0;
            int db = i < b->len ? b->d[b->len - 1 - i] : 0;
            if (da != db) {
                res = da < db ? -1 : 1;
                break;
            }
            i = i + 1;
        }
    }
    if (a->sign) res = -res;
    return res;
}

void __atom_dec_div(int k, struct __atom_dec *a, struct __atom_dec *b, struct __atom_dec *r) {
    r->sign = 0;
    r->kind = 0;
    r->exp = 0;
    r->len = 0;
    if (a->kind >= 2 || b->kind >= 2) {
        if (a->kind == 3 || b->kind == 3) __atom_dec_exceptions |= 0x01;
        r->kind = 2;
        return;
    }
    if (a->kind == 1) {
        if (b->kind == 1) {
            __atom_dec_exceptions |= 0x01;
            r->kind = 2;
            return;
        }
        r->kind = 1;
        r->sign = a->sign ^ b->sign;
        return;
    }
    if (b->kind == 1) {
        r->sign = a->sign ^ b->sign;
        return;
    }
    r->sign = a->sign ^ b->sign;
    if (b->len == 0) {
        if (a->len == 0) {
            __atom_dec_exceptions |= 0x01;
            r->kind = 2;
        } else {
            __atom_dec_exceptions |= 0x04;
            r->kind = 1;
        }
        return;
    }
    if (a->len == 0) {
        r->exp = a->exp - b->exp;
        __atom_dec_finish(k, r, 0);
        return;
    }
    int p = __atom_dec_prec(k);
    struct __atom_dec rem;
    struct __atom_dec div;
    __atom_dec_copy(&div, b);
    __atom_dec_trim(&div);
    rem.len = 0;
    rem.kind = 0;
    rem.sign = 0;
    rem.exp = 0;
    unsigned char qdig[180];
    int qn = 0;
    int z = 0;
    int ai = a->len - 1;
    int sig = 0;
    int sticky = 0;
    int steps = 0;
    while (steps < 175) {
        int digit = 0;
        if (ai >= 0) digit = a->d[ai];
        else z = z + 1;
        /* rem = rem * 10 + digit */
        int carry = digit;
        int i = 0;
        while (i < rem.len || carry) {
            int v = carry;
            if (i < rem.len) v = v + (int)rem.d[i] * 10;
            rem.d[i] = (unsigned char)(v % 10);
            carry = v / 10;
            i = i + 1;
        }
        rem.len = i;
        __atom_dec_trim(&rem);
        int qd = 0;
        while (__atom_dec_cmpmag(&rem, &div) >= 0) {
            __atom_dec_submag(&rem, &div, &rem);
            qd = qd + 1;
        }
        if (sig || qd) {
            sig = 1;
            if (qn < 176) {
                qdig[qn] = (unsigned char)qd;
                qn = qn + 1;
            }
        }
        if (ai >= 0) ai = ai - 1;
        steps = steps + 1;
        if (rem.len == 0 && ai < 0) {
            sticky = 0;
            break;
        }
        if (sig && qn >= p + 3) {
            if (rem.len != 0 || ai >= 0) sticky = 1;
            break;
        }
        if (ai < 0 && sig && qn == 0 && z > 150) break;
    }
    r->len = qn;
    int i = 0;
    while (i < qn) {
        r->d[qn - 1 - i] = qdig[i];
        i = i + 1;
    }
    r->exp = a->exp - b->exp - z;
    if (qn == 0 && a->len != 0 && b->len != 0) {
        __atom_dec_exceptions |= 0x30;
        sticky = 1;
    }
    __atom_dec_finish(k, r, sticky);
}

void __atom_dec_zero(struct __atom_dec *x) {
    x->sign = 0;
    x->kind = 0;
    x->exp = 0;
    x->len = 0;
}

void __atom_dec_from_uint(int k, unsigned long v, struct __atom_dec *r) {
    r->sign = 0;
    r->kind = 0;
    r->exp = 0;
    r->len = 0;
    while (v) {
        r->d[r->len] = (unsigned char)(v % 10);
        r->len = r->len + 1;
        v = v / 10;
        if (r->len >= 170) break;
    }
    __atom_dec_finish(k, r, 0);
}

void __atom_dec_from_sint(int k, long v, struct __atom_dec *r) {
    unsigned long m;
    int sign = 0;
    if (v < 0) {
        sign = 1;
        m = (unsigned long)(-(v + 1));
        m = m + 1;
    } else m = (unsigned long)v;
    __atom_dec_from_uint(k, m, r);
    r->sign = sign;
}

unsigned long __atom_dec_to_uint(int k, struct __atom_dec *x) {
    (void)k;
    if (x->kind != 0 || x->len == 0) return 0;
    struct __atom_dec t;
    __atom_dec_copy(&t, x);
    __atom_dec_trim(&t);
    if (t.exp < 0) {
        int drop = -t.exp;
        if (drop >= t.len) return 0;
        int i = 0;
        while (i < t.len - drop) {
            t.d[i] = t.d[i + drop];
            i = i + 1;
        }
        t.len = t.len - drop;
        t.exp = 0;
    }
    unsigned long v = 0;
    int i = t.len - 1;
    while (i >= 0) {
        v = v * 10 + (unsigned long)t.d[i];
        i = i - 1;
    }
    while (t.exp > 0) {
        if (v == 0) break;
        v = v * 10;
        t.exp = t.exp - 1;
    }
    return v;
}

long __atom_dec_to_sint(int k, struct __atom_dec *x) {
    unsigned long m = __atom_dec_to_uint(k, x);
    if (x->kind == 0 && x->sign) m = 0UL - m;
    return (long)m;
}

int __atom_dec_truth(struct __atom_dec *x) {
    if (x->kind != 0) return 1;
    return x->len != 0;
}

unsigned long __atom_dec_ld_bits_hi(long double v) {
    union { long double f; unsigned long w[2]; } u;
    u.f = v;
    return u.w[1];
}

unsigned long __atom_dec_ld_bits_lo(long double v) {
    union { long double f; unsigned long w[2]; } u;
    u.f = v;
    return u.w[0];
}

long double __atom_dec_ld_from_bits(unsigned long hi, unsigned long lo) {
    union { long double f; unsigned long w[2]; } u;
    u.w[0] = lo;
    u.w[1] = hi;
    return u.f;
}

long double __atom_dec_p10(int bit) {
    if (bit == 0) return 1e1L;
    if (bit == 1) return 1e2L;
    if (bit == 2) return 1e4L;
    if (bit == 3) return 1e8L;
    if (bit == 4) return 1e16L;
    if (bit == 5) return 1e32L;
    if (bit == 6) return 1e64L;
    if (bit == 7) return 1e128L;
    if (bit == 8) return 1e256L;
    if (bit == 9) return 1e512L;
    if (bit == 10) return 1e1024L;
    if (bit == 11) return 1e2048L;
    return 1e4096L;
}

long double __atom_dec_to_ld(int k, struct __atom_dec *x) {
    (void)k;
    if (x->kind == 1) {
        unsigned long hi = 0x7fffUL | (x->sign ? 0x8000UL : 0);
        return __atom_dec_ld_from_bits(hi, 0x8000000000000000UL);
    }
    if (x->kind >= 2) {
        unsigned long hi = 0x7fffUL | (x->sign ? 0x8000UL : 0);
        return __atom_dec_ld_from_bits(hi, 0xc000000000000000UL);
    }
    if (x->len == 0) {
        if (x->sign) return __atom_dec_ld_from_bits(0x8000UL, 0);
        return 0.0L;
    }
    long double v = 0.0L;
    int i = x->len - 1;
    while (i >= 0) {
        v = v * 10.0L + (long double)x->d[i];
        i = i - 1;
    }
    int e = x->exp;
    int b = 0;
    if (e >= 0) {
        while (e) {
            if (e & 1) v = v * __atom_dec_p10(b);
            e = e >> 1;
            b = b + 1;
        }
    } else {
        e = -e;
        while (e) {
            if (e & 1) v = v / __atom_dec_p10(b);
            e = e >> 1;
            b = b + 1;
        }
    }
    if (x->sign) v = -v;
    return v;
}

double __atom_dec_to_double(int k, struct __atom_dec *x) {
    return (double)__atom_dec_to_ld(k, x);
}

float __atom_dec_to_float(int k, struct __atom_dec *x) {
    return (float)__atom_dec_to_ld(k, x);
}

void __atom_dec_from_ld(int k, long double v, struct __atom_dec *r) {
    unsigned long hi = __atom_dec_ld_bits_hi(v);
    unsigned long lo = __atom_dec_ld_bits_lo(v);
    int sign = (int)((hi >> 15) & 1);
    int efield = (int)(hi & 0x7fffUL);
    r->sign = sign;
    r->kind = 0;
    r->exp = 0;
    r->len = 0;
    if (efield == 0x7fff) {
        if (lo == 0x8000000000000000UL) r->kind = 1;
        else r->kind = 2;
        return;
    }
    if (efield == 0 && lo == 0) return;
    unsigned long m = lo;
    int e2;
    if (efield == 0) e2 = -16445;
    else e2 = efield - 16446;
    int len = 0;
    while (m) {
        r->d[len] = (unsigned char)(m % 10);
        m = m / 10;
        len = len + 1;
    }
    int de = 0;
    if (e2 > 0) {
        while (e2 >= 29) {
            __atom_dec_muldigits(r->d, &len, 536870912UL);
            e2 = e2 - 29;
        }
        if (e2 > 0) __atom_dec_muldigits(r->d, &len, 1UL << e2);
    } else if (e2 < 0) {
        int n = -e2;
        while (n >= 13) {
            __atom_dec_muldigits(r->d, &len, 1220703125UL);
            n = n - 13;
        }
        unsigned long p5 = 1;
        while (n > 0) {
            p5 = p5 * 5;
            n = n - 1;
        }
        if (p5 > 1) __atom_dec_muldigits(r->d, &len, p5);
        de = e2;
    }
    r->len = len;
    r->exp = de;
    __atom_dec_finish(k, r, 0);
}

void __atom_dec_from_double(int k, double v, struct __atom_dec *r) {
    __atom_dec_from_ld(k, (long double)v, r);
}

void __atom_dec_from_float(int k, float v, struct __atom_dec *r) {
    __atom_dec_from_ld(k, (long double)v, r);
}
