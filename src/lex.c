#include "atom.h"

/* Tokens above ASCII. Identifiers are slices of the original source. */

long cursor;
long limit;
long token;
long start;
long length;
long number;
long ext_sign_exp;
long literal_type;
long decimal_hi;
long decimal_lo;
long token_line;
long scan_line;
long in_line_directive;
long dump_tokens;

long literal_encoding;

long alpha(long c) {
    return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

long digit(long c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 99;
}

long escape(long *pos) {
    long c = source[*pos];
    *pos = *pos + 1;
    if (c != 92) return c;
    c = source[*pos];
    *pos = *pos + 1;
    char *escapes = "abtnvfr";
    long i = 0;
    while (i < 7) {
        if (c == escapes[i]) return i + 7;
        i = i + 1;
    }
    if (c == 'x' || digit(c) < 8) {
        long base = c == 'x' ? 16 : 8;
        if (base == 8) *pos = *pos - 1;
        long begin = *pos;
        long value = 0;
        while (digit(source[*pos]) < base && (base == 16 || *pos < begin + 3)) {
            value = value * base + digit(source[*pos]);
            if (value > 255) fail("escape exceeds byte range");
            *pos = *pos + 1;
        }
        if (*pos == begin) fail("expected hexadecimal escape digits");
        return value;
    }
    if (c == 92 || c == 34 || c == 39 || c == '?') return c;
    fail("unsupported escape");
    return 0;
}

/* UTF-8 decoding and Unicode identifier/literal helpers. */
long utf8_decode(long *pos) {
    long p = *pos;
    unsigned long c = (unsigned char)source[p];
    if (c < 0x80) {
        *pos = p + 1;
        return (long)c;
    }
    long extra = 0;
    unsigned long cp = 0;
    if ((c & 0xE0) == 0xC0) {
        extra = 1;
        cp = c & 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
        extra = 2;
        cp = c & 0x0F;
    } else if ((c & 0xF8) == 0xF0) {
        extra = 3;
        cp = c & 0x07;
    } else fail("invalid UTF-8 sequence");
    long i = 0;
    while (i < extra) {
        unsigned long d = (unsigned char)source[p + 1 + i];
        if ((d & 0xC0) != 0x80) fail("invalid UTF-8 sequence");
        cp = (cp << 6) | (d & 0x3F);
        i = i + 1;
    }
    if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
        (extra == 3 && cp < 0x10000) || cp > 0x10FFFF ||
        (cp >= 0xD800 && cp <= 0xDFFF))
        fail("invalid UTF-8 sequence");
    *pos = p + 1 + extra;
    return (long)cp;
}

long encode_utf8(long cp, unsigned char *out) {
    if (cp < 0) fail("invalid character encoding");
    if (cp < 0x80) {
        out[0] = (unsigned char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (unsigned char)(0xC0 | (cp >> 6));
        out[1] = (unsigned char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        if (cp >= 0xD800 && cp <= 0xDFFF) fail("invalid character encoding");
        out[0] = (unsigned char)(0xE0 | (cp >> 12));
        out[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (unsigned char)(0x80 | (cp & 0x3F));
        return 3;
    }
    if (cp > 0x10FFFF) fail("invalid character encoding");
    out[0] = (unsigned char)(0xF0 | (cp >> 18));
    out[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (unsigned char)(0x80 | (cp & 0x3F));
    return 4;
}

long parse_ucn(long *pos) {
    long p = *pos;
    if (source[p] != 92 || (source[p + 1] != 'u' && source[p + 1] != 'U'))
        fail("invalid universal character name");
    long kind = source[p + 1];
    p = p + 2;
    unsigned long v = 0;
    if (source[p] == '{') {
        p = p + 1;
        long digits = 0;
        while (source[p] && source[p] != '}') {
            long d = digit(source[p]);
            if (d >= 16) fail("invalid universal character name");
            v = v * 16 + (unsigned long)d;
            if (v > 0x10FFFF) fail("universal character name out of range");
            p = p + 1;
            digits = digits + 1;
        }
        if (!digits || source[p] != '}') fail("invalid universal character name");
        p = p + 1;
    } else {
        long n = kind == 'u' ? 4 : 8;
        long i = 0;
        while (i < n) {
            long d = digit(source[p]);
            if (d >= 16) fail("invalid universal character name");
            v = v * 16 + (unsigned long)d;
            p = p + 1;
            i = i + 1;
        }
    }
    if (v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF))
        fail("invalid universal character name");
    *pos = p;
    return (long)v;
}

long identifier_scan(long p, long end) {
    while (p < end) {
        unsigned long c = (unsigned char)source[p];
        if (alpha((long)c) || (c >= '0' && c <= '9')) {
            p = p + 1;
        } else if (c >= 128) {
            long q = p;
            utf8_decode(&q);
            if (q > end) fail("invalid UTF-8 sequence");
            p = q;
        } else if (c == 92 && p + 1 < end &&
                   (source[p + 1] == 'u' || source[p + 1] == 'U')) {
            long q = p;
            parse_ucn(&q);
            if (q > end) fail("invalid universal character name");
            p = q;
        } else break;
    }
    return p;
}

long identifier_start_at(long p) {
    unsigned long c = (unsigned char)source[p];
    if (alpha((long)c)) return 1;
    if (c >= 128) return 1;
    return c == 92 && (source[p + 1] == 'u' || source[p + 1] == 'U');
}

long identifier_next(long *pos, long end, unsigned long *cp) {
    long p = *pos;
    if (p >= end) return 0;
    unsigned long c = (unsigned char)source[p];
    if (c == 92 && p + 1 < end && (source[p + 1] == 'u' || source[p + 1] == 'U')) {
        *cp = (unsigned long)parse_ucn(&p);
    } else if (c >= 128) {
        long q = p;
        *cp = (unsigned long)utf8_decode(&q);
        if (q > end) fail("invalid UTF-8 sequence");
        p = q;
    } else {
        *cp = c;
        p = p + 1;
    }
    *pos = p;
    return 1;
}

long identifier_equal(long p, long plen, long q, long qlen) {
    if (plen == qlen) {
        long i = 0;
        while (i < plen && source[p + i] == source[q + i]) i = i + 1;
        if (i == plen) return 1;
    }
    long pe = p + plen;
    long qe = q + qlen;
    while (p < pe && q < qe) {
        unsigned long a = 0;
        unsigned long b = 0;
        identifier_next(&p, pe, &a);
        identifier_next(&q, qe, &b);
        if (a != b) return 0;
    }
    return p == pe && q == qe;
}

/* Decode one character/string literal item. codepoint distinguishes raw
 * UTF-8 and universal names from byte-oriented numeric escapes. */
long literal_element(long *pos, long end, long *codepoint) {
    long p = *pos;
    if (p >= end) fail("expected a character");
    unsigned long raw = (unsigned char)source[p];
    if (raw != 92) {
        if (raw < 128) {
            *pos = p + 1;
            *codepoint = 1;
            return (long)raw;
        }
        long q = p;
        long cp = utf8_decode(&q);
        if (q > end) fail("invalid UTF-8 sequence");
        *pos = q;
        *codepoint = 1;
        return cp;
    }
    p = p + 1;
    if (p >= end) fail("unterminated escape");
    long c = source[p];
    p = p + 1;
    char *escapes = "abtnvfr";
    long i = 0;
    while (i < 7) {
        if (c == escapes[i]) {
            *pos = p;
            *codepoint = 0;
            return i + 7;
        }
        i = i + 1;
    }
    if (c == 'u' || c == 'U') {
        long q = p - 2;
        long v = parse_ucn(&q);
        *pos = q;
        *codepoint = 1;
        return v;
    }
    if (c == 'N') {
        if (p < end && source[p] == '{')
            fail("named universal character escapes are not supported");
        fail("unsupported escape");
    }
    if (c == 'x' || c == 'o') {
        long base = c == 'x' ? 16 : 8;
        unsigned long v = 0;
        if (p < end && source[p] == '{') {
            p = p + 1;
            long digits = 0;
            while (p < end && source[p] != '}') {
                long d = digit(source[p]);
                if (d >= base) fail("invalid escape digit");
                if (v > 0xFFFFFFFFul / (unsigned long)base) fail("escape exceeds character range");
                v = v * (unsigned long)base + (unsigned long)d;
                p = p + 1;
                digits = digits + 1;
            }
            if (!digits || p >= end || source[p] != '}') fail("invalid delimited escape");
            p = p + 1;
        } else if (c == 'x') {
            long begin = p;
            while (p < end && digit(source[p]) < 16) {
                long d = digit(source[p]);
                if (v > 0xFFFFFFFFul / 16) fail("escape exceeds character range");
                v = v * 16 + (unsigned long)d;
                p = p + 1;
            }
            if (p == begin) fail("expected hexadecimal escape digits");
        } else fail("expected '{' after \\o");
        *pos = p;
        *codepoint = 0;
        return (long)v;
    }
    if (c >= '0' && c <= '7') {
        unsigned long v = (unsigned long)(c - '0');
        long digits = 1;
        while (digits < 3 && p < end && source[p] >= '0' && source[p] <= '7') {
            v = v * 8 + (unsigned long)(source[p] - '0');
            p = p + 1;
            digits = digits + 1;
        }
        *pos = p;
        *codepoint = 0;
        return (long)v;
    }
    if (c == 92 || c == 34 || c == 39 || c == '?') {
        *pos = p;
        *codepoint = 0;
        return c;
    }
    fail("unsupported escape");
    return 0;
}

/* Quoted includes have their own source slice and diagnostic context. */
long include_depth;
long parent_cursor[32];
long parent_limit[32];
long parent_line[32];
long parent_cond_floor[32];
long cond_floor;
char *parent_name[32];
char *parent_path[32];
char include_paths[135168];

void horizontal_space(void) {
    while (source[cursor] == ' ' || source[cursor] == 9 ||
           source[cursor] == 11 || source[cursor] == 12) cursor = cursor + 1;
}

long named(long pos, long len, char *s);

long cond_depth;
long cond_active[128];
long cond_taken[128];
long cond_else[128];

long macro_count;
long predefined_count;
long macro_name[2048];
long macro_len[2048];
long macro_begin[2048];
long macro_end[2048];
char macro_variadic[2048];
char macro_has_hash[2048];
long macro_arity[2048]; /* Zero denotes an object-like macro, otherwise arity + 1. */
long parameter_used;
int parameter_base[2048];
int macro_parameter[16384];
int macro_parameter_len[16384];
long macro_active[2048];
long macro_depth;
long macro_floor;
long prescan_depth;
long in_condition;
long macro_stack[128];
long macro_cursor[128];
long macro_limit[128];
long macro_line[128];

long current_line(void) {
    if (macro_depth > macro_floor) return scan_line;
    return scan_line + splices_before(cursor);
}

long identifier_end(long pos) {
    long end = limit;
    if (end <= pos) end = source_size;
    return identifier_scan(pos, end);
}

long macro_lookup(long pos, long n) {
    long i = macro_count;
    while (i) {
        if (macro_len[i] && identifier_equal(macro_name[i], macro_len[i], pos, n)) return i;
        i = i - 1;
    }
    return 0;
}

long probe_name(long p, long n) {
    return named(p, n, "__has_c_attribute") || named(p, n, "__has_include") || named(p, n, "__has_embed");
}

long location_macro(long p, long n) {
    return named(p, n, "__FILE__") || named(p, n, "__LINE__");
}

long macro_operand(void) {
    horizontal_space();
    long pos = cursor;
    if (!identifier_start_at(pos)) fail("expected a macro identifier");
    cursor = identifier_end(pos);
    if (probe_name(pos, cursor - pos) || location_macro(pos, cursor - pos)) return -1;
    return macro_lookup(pos, cursor - pos);
}

void directive_end(void) {
    horizontal_space();
    if (source[cursor] == 13) cursor = cursor + 1;
    if (source[cursor] == '/' && source[cursor+1] == '/') {
        while (cursor < limit && source[cursor] != 10) cursor = cursor + 1;
    }
    if (cursor < limit && source[cursor] != 10) fail("unexpected text after directive");
}

void directive_skip(void) {
    while (cursor < limit && source[cursor] != 10) cursor = cursor + 1;
}

long active_cond(void) {
    return !cond_depth || cond_active[cond_depth - 1];
}

long condition_value(void);

void file_directive(long embed);
void line_directive(void);

char *include_dirs[128];
long dir_count;
char *builtin_text;

/* Built-in text uses @ for #define and ~ for a family of integer limits. */
long expand_header(char *text);

char *builtin_header(char *name) {
    if (equal(name, "stdarg.h")) return "#ifndef __ATOM_STDARG\n@__ATOM_STDARG\n"
            "@__STDC_VERSION_STDARG_H__ 202311L\n"
            "typedef __builtin_va_list va_list;\n"
            "@va_start(ap,...) __builtin_va_start(ap)\n"
            "@va_arg __builtin_va_arg\n@va_copy __builtin_va_copy\n"
            "@va_end(ap) ((void)(ap))\n#endif\n";
    if (equal(name, "stdbool.h")) return "@__bool_true_false_are_defined 1\n";
    if (equal(name, "stddef.h")) return
        "#ifndef __ATOM_STDDEF\n@__ATOM_STDDEF\n@__STDC_VERSION_STDDEF_H__ 202311L\n"
        "typedef unsigned long size_t;typedef long ptrdiff_t;typedef int wchar_t;\n"
        "typedef __atom_max_align max_align_t;typedef typeof(nullptr) nullptr_t;\n"
        "@NULL nullptr\n@offsetof(t,m) __builtin_offsetof(t,m)\n#endif\n";
    if (equal(name, "float.h")) return
        "#ifndef __ATOM_FLOAT\n@__ATOM_FLOAT\n@__STDC_VERSION_FLOAT_H__ 202311L\n"
        "@FLT_RADIX 2\n@FLT_ROUNDS 1\n@FLT_EVAL_METHOD 0\n@DECIMAL_DIG 21\n"
        "@FLT_MANT_DIG 24\n@FLT_DIG 6\n@FLT_DECIMAL_DIG 9\n"
        "@FLT_MIN_EXP (-125)\n@FLT_MAX_EXP 128\n"
        "@FLT_MIN_10_EXP (-37)\n@FLT_MAX_10_EXP 38\n"
        "@FLT_HAS_SUBNORM 1\n@FLT_IS_IEC_60559 1\n"
        "@FLT_EPSILON 0x1p-23F\n@FLT_MIN 0x1p-126F\n"
        "@FLT_TRUE_MIN 0x1p-149F\n@FLT_MAX 0x1.fffffep127F\n"
        "@DBL_MANT_DIG 53\n@DBL_DIG 15\n@DBL_DECIMAL_DIG 17\n"
        "@DBL_MIN_EXP (-1021)\n@DBL_MAX_EXP 1024\n"
        "@DBL_MIN_10_EXP (-307)\n@DBL_MAX_10_EXP 308\n"
        "@DBL_HAS_SUBNORM 1\n@DBL_IS_IEC_60559 1\n"
        "@DBL_EPSILON 0x1p-52\n@DBL_MIN 0x1p-1022\n"
        "@DBL_TRUE_MIN 0x1p-1074\n@DBL_MAX 0x1.fffffffffffffp1023\n"
        "@LDBL_MANT_DIG 64\n@LDBL_DIG 18\n@LDBL_DECIMAL_DIG 21\n"
        "@LDBL_MIN_EXP (-16381)\n@LDBL_MAX_EXP 16384\n"
        "@LDBL_MIN_10_EXP (-4931)\n@LDBL_MAX_10_EXP 4932\n"
        "@LDBL_HAS_SUBNORM 1\n@LDBL_IS_IEC_60559 1\n"
        "@LDBL_EPSILON 0x1p-63L\n@LDBL_MIN 0x1p-16382L\n"
        "@LDBL_TRUE_MIN 0x1p-16445L\n@LDBL_MAX 0x1.fffffffffffffffep16383L\n"
        "@DEC32_MANT_DIG 7\n@DEC32_MIN_EXP (-94)\n@DEC32_MAX_EXP 97\n"
        "@DEC32_MIN 1E-95DF\n@DEC32_MAX 9.999999E96DF\n@DEC32_EPSILON 1E-6DF\n"
        "@DEC32_SUBNORMAL_MIN 0.000001E-95DF\n@DEC32_TRUE_MIN 0.000001E-95DF\n"
        "@DEC64_MANT_DIG 16\n@DEC64_MIN_EXP (-382)\n@DEC64_MAX_EXP 385\n"
        "@DEC64_MIN 1E-383DD\n@DEC64_MAX 9.999999999999999E384DD\n@DEC64_EPSILON 1E-15DD\n"
        "@DEC64_SUBNORMAL_MIN 0.000000000000001E-383DD\n@DEC64_TRUE_MIN 0.000000000000001E-383DD\n"
        "@DEC128_MANT_DIG 34\n@DEC128_MIN_EXP (-6142)\n@DEC128_MAX_EXP 6145\n"
        "@DEC128_MIN 1E-6143DL\n@DEC128_MAX 9.999999999999999999999999999999999E6144DL\n"
        "@DEC128_EPSILON 1E-33DL\n@DEC128_SUBNORMAL_MIN 0.000000000000000000000000000000001E-6143DL\n"
        "@DEC128_TRUE_MIN 0.000000000000000000000000000000001E-6143DL\n"
        "@DEC_EVAL_METHOD 2\n"
        "#endif\n";
    if (equal(name, "complex.h")) return
        "#ifndef __ATOM_COMPLEX\n@__ATOM_COMPLEX\n@__STDC_VERSION_COMPLEX_H__ 202311L\n"
        "@complex _Complex\n"
        "@_Complex_I (__builtin_complex(0.0f, 1.0f))\n"
        "@I _Complex_I\n"
        "@CMPLX(x,y) __builtin_complex((double)(x), (double)(y))\n"
        "@CMPLXF(x,y) __builtin_complex((float)(x), (float)(y))\n"
        "@CMPLXL(x,y) __builtin_complex((long double)(x), (long double)(y))\n"
        "double (creal)(double _Complex);float (crealf)(float _Complex);"
        "long double (creall)(long double _Complex);\n"
        "double (cimag)(double _Complex);float (cimagf)(float _Complex);"
        "long double (cimagl)(long double _Complex);\n"
        "double _Complex (conj)(double _Complex);float _Complex (conjf)(float _Complex);"
        "long double _Complex (conjl)(long double _Complex);\n"
        "@creal(z) __atom_cx_real((double _Complex)(z))\n"
        "@crealf(z) __atom_cx_real((float _Complex)(z))\n"
        "@creall(z) __atom_cx_real((long double _Complex)(z))\n"
        "@cimag(z) __atom_cx_imag((double _Complex)(z))\n"
        "@cimagf(z) __atom_cx_imag((float _Complex)(z))\n"
        "@cimagl(z) __atom_cx_imag((long double _Complex)(z))\n"
        "@conj(z) __atom_cx_conj((double _Complex)(z))\n"
        "@conjf(z) __atom_cx_conj((float _Complex)(z))\n"
        "@conjl(z) __atom_cx_conj((long double _Complex)(z))\n"
        "double cabs(double _Complex);float cabsf(float _Complex);long double cabsl(long double _Complex);\n"
        "double carg(double _Complex);float cargf(float _Complex);long double cargl(long double _Complex);\n"
        "double _Complex cproj(double _Complex);float _Complex cprojf(float _Complex);"
        "long double _Complex cprojl(long double _Complex);\n"
        "double _Complex cacos(double _Complex);float _Complex cacosf(float _Complex);"
        "long double _Complex cacosl(long double _Complex);\n"
        "double _Complex casin(double _Complex);float _Complex casinf(float _Complex);"
        "long double _Complex casinl(long double _Complex);\n"
        "double _Complex catan(double _Complex);float _Complex catanf(float _Complex);"
        "long double _Complex catanl(long double _Complex);\n"
        "double _Complex ccos(double _Complex);float _Complex ccosf(float _Complex);"
        "long double _Complex ccosl(long double _Complex);\n"
        "double _Complex csin(double _Complex);float _Complex csinf(float _Complex);"
        "long double _Complex csinl(long double _Complex);\n"
        "double _Complex ctan(double _Complex);float _Complex ctanf(float _Complex);"
        "long double _Complex ctanl(long double _Complex);\n"
        "double _Complex cacosh(double _Complex);float _Complex cacoshf(float _Complex);"
        "long double _Complex cacoshl(long double _Complex);\n"
        "double _Complex casinh(double _Complex);float _Complex casinhf(float _Complex);"
        "long double _Complex casinhl(long double _Complex);\n"
        "double _Complex catanh(double _Complex);float _Complex catanhf(float _Complex);"
        "long double _Complex catanhl(long double _Complex);\n"
        "double _Complex ccosh(double _Complex);float _Complex ccoshf(float _Complex);"
        "long double _Complex ccoshl(long double _Complex);\n"
        "double _Complex csinh(double _Complex);float _Complex csinhf(float _Complex);"
        "long double _Complex csinhl(long double _Complex);\n"
        "double _Complex ctanh(double _Complex);float _Complex ctanhf(float _Complex);"
        "long double _Complex ctanhl(long double _Complex);\n"
        "double _Complex cexp(double _Complex);float _Complex cexpf(float _Complex);"
        "long double _Complex cexpl(long double _Complex);\n"
        "double _Complex clog(double _Complex);float _Complex clogf(float _Complex);"
        "long double _Complex clogl(long double _Complex);\n"
        "double _Complex cpow(double _Complex,double _Complex);"
        "float _Complex cpowf(float _Complex,float _Complex);"
        "long double _Complex cpowl(long double _Complex,long double _Complex);\n"
        "double _Complex csqrt(double _Complex);float _Complex csqrtf(float _Complex);"
        "long double _Complex csqrtl(long double _Complex);\n"
        "#endif\n";
    if (equal(name, "stdatomic.h")) return
        "#ifndef __ATOM_STDATOMIC\n@__ATOM_STDATOMIC\n@__STDC_VERSION_STDATOMIC_H__ 202311L\n"
        "@ATOMIC_BOOL_LOCK_FREE 1\n@ATOMIC_CHAR_LOCK_FREE 1\n@ATOMIC_CHAR16_T_LOCK_FREE 1\n"
        "@ATOMIC_CHAR32_T_LOCK_FREE 1\n@ATOMIC_WCHAR_T_LOCK_FREE 1\n@ATOMIC_SHORT_LOCK_FREE 1\n"
        "@ATOMIC_INT_LOCK_FREE 1\n@ATOMIC_LONG_LOCK_FREE 1\n@ATOMIC_LLONG_LOCK_FREE 1\n"
        "@ATOMIC_POINTER_LOCK_FREE 1\n"
        "typedef enum memory_order { memory_order_relaxed, memory_order_consume, "
        "memory_order_acquire, memory_order_release, memory_order_acq_rel, memory_order_seq_cst } memory_order;\n"
        "typedef _Atomic _Bool atomic_bool;\n"
        "typedef _Atomic char atomic_char;typedef _Atomic signed char atomic_schar;"
        "typedef _Atomic unsigned char atomic_uchar;\n"
        "typedef _Atomic short atomic_short;typedef _Atomic unsigned short atomic_ushort;\n"
        "typedef _Atomic int atomic_int;typedef _Atomic unsigned int atomic_uint;\n"
        "typedef _Atomic long atomic_long;typedef _Atomic unsigned long atomic_ulong;\n"
        "typedef _Atomic long long atomic_llong;typedef _Atomic unsigned long long atomic_ullong;\n"
        "typedef _Atomic unsigned short atomic_char16_t;typedef _Atomic unsigned int atomic_char32_t;\n"
        "typedef _Atomic int atomic_wchar_t;typedef _Atomic unsigned char atomic_char8_t;\n"
        "typedef _Atomic long atomic_intptr_t;typedef _Atomic unsigned long atomic_uintptr_t;\n"
        "typedef _Atomic unsigned long atomic_size_t;typedef _Atomic long atomic_ptrdiff_t;\n"
        "typedef _Atomic long atomic_intmax_t;typedef _Atomic unsigned long atomic_uintmax_t;\n"
        "typedef _Atomic signed char atomic_int_least8_t;typedef _Atomic unsigned char atomic_uint_least8_t;\n"
        "typedef _Atomic short atomic_int_least16_t;typedef _Atomic unsigned short atomic_uint_least16_t;\n"
        "typedef _Atomic int atomic_int_least32_t;typedef _Atomic unsigned int atomic_uint_least32_t;\n"
        "typedef _Atomic long atomic_int_least64_t;typedef _Atomic unsigned long atomic_uint_least64_t;\n"
        "typedef _Atomic signed char atomic_int_fast8_t;typedef _Atomic unsigned char atomic_uint_fast8_t;\n"
        "typedef _Atomic long atomic_int_fast16_t;typedef _Atomic unsigned long atomic_uint_fast16_t;\n"
        "typedef _Atomic long atomic_int_fast32_t;typedef _Atomic unsigned long atomic_uint_fast32_t;\n"
        "typedef _Atomic long atomic_int_fast64_t;typedef _Atomic unsigned long atomic_uint_fast64_t;\n"
        "typedef _Atomic unsigned char atomic_flag;\n"
        "@ATOMIC_FLAG_INIT 0\n"
        "@atomic_init(p,v) ((void)__atom_atomic_store((p),(v)))\n"
        "@atomic_is_lock_free(p) 1\n"
        "@atomic_load(p) __atom_atomic_load((p))\n"
        "@atomic_load_explicit(p,o) __atom_atomic_load((p))\n"
        "@atomic_store(p,v) ((void)__atom_atomic_store((p),(v)))\n"
        "@atomic_store_explicit(p,v,o) ((void)__atom_atomic_store((p),(v)))\n"
        "@atomic_exchange(p,v) __atom_atomic_exchange((p),(v))\n"
        "@atomic_exchange_explicit(p,v,o) __atom_atomic_exchange((p),(v))\n"
        "@atomic_compare_exchange_strong(p,e,d) __atom_atomic_cmpxchg((p),(e),(d))\n"
        "@atomic_compare_exchange_strong_explicit(p,e,d,s,f) __atom_atomic_cmpxchg((p),(e),(d))\n"
        "@atomic_compare_exchange_weak(p,e,d) __atom_atomic_cmpxchg((p),(e),(d))\n"
        "@atomic_compare_exchange_weak_explicit(p,e,d,s,f) __atom_atomic_cmpxchg((p),(e),(d))\n"
        "@atomic_fetch_add(p,v) __atom_atomic_fetch_add((p),(v))\n"
        "@atomic_fetch_add_explicit(p,v,o) __atom_atomic_fetch_add((p),(v))\n"
        "@atomic_fetch_sub(p,v) __atom_atomic_fetch_sub((p),(v))\n"
        "@atomic_fetch_sub_explicit(p,v,o) __atom_atomic_fetch_sub((p),(v))\n"
        "@atomic_fetch_or(p,v) __atom_atomic_fetch_or((p),(v))\n"
        "@atomic_fetch_or_explicit(p,v,o) __atom_atomic_fetch_or((p),(v))\n"
        "@atomic_fetch_xor(p,v) __atom_atomic_fetch_xor((p),(v))\n"
        "@atomic_fetch_xor_explicit(p,v,o) __atom_atomic_fetch_xor((p),(v))\n"
        "@atomic_fetch_and(p,v) __atom_atomic_fetch_and((p),(v))\n"
        "@atomic_fetch_and_explicit(p,v,o) __atom_atomic_fetch_and((p),(v))\n"
        "@atomic_thread_fence(o) ((void)__atom_atomic_fence())\n"
        "@atomic_signal_fence(o) ((void)__atom_atomic_fence())\n"
        "@atomic_flag_test_and_set(p) (__atom_atomic_exchange((p),1) != 0)\n"
        "@atomic_flag_test_and_set_explicit(p,o) (__atom_atomic_exchange((p),1) != 0)\n"
        "@atomic_flag_clear(p) ((void)__atom_atomic_store((p),0))\n"
        "@atomic_flag_clear_explicit(p,o) ((void)__atom_atomic_store((p),0))\n"
        "@kill_dependency(y) (y)\n"
        "#endif\n";
    if (equal(name, "iso646.h")) return
        "#ifndef __ATOM_ISO646\n@__ATOM_ISO646\n"
        "@and &&\n@and_eq &=\n@bitand &\n@bitor |\n@compl ~\n@not !\n"
        "@not_eq !=\n@or ||\n@or_eq |=\n@xor ^\n@xor_eq ^=\n#endif\n";
    if (equal(name, "uchar.h")) return
        "#ifndef __ATOM_UCHAR\n@__ATOM_UCHAR\n@__STDC_VERSION_UCHAR_H__ 202311L\n"
        "typedef unsigned char char8_t;typedef unsigned short char16_t;"
        "typedef unsigned int char32_t;typedef unsigned long size_t;\n"
        "#ifndef __ATOM_MBSTATE_DEFINED\n@__ATOM_MBSTATE_DEFINED\n"
        "typedef struct __atom_mbstate { int __count; union { unsigned int __wch; "
        "char __wchb[4]; } __value; } mbstate_t;\n#endif\n"
        "#ifndef __STDC_UTF_8__\n@__STDC_UTF_8__ 1\n#endif\n"
        "#ifndef __STDC_UTF_16__\n@__STDC_UTF_16__ 1\n#endif\n"
        "#ifndef __STDC_UTF_32__\n@__STDC_UTF_32__ 1\n#endif\n"
        "size_t mbrtoc8(char8_t *,const char *,size_t,mbstate_t *);"
        "size_t c8rtomb(char *,char8_t,mbstate_t *);\n"
        "size_t mbrtoc16(char16_t *,const char *,size_t,mbstate_t *);"
        "size_t c16rtomb(char *,char16_t,mbstate_t *);\n"
        "size_t mbrtoc32(char32_t *,const char *,size_t,mbstate_t *);"
        "size_t c32rtomb(char *,char32_t,mbstate_t *);\n#endif\n";
    if (equal(name, "wchar.h")) return
        "#ifndef __ATOM_WCHAR\n@__ATOM_WCHAR\n@__STDC_VERSION_WCHAR_H__ 202311L\n"
        "typedef int wchar_t;typedef unsigned int wint_t;typedef unsigned long size_t;\n"
        "#ifndef __ATOM_MBSTATE_DEFINED\n@__ATOM_MBSTATE_DEFINED\n"
        "typedef struct __atom_mbstate { int __count; union { unsigned int __wch; "
        "char __wchb[4]; } __value; } mbstate_t;\n#endif\n"
        "#ifndef __ATOM_FILE_DEFINED\n@__ATOM_FILE_DEFINED\n"
        "typedef struct __atom_FILE FILE;\n#endif\n"
        "typedef __builtin_va_list va_list;\nstruct tm;\n"
        "#ifndef WCHAR_MIN\n@WCHAR_MIN (-2147483647-1)\n#endif\n"
        "#ifndef WCHAR_MAX\n@WCHAR_MAX 2147483647\n#endif\n"
        "#ifndef WEOF\n@WEOF 0xffffffffu\n#endif\n"
        "#ifndef WINT_MIN\n@WINT_MIN 0u\n#endif\n"
        "#ifndef WINT_MAX\n@WINT_MAX 0xffffffffu\n#endif\n"
        "size_t wcslen(const wchar_t *);"
        "wchar_t *wcscpy(wchar_t *,const wchar_t *);"
        "wchar_t *wcsncpy(wchar_t *,const wchar_t *,size_t);"
        "wchar_t *wcscat(wchar_t *,const wchar_t *);"
        "wchar_t *wcsncat(wchar_t *,const wchar_t *,size_t);\n"
        "int wcscmp(const wchar_t *,const wchar_t *);"
        "int wcsncmp(const wchar_t *,const wchar_t *,size_t);"
        "int wcscoll(const wchar_t *,const wchar_t *);"
        "size_t wcsxfrm(wchar_t *,const wchar_t *,size_t);\n"
        "wchar_t *wcschr(const wchar_t *,wchar_t);"
        "wchar_t *wcsrchr(const wchar_t *,wchar_t);"
        "wchar_t *wcsstr(const wchar_t *,const wchar_t *);"
        "wchar_t *wcspbrk(const wchar_t *,const wchar_t *);"
        "size_t wcsspn(const wchar_t *,const wchar_t *);"
        "size_t wcscspn(const wchar_t *,const wchar_t *);"
        "wchar_t *wcstok(wchar_t *,const wchar_t *,wchar_t **);\n"
        "wchar_t *wmemchr(const wchar_t *,wchar_t,size_t);"
        "int wmemcmp(const wchar_t *,const wchar_t *,size_t);"
        "wchar_t *wmemcpy(wchar_t *,const wchar_t *,size_t);"
        "wchar_t *wmemmove(wchar_t *,const wchar_t *,size_t);"
        "wchar_t *wmemset(wchar_t *,wchar_t,size_t);\n"
        "long wcstol(const wchar_t *,wchar_t **,int);"
        "unsigned long wcstoul(const wchar_t *,wchar_t **,int);"
        "long long wcstoll(const wchar_t *,wchar_t **,int);"
        "unsigned long long wcstoull(const wchar_t *,wchar_t **,int);\n"
        "float wcstof(const wchar_t *,wchar_t **);"
        "double wcstod(const wchar_t *,wchar_t **);"
        "long double wcstold(const wchar_t *,wchar_t **);\n"
        "wint_t btowc(int);int wctob(wint_t);"
        "int mbsinit(const mbstate_t *);\n"
        "size_t mbrlen(const char *,size_t,mbstate_t *);"
        "size_t mbrtowc(wchar_t *,const char *,size_t,mbstate_t *);"
        "size_t wcrtomb(char *,wchar_t,mbstate_t *);\n"
        "size_t mbsrtowcs(wchar_t *,const char **,size_t,mbstate_t *);"
        "size_t wcsrtombs(char *,const wchar_t **,size_t,mbstate_t *);\n"
        "int fwprintf(FILE *,const wchar_t *,...);int fwscanf(FILE *,const wchar_t *,...);"
        "int swprintf(wchar_t *,size_t,const wchar_t *,...);"
        "int swscanf(const wchar_t *,const wchar_t *,...);\n"
        "int vfwprintf(FILE *,const wchar_t *,va_list);"
        "int vfwscanf(FILE *,const wchar_t *,va_list);"
        "int vswprintf(wchar_t *,size_t,const wchar_t *,va_list);"
        "int vswscanf(const wchar_t *,const wchar_t *,va_list);\n"
        "int vwprintf(const wchar_t *,va_list);int vwscanf(const wchar_t *,va_list);"
        "int wprintf(const wchar_t *,...);int wscanf(const wchar_t *,...);\n"
        "wint_t fgetwc(FILE *);wchar_t *fgetws(wchar_t *,int,FILE *);"
        "wint_t fputwc(wchar_t,FILE *);int fputws(const wchar_t *,FILE *);"
        "int fwide(FILE *,int);\n"
        "wint_t getwc(FILE *);wint_t getwchar(void);wint_t putwc(wchar_t,FILE *);"
        "wint_t putwchar(wchar_t);wint_t ungetwc(wint_t,FILE *);\n"
        "size_t wcsftime(wchar_t *,size_t,const wchar_t *,const struct tm *);\n#endif\n";
    if (equal(name, "wctype.h")) return
        "#ifndef __ATOM_WCTYPE\n@__ATOM_WCTYPE\n@__STDC_VERSION_WCTYPE_H__ 202311L\n"
        "typedef unsigned int wint_t;typedef unsigned long wctype_t;"
        "typedef const int *wctrans_t;\n"
        "#ifndef WEOF\n@WEOF 0xffffffffu\n#endif\n"
        "int iswalnum(wint_t);int iswalpha(wint_t);int iswblank(wint_t);"
        "int iswcntrl(wint_t);int iswdigit(wint_t);int iswgraph(wint_t);\n"
        "int iswlower(wint_t);int iswprint(wint_t);int iswpunct(wint_t);"
        "int iswspace(wint_t);int iswupper(wint_t);int iswxdigit(wint_t);\n"
        "wint_t towlower(wint_t);wint_t towupper(wint_t);"
        "wctype_t wctype(const char *);int iswctype(wint_t,wctype_t);\n"
        "wctrans_t wctrans(const char *);wint_t towctrans(wint_t,wctrans_t);\n#endif\n";
    if (equal(name, "stdalign.h")) return
        "#ifndef __ATOM_STDALIGN\n@__ATOM_STDALIGN\n@__STDC_VERSION_STDALIGN_H__ 202311L\n"
        "@alignas _Alignas\n@alignof _Alignof\n"
        "@__alignas_is_defined 1\n@__alignof_is_defined 1\n#endif\n";
    if (equal(name, "stdnoreturn.h")) return
        "#ifndef __ATOM_STDNORETURN\n@__ATOM_STDNORETURN\n@__STDC_VERSION_STDNORETURN_H__ 202311L\n"
        "@noreturn _Noreturn\n#endif\n";
    if (equal(name, "stdckdint.h")) return
        "#ifndef __ATOM_STDCKDINT\n@__ATOM_STDCKDINT\n@__STDC_VERSION_STDCKDINT_H__ 202311L\n"
        "@ckd_add(r,a,b) ((_Bool)__atom_ckd_add((r),(a),(b)))\n"
        "@ckd_sub(r,a,b) ((_Bool)__atom_ckd_sub((r),(a),(b)))\n"
        "@ckd_mul(r,a,b) ((_Bool)__atom_ckd_mul((r),(a),(b)))\n#endif\n";
    if (equal(name, "assert.h")) return
        "#ifndef __ATOM_ASSERT\n@__ATOM_ASSERT\n"
        "#ifdef NDEBUG\n@assert(expr) ((void)0)\n#else\n"
        "void __assert_fail(const char *,const char *,unsigned int,const char *);\n"
        "@assert(expr) ((expr) ? (void)0 : __assert_fail(#expr,__FILE__,__LINE__,__func__))\n"
        "#endif\n#endif\n";
    if (equal(name, "errno.h")) return
        "#ifndef __ATOM_ERRNO\n@__ATOM_ERRNO\n@__STDC_VERSION_ERRNO_H__ 202311L\n"
        "int *__errno_location(void);\n@errno (*__errno_location())\n"
        "@EPERM 1\n@ENOENT 2\n@ESRCH 3\n@EINTR 4\n@EIO 5\n@ENXIO 6\n@E2BIG 7\n"
        "@ENOEXEC 8\n@EBADF 9\n@ECHILD 10\n@EAGAIN 11\n@ENOMEM 12\n@EACCES 13\n"
        "@EFAULT 14\n@ENOTBLK 15\n@EBUSY 16\n@EEXIST 17\n@EXDEV 18\n@ENODEV 19\n"
        "@ENOTDIR 20\n@EISDIR 21\n@EINVAL 22\n@ENFILE 23\n@EMFILE 24\n@ENOTTY 25\n"
        "@ETXTBSY 26\n@EFBIG 27\n@ENOSPC 28\n@ESPIPE 29\n@EROFS 30\n@EMLINK 31\n"
        "@EPIPE 32\n@EDOM 33\n@ERANGE 34\n@EDEADLK 35\n@ENAMETOOLONG 36\n@ENOLCK 37\n"
        "@ENOSYS 38\n@ENOTEMPTY 39\n@ELOOP 40\n@EWOULDBLOCK EAGAIN\n@ENOMSG 42\n"
        "@EIDRM 43\n@ECHRNG 44\n@EL2NSYNC 45\n@EL3HLT 46\n@EL3RST 47\n@ELNRNG 48\n"
        "@EUNATCH 49\n@ENOCSI 50\n@EL2HLT 51\n@EBADE 52\n@EBADR 53\n@EXFULL 54\n"
        "@ENOANO 55\n@EBADRQC 56\n@EBADSLT 57\n@EBFONT 59\n@ENOSTR 60\n@ENODATA 61\n"
        "@ETIME 62\n@ENOSR 63\n@ENONET 64\n@ENOPKG 65\n@EREMOTE 66\n@ENOLINK 67\n"
        "@EADV 68\n@ESRMNT 69\n@ECOMM 70\n@EPROTO 71\n@EMULTIHOP 72\n@EBADMSG 74\n"
        "@EOVERFLOW 75\n@ENOTUNIQ 76\n@EBADFD 77\n@EREMCHG 78\n@ELIBACC 79\n"
        "@ELIBBAD 80\n@ELIBSCN 81\n@ELIBMAX 82\n@ELIBEXEC 83\n@EILSEQ 84\n"
        "@ERESTART 85\n@ESTRPIPE 86\n@EUSERS 87\n@ENOTSOCK 88\n@EDESTADDRREQ 89\n"
        "@EMSGSIZE 90\n@EPROTOTYPE 91\n@ENOPROTOOPT 92\n@EPROTONOSUPPORT 93\n"
        "@ESOCKTNOSUPPORT 94\n@EOPNOTSUPP 95\n@EPFNOSUPPORT 96\n@EAFNOSUPPORT 97\n"
        "@EADDRINUSE 98\n@EADDRNOTAVAIL 99\n@ENETDOWN 100\n@ENETUNREACH 101\n"
        "@ENETRESET 102\n@ECONNABORTED 103\n@ECONNRESET 104\n@ENOBUFS 105\n@EISCONN 106\n"
        "@ENOTCONN 107\n@ESHUTDOWN 108\n@ETOOMANYREFS 109\n@ETIMEDOUT 110\n"
        "@ECONNREFUSED 111\n@EHOSTDOWN 112\n@EHOSTUNREACH 113\n@EALREADY 114\n"
        "@EINPROGRESS 115\n@ESTALE 116\n@EUCLEAN 117\n@ENOTNAM 118\n@ENAVAIL 119\n"
        "@EISNAM 120\n@EREMOTEIO 121\n@EDQUOT 122\n@ENOMEDIUM 123\n@EMEDIUMTYPE 124\n"
        "@ECANCELED 125\n@ENOKEY 126\n@EKEYEXPIRED 127\n@EKEYREVOKED 128\n"
        "@EKEYREJECTED 129\n@EOWNERDEAD 130\n@ENOTRECOVERABLE 131\n@ERFKILL 132\n"
        "@EHWPOISON 133\n#endif\n";
    if (equal(name, "ctype.h")) return
        "#ifndef __ATOM_CTYPE\n@__ATOM_CTYPE\n@__STDC_VERSION_CTYPE_H__ 202311L\n"
        "int isalnum(int);int isalpha(int);int isblank(int);int iscntrl(int);\n"
        "int isdigit(int);int isgraph(int);int islower(int);int isprint(int);\n"
        "int ispunct(int);int isspace(int);int isupper(int);int isxdigit(int);\n"
        "int tolower(int);int toupper(int);\n#endif\n";
    if (equal(name, "string.h")) return
        "#ifndef __ATOM_STRING\n@__ATOM_STRING\n@__STDC_VERSION_STRING_H__ 202311L\n"
        "typedef unsigned long size_t;\n"
        "void *memcpy(void *,const void *,size_t);\n"
        "void *memmove(void *,const void *,size_t);\n"
        "void *memset(void *,int,size_t);\n"
        "int memcmp(const void *,const void *,size_t);\n"
        "void *memchr(const void *,int,size_t);\n"
        "char *strcpy(char *,const char *);char *strncpy(char *,const char *,size_t);\n"
        "char *strcat(char *,const char *);char *strncat(char *,const char *,size_t);\n"
        "int strcmp(const char *,const char *);int strncmp(const char *,const char *,size_t);\n"
        "int strcoll(const char *,const char *);size_t strxfrm(char *,const char *,size_t);\n"
        "char *strchr(const char *,int);char *strrchr(const char *,int);\n"
        "char *strstr(const char *,const char *);char *strpbrk(const char *,const char *);\n"
        "size_t strspn(const char *,const char *);size_t strcspn(const char *,const char *);\n"
        "char *strtok(char *,const char *);size_t strlen(const char *);\n"
        "char *strerror(int);\n"
        "void *memset_explicit(void *,int,size_t);\n#endif\n";
    if (equal(name, "stdlib.h")) return
        "#ifndef __ATOM_STDLIB\n@__ATOM_STDLIB\n@__STDC_VERSION_STDLIB_H__ 202311L\n"
        "typedef unsigned long size_t;typedef int wchar_t;\n"
        "typedef struct { int quot; int rem; } div_t;\n"
        "typedef struct { long quot; long rem; } ldiv_t;\n"
        "typedef struct { long long quot; long long rem; } lldiv_t;\n"
        "@EXIT_SUCCESS 0\n@EXIT_FAILURE 1\n@RAND_MAX 2147483647\n@MB_CUR_MAX 16\n"
        "#ifndef NULL\n@NULL nullptr\n#endif\n"
        "void *malloc(size_t);void *calloc(size_t,size_t);void *realloc(void *,size_t);\n"
        "void free(void *);void *aligned_alloc(size_t,size_t);\n"
        "int atoi(const char *);long atol(const char *);long long atoll(const char *);\n"
        "double atof(const char *);\n"
        "double strtod(const char *,char **);float strtof(const char *,char **);\n"
        "long double strtold(const char *,char **);\n"
        "long strtol(const char *,char **,int);unsigned long strtoul(const char *,char **,int);\n"
        "long long strtoll(const char *,char **,int);\n"
        "unsigned long long strtoull(const char *,char **,int);\n"
        "int rand(void);void srand(unsigned int);\n"
        "void qsort(void *,size_t,size_t,int (*)(const void *,const void *));\n"
        "void *bsearch(const void *,const void *,size_t,size_t,int (*)(const void *,const void *));\n"
        "int abs(int);long labs(long);long long llabs(long long);\n"
        "div_t div(int,int);ldiv_t ldiv(long,long);lldiv_t lldiv(long long,long long);\n"
        "void exit(int);void _Exit(int);void abort(void);\n"
        "int atexit(void (*)(void));int at_quick_exit(void (*)(void));void quick_exit(int);\n"
        "char *getenv(const char *);int system(const char *);\n"
        "int mblen(const char *,size_t);int mbtowc(wchar_t *,const char *,size_t);\n"
        "int wctomb(char *,wchar_t);size_t mbstowcs(wchar_t *,const char *,size_t);\n"
        "size_t wcstombs(char *,const wchar_t *,size_t);\n#endif\n";
    if (equal(name, "stdio.h")) return
        "#ifndef __ATOM_STDIO\n@__ATOM_STDIO\n@__STDC_VERSION_STDIO_H__ 202311L\n"
        "typedef unsigned long size_t;typedef __builtin_va_list va_list;\n"
        "#ifndef __ATOM_FILE_DEFINED\n@__ATOM_FILE_DEFINED\n"
        "typedef struct __atom_FILE FILE;\n#endif\n"
        "typedef struct { long __pos; long __state; } fpos_t;\n"
        "@EOF (-1)\n@SEEK_SET 0\n@SEEK_CUR 1\n@SEEK_END 2\n"
        "@BUFSIZ 8192\n@FILENAME_MAX 4096\n@FOPEN_MAX 16\n@L_tmpnam 20\n@TMP_MAX 238328\n"
        "@_IOFBF 0\n@_IOLBF 1\n@_IONBF 2\n"
        "#ifndef NULL\n@NULL nullptr\n#endif\n"
        "extern FILE *stdin;extern FILE *stdout;extern FILE *stderr;\n"
        "int printf(const char *,...);int fprintf(FILE *,const char *,...);\n"
        "int sprintf(char *,const char *,...);int snprintf(char *,size_t,const char *,...);\n"
        "int vprintf(const char *,va_list);int vfprintf(FILE *,const char *,va_list);\n"
        "int vsprintf(char *,const char *,va_list);int vsnprintf(char *,size_t,const char *,va_list);\n"
        "int scanf(const char *,...);int fscanf(FILE *,const char *,...);\n"
        "int sscanf(const char *,const char *,...);int vscanf(const char *,va_list);\n"
        "int vfscanf(FILE *,const char *,va_list);int vsscanf(const char *,const char *,va_list);\n"
        "FILE *fopen(const char *,const char *);FILE *freopen(const char *,const char *,FILE *);\n"
        "FILE *tmpfile(void);char *tmpnam(char *);int fclose(FILE *);int fflush(FILE *);\n"
        "int remove(const char *);int rename(const char *,const char *);\n"
        "int fgetc(FILE *);char *fgets(char *,int,FILE *);int fputc(int,FILE *);\n"
        "int fputs(const char *,FILE *);int getchar(void);int putchar(int);int puts(const char *);\n"
        "int ungetc(int,FILE *);size_t fread(void *,size_t,size_t,FILE *);\n"
        "size_t fwrite(const void *,size_t,size_t,FILE *);\n"
        "int fseek(FILE *,long,int);long ftell(FILE *);void rewind(FILE *);\n"
        "int fgetpos(FILE *,fpos_t *);int fsetpos(FILE *,const fpos_t *);\n"
        "int feof(FILE *);int ferror(FILE *);void clearerr(FILE *);void perror(const char *);\n"
        "void setbuf(FILE *,char *);int setvbuf(FILE *,char *,int,size_t);\n#endif\n";
    if (equal(name, "setjmp.h")) return
        "#ifndef __ATOM_SETJMP\n@__ATOM_SETJMP\n@__STDC_VERSION_SETJMP_H__ 202311L\n"
        "typedef long jmp_buf[25];typedef long sigjmp_buf[25];\n"
        "@setjmp(env) __atom_setjmp((env))\n"
        "@_setjmp(env) __atom_setjmp((env))\n"
        "@sigsetjmp(env,savemask) __atom_setjmp((env))\n"
        "@longjmp(env,val) ((void)__atom_longjmp((env),(val)))\n"
        "@_longjmp(env,val) ((void)__atom_longjmp((env),(val)))\n"
        "@siglongjmp(env,val) ((void)__atom_longjmp((env),(val)))\n#endif\n";
    if (equal(name, "fenv.h")) return
        "#ifndef __ATOM_FENV\n@__ATOM_FENV\n@__STDC_VERSION_FENV_H__ 202311L\n"
        "typedef unsigned short fexcept_t;\n"
        "typedef struct { unsigned int __opaque[8]; } fenv_t;\n"
        "typedef struct { unsigned int __opaque[2]; } femode_t;\n"
        "@FE_INVALID 0x01\n@FE_DIVBYZERO 0x04\n@FE_OVERFLOW 0x08\n"
        "@FE_UNDERFLOW 0x10\n@FE_INEXACT 0x20\n@FE_ALL_EXCEPT 0x3d\n"
        "@FE_TONEAREST 0x000\n@FE_DOWNWARD 0x400\n@FE_UPWARD 0x800\n@FE_TOWARDZERO 0xc00\n"
        "@FE_DFL_ENV ((const fenv_t *)-1)\n@FE_DFL_MODE ((const femode_t *)-1)\n"
        "int feclearexcept(int);int fegetexceptflag(fexcept_t *,int);\n"
        "int feraiseexcept(int);int fesetexceptflag(const fexcept_t *,int);\n"
        "int fetestexcept(int);int fegetround(void);int fesetround(int);\n"
        "int fegetenv(fenv_t *);int feholdexcept(fenv_t *);int fesetenv(const fenv_t *);\n"
        "int feupdateenv(const fenv_t *);int fegetmode(femode_t *);int fesetmode(const femode_t *);\n"
        "int fegetexcept(void);int fesetexcept(int);\n#endif\n";
    if (equal(name, "math.h")) return
        "#ifndef __ATOM_MATH\n@__ATOM_MATH\n@__STDC_VERSION_MATH_H__ 202311L\n"
        "@HUGE_VAL (1.0/0.0)\n@HUGE_VALF (1.0F/0.0F)\n@HUGE_VALL (1.0L/0.0L)\n"
        "@INFINITY (1.0F/0.0F)\n@NAN (0.0F/0.0F)\n"
        "@MATH_ERRNO 1\n@MATH_ERREXCEPT 2\n@math_errhandling (MATH_ERRNO | MATH_ERREXCEPT)\n"
        "@FP_NAN 0\n@FP_INFINITE 1\n@FP_ZERO 2\n@FP_SUBNORMAL 3\n@FP_NORMAL 4\n"
        "@M_PI 3.14159265358979323846\n@M_E 2.71828182845904523536\n"
        "@isnan(x) ((x) != (x))\n"
        "@isinf(x) (((x) == (x)) && (((x) - (x)) != 0.0))\n"
        "@isfinite(x) (((x) == (x)) && (((x) - (x)) == 0.0))\n"
        "@isnormal(x) (isfinite(x) && ((x) != 0.0) && !(fabs(x) < 0x1p-1022 && (x) == (0.0 + (x))))\n"
        "@signbit(x) (((x) < 0.0) || (((x) == 0.0) && ((1.0 / (x)) < 0.0)))\n"
        "@fpclassify(x) (isnan(x) ? FP_NAN : (!isfinite(x) ? FP_INFINITE : (((x) == 0.0) ? FP_ZERO : (isnormal(x) ? FP_NORMAL : FP_SUBNORMAL))))\n"
        "@isgreater(x,y) ((x) > (y))\n@isgreaterequal(x,y) ((x) >= (y))\n"
        "@isless(x,y) ((x) < (y))\n@islessequal(x,y) ((x) <= (y))\n"
        "@islessgreater(x,y) (((x) < (y)) || ((x) > (y)))\n"
        "@isunordered(x,y) (isnan(x) || isnan(y))\n"
        "#define __ATOM_MATH1(n) double n(double); float n##f(float); long double n##l(long double);\n"
        "__ATOM_MATH1(acos) __ATOM_MATH1(asin) __ATOM_MATH1(atan)\n"
        "__ATOM_MATH1(acosh) __ATOM_MATH1(asinh) __ATOM_MATH1(atanh)\n"
        "__ATOM_MATH1(cos) __ATOM_MATH1(sin) __ATOM_MATH1(tan)\n"
        "__ATOM_MATH1(cosh) __ATOM_MATH1(sinh) __ATOM_MATH1(tanh)\n"
        "__ATOM_MATH1(exp) __ATOM_MATH1(exp2) __ATOM_MATH1(expm1)\n"
        "__ATOM_MATH1(log) __ATOM_MATH1(log10) __ATOM_MATH1(log1p) __ATOM_MATH1(log2)\n"
        "__ATOM_MATH1(sqrt) __ATOM_MATH1(cbrt) __ATOM_MATH1(fabs)\n"
        "__ATOM_MATH1(ceil) __ATOM_MATH1(floor) __ATOM_MATH1(trunc)\n"
        "__ATOM_MATH1(round) __ATOM_MATH1(nearbyint) __ATOM_MATH1(rint)\n"
        "__ATOM_MATH1(erf) __ATOM_MATH1(erfc) __ATOM_MATH1(tgamma) __ATOM_MATH1(lgamma)\n"
        "#undef __ATOM_MATH1\n"
        "#define __ATOM_MATH2(n) double n(double,double); float n##f(float,float); long double n##l(long double,long double);\n"
        "__ATOM_MATH2(atan2) __ATOM_MATH2(pow) __ATOM_MATH2(fmod) __ATOM_MATH2(remainder)\n"
        "__ATOM_MATH2(fmax) __ATOM_MATH2(fmin) __ATOM_MATH2(fdim) __ATOM_MATH2(copysign)\n"
        "__ATOM_MATH2(hypot) __ATOM_MATH2(nextafter)\n"
        "#undef __ATOM_MATH2\n"
        "double frexp(double,int *);float frexpf(float,int *);long double frexpl(long double,int *);\n"
        "int ilogb(double);int ilogbf(float);int ilogbl(long double);\n"
        "double ldexp(double,int);float ldexpf(float,int);long double ldexpl(long double,int);\n"
        "double modf(double,double *);float modff(float,float *);long double modfl(long double,long double *);\n"
        "double scalbn(double,int);float scalbnf(float,int);long double scalbnl(long double,int);\n"
        "double scalbln(double,long);float scalblnf(float,long);long double scalblnl(long double,long);\n"
        "double logb(double);float logbf(float);long double logbl(long double);\n"
        "long lrint(double);long lrintf(float);long lrintl(long double);\n"
        "long long llrint(double);long long llrintf(float);long long llrintl(long double);\n"
        "long lround(double);long lroundf(float);long lroundl(long double);\n"
        "long long llround(double);long long llroundf(float);long long llroundl(long double);\n"
        "double remquo(double,double,int *);float remquof(float,float,int *);\n"
        "long double remquol(long double,long double,int *);\n"
        "double nexttoward(double,long double);float nexttowardf(float,long double);\n"
        "long double nexttowardl(long double,long double);\n"
        "double nan(const char *);float nanf(const char *);long double nanl(const char *);\n"
        "double fma(double,double,double);float fmaf(float,float,float);\n"
        "long double fmal(long double,long double,long double);\n#endif\n";
    if (equal(name, "inttypes.h")) return
        "#ifndef __ATOM_INTTYPES\n@__ATOM_INTTYPES\n@__STDC_VERSION_INTTYPES_H__ 202311L\n"
        "#include <stdint.h>\n"
        "typedef struct { intmax_t quot; intmax_t rem; } imaxdiv_t;\n"
        "intmax_t imaxabs(intmax_t);imaxdiv_t imaxdiv(intmax_t,intmax_t);\n"
        "intmax_t strtoimax(const char *,char **,int);uintmax_t strtoumax(const char *,char **,int);\n"
        "@PRId8 \"hhd\"\n@PRIi8 \"hhi\"\n@PRIo8 \"hho\"\n@PRIu8 \"hhu\"\n@PRIx8 \"hhx\"\n@PRIX8 \"hhX\"\n"
        "@PRId16 \"hd\"\n@PRIi16 \"hi\"\n@PRIo16 \"ho\"\n@PRIu16 \"hu\"\n@PRIx16 \"hx\"\n@PRIX16 \"hX\"\n"
        "@PRId32 \"d\"\n@PRIi32 \"i\"\n@PRIo32 \"o\"\n@PRIu32 \"u\"\n@PRIx32 \"x\"\n@PRIX32 \"X\"\n"
        "@PRId64 \"ld\"\n@PRIi64 \"li\"\n@PRIo64 \"lo\"\n@PRIu64 \"lu\"\n@PRIx64 \"lx\"\n@PRIX64 \"lX\"\n"
        "@PRIdLEAST8 \"hhd\"\n@PRIiLEAST8 \"hhi\"\n@PRIoLEAST8 \"hho\"\n@PRIuLEAST8 \"hhu\"\n@PRIxLEAST8 \"hhx\"\n@PRIXLEAST8 \"hhX\"\n"
        "@PRIdLEAST16 \"hd\"\n@PRIiLEAST16 \"hi\"\n@PRIoLEAST16 \"ho\"\n@PRIuLEAST16 \"hu\"\n@PRIxLEAST16 \"hx\"\n@PRIXLEAST16 \"hX\"\n"
        "@PRIdLEAST32 \"d\"\n@PRIiLEAST32 \"i\"\n@PRIoLEAST32 \"o\"\n@PRIuLEAST32 \"u\"\n@PRIxLEAST32 \"x\"\n@PRIXLEAST32 \"X\"\n"
        "@PRIdLEAST64 \"ld\"\n@PRIiLEAST64 \"li\"\n@PRIoLEAST64 \"lo\"\n@PRIuLEAST64 \"lu\"\n@PRIxLEAST64 \"lx\"\n@PRIXLEAST64 \"lX\"\n"
        "@PRIdFAST8 \"hhd\"\n@PRIiFAST8 \"hhi\"\n@PRIoFAST8 \"hho\"\n@PRIuFAST8 \"hhu\"\n@PRIxFAST8 \"hhx\"\n@PRIXFAST8 \"hhX\"\n"
        "@PRIdFAST16 \"ld\"\n@PRIiFAST16 \"li\"\n@PRIoFAST16 \"lo\"\n@PRIuFAST16 \"lu\"\n@PRIxFAST16 \"lx\"\n@PRIXFAST16 \"lX\"\n"
        "@PRIdFAST32 \"ld\"\n@PRIiFAST32 \"li\"\n@PRIoFAST32 \"lo\"\n@PRIuFAST32 \"lu\"\n@PRIxFAST32 \"lx\"\n@PRIXFAST32 \"lX\"\n"
        "@PRIdFAST64 \"ld\"\n@PRIiFAST64 \"li\"\n@PRIoFAST64 \"lo\"\n@PRIuFAST64 \"lu\"\n@PRIxFAST64 \"lx\"\n@PRIXFAST64 \"lX\"\n"
        "@PRIdMAX \"ld\"\n@PRIiMAX \"li\"\n@PRIoMAX \"lo\"\n@PRIuMAX \"lu\"\n@PRIxMAX \"lx\"\n@PRIXMAX \"lX\"\n"
        "@PRIdPTR \"ld\"\n@PRIiPTR \"li\"\n@PRIoPTR \"lo\"\n@PRIuPTR \"lu\"\n@PRIxPTR \"lx\"\n@PRIXPTR \"lX\"\n"
        "@SCNd8 \"hhd\"\n@SCNi8 \"hhi\"\n@SCNo8 \"hho\"\n@SCNu8 \"hhu\"\n@SCNx8 \"hhx\"\n"
        "@SCNd16 \"hd\"\n@SCNi16 \"hi\"\n@SCNo16 \"ho\"\n@SCNu16 \"hu\"\n@SCNx16 \"hx\"\n"
        "@SCNd32 \"d\"\n@SCNi32 \"i\"\n@SCNo32 \"o\"\n@SCNu32 \"u\"\n@SCNx32 \"x\"\n"
        "@SCNd64 \"ld\"\n@SCNi64 \"li\"\n@SCNo64 \"lo\"\n@SCNu64 \"lu\"\n@SCNx64 \"lx\"\n"
        "@SCNdMAX \"ld\"\n@SCNiMAX \"li\"\n@SCNoMAX \"lo\"\n@SCNuMAX \"lu\"\n@SCNxMAX \"lx\"\n"
        "@SCNdPTR \"ld\"\n@SCNiPTR \"li\"\n@SCNoPTR \"lo\"\n@SCNuPTR \"lu\"\n@SCNxPTR \"lx\"\n#endif\n";
    if (equal(name, "locale.h")) return
        "#ifndef __ATOM_LOCALE\n@__ATOM_LOCALE\n@__STDC_VERSION_LOCALE_H__ 202311L\n"
        "struct lconv { char *decimal_point;char *thousands_sep;char *grouping;"
        "char *int_curr_symbol;char *currency_symbol;char *mon_decimal_point;"
        "char *mon_thousands_sep;char *mon_grouping;char *positive_sign;char *negative_sign;"
        "char int_frac_digits;char frac_digits;char p_cs_precedes;char p_sep_by_space;"
        "char n_cs_precedes;char n_sep_by_space;char p_sign_posn;char n_sign_posn;"
        "char int_p_cs_precedes;char int_p_sep_by_space;char int_n_cs_precedes;"
        "char int_n_sep_by_space;char int_p_sign_posn;char int_n_sign_posn; };\n"
        "typedef struct __atom_locale *locale_t;\n"
        "@LC_CTYPE 0\n@LC_NUMERIC 1\n@LC_TIME 2\n@LC_COLLATE 3\n@LC_MONETARY 4\n"
        "@LC_MESSAGES 5\n@LC_ALL 6\n"
        "@LC_CTYPE_MASK 1\n@LC_NUMERIC_MASK 2\n@LC_TIME_MASK 4\n@LC_COLLATE_MASK 8\n"
        "@LC_MONETARY_MASK 16\n@LC_MESSAGES_MASK 32\n@LC_ALL_MASK 63\n"
        "@LC_GLOBAL_LOCALE ((locale_t)-1)\n"
        "char *setlocale(int,const char *);struct lconv *localeconv(void);\n"
        "locale_t newlocale(int,const char *,locale_t);void freelocale(locale_t);\n"
        "locale_t duplocale(locale_t);locale_t uselocale(locale_t);\n#endif\n";
    if (equal(name, "signal.h")) return
        "#ifndef __ATOM_SIGNAL\n@__ATOM_SIGNAL\n@__STDC_VERSION_SIGNAL_H__ 202311L\n"
        "typedef int sig_atomic_t;\n"
        "@SIG_DFL ((void (*)(int))0)\n@SIG_IGN ((void (*)(int))1)\n@SIG_ERR ((void (*)(int))-1)\n"
        "@SIGINT 2\n@SIGILL 4\n@SIGABRT 6\n@SIGFPE 8\n@SIGSEGV 11\n@SIGTERM 15\n"
        "void (*signal(int,void (*)(int)))(int);int raise(int);\n#endif\n";
    if (equal(name, "time.h")) return
        "#ifndef __ATOM_TIME\n@__ATOM_TIME\n@__STDC_VERSION_TIME_H__ 202311L\n"
        "typedef unsigned long size_t;typedef long clock_t;typedef long time_t;\n"
        "@CLOCKS_PER_SEC 1000000L\n@TIME_UTC 1\n"
        "struct tm { int tm_sec;int tm_min;int tm_hour;int tm_mday;int tm_mon;"
        "int tm_year;int tm_wday;int tm_yday;int tm_isdst;long tm_gmtoff;const char *tm_zone; };\n"
        "#ifndef __ATOM_TIMESPEC_DEFINED\n@__ATOM_TIMESPEC_DEFINED\n"
        "struct timespec { time_t tv_sec; long tv_nsec; };\n#endif\n"
        "clock_t clock(void);double difftime(time_t,time_t);time_t mktime(struct tm *);\n"
        "time_t time(time_t *);char *asctime(const struct tm *);char *ctime(const time_t *);\n"
        "struct tm *gmtime(const time_t *);struct tm *localtime(const time_t *);\n"
        "size_t strftime(char *,size_t,const char *,const struct tm *);\n"
        "int timespec_get(struct timespec *,int);int timespec_getres(struct timespec *,int);\n#endif\n";
    if (equal(name, "threads.h")) return
        "#ifndef __ATOM_THREADS\n@__ATOM_THREADS\n@__STDC_VERSION_THREADS_H__ 202311L\n"
        "typedef unsigned long size_t;typedef long time_t;\n"
        "#ifndef __ATOM_TIMESPEC_DEFINED\n@__ATOM_TIMESPEC_DEFINED\n"
        "struct timespec { time_t tv_sec; long tv_nsec; };\n#endif\n"
        "typedef unsigned long thrd_t;typedef int (*thrd_start_t)(void *);\n"
        "typedef unsigned int tss_t;typedef void (*tss_dtor_t)(void *);\n"
        "typedef struct { int __data; } once_flag;\n"
        "typedef union { char __size[40]; long __align; } mtx_t;\n"
        "typedef union { char __size[48]; long __align; } cnd_t;\n"
        "@TSS_DTOR_ITERATIONS 4\n@ONCE_FLAG_INIT { 0 }\n"
        "enum { thrd_success=0, thrd_busy=1, thrd_error=2, thrd_nomem=3, thrd_timedout=4 };\n"
        "enum { mtx_plain=0, mtx_recursive=1, mtx_timed=2 };\n"
        "int thrd_create(thrd_t *,thrd_start_t,void *);int thrd_equal(thrd_t,thrd_t);\n"
        "thrd_t thrd_current(void);int thrd_sleep(const struct timespec *,struct timespec *);\n"
        "void thrd_exit(int);int thrd_detach(thrd_t);int thrd_join(thrd_t,int *);void thrd_yield(void);\n"
        "int mtx_init(mtx_t *,int);int mtx_lock(mtx_t *);int mtx_timedlock(mtx_t *,const struct timespec *);\n"
        "int mtx_trylock(mtx_t *);int mtx_unlock(mtx_t *);void mtx_destroy(mtx_t *);\n"
        "int cnd_init(cnd_t *);int cnd_signal(cnd_t *);int cnd_broadcast(cnd_t *);\n"
        "int cnd_wait(cnd_t *,mtx_t *);int cnd_timedwait(cnd_t *,mtx_t *,const struct timespec *);\n"
        "void cnd_destroy(cnd_t *);int tss_create(tss_t *,tss_dtor_t);void *tss_get(tss_t);\n"
        "int tss_set(tss_t,void *);void tss_delete(tss_t);void call_once(once_flag *,void (*)(void));\n#endif\n";
    if (equal(name, "tgmath.h")) return
        "#ifndef __ATOM_TGMATH\n@__ATOM_TGMATH\n@__STDC_VERSION_TGMATH_H__ 202311L\n"
        "#include <math.h>\n#include <complex.h>\n"
        "#define __ATOM_TG_REAL1(n) _Generic((x), float: n##f, long double: n##l, default: n)(x)\n"
        "#define sqrt(x) _Generic((x), float: sqrtf, long double: sqrtl, float _Complex: csqrtf, double _Complex: csqrt, long double _Complex: csqrtl, default: sqrt)(x)\n"
        "#define cbrt(x) _Generic((x), float: cbrtf, long double: cbrtl, default: cbrt)(x)\n"
        "#define fabs(x) _Generic((x), float: fabsf, long double: fabsl, float _Complex: cabsf, double _Complex: cabs, long double _Complex: cabsl, default: fabs)(x)\n"
        "#define sin(x) _Generic((x), float: sinf, long double: sinl, float _Complex: csinf, double _Complex: csin, long double _Complex: csinl, default: sin)(x)\n"
        "#define cos(x) _Generic((x), float: cosf, long double: cosl, float _Complex: ccosf, double _Complex: ccos, long double _Complex: ccosl, default: cos)(x)\n"
        "#define tan(x) _Generic((x), float: tanf, long double: tanl, float _Complex: ctanf, double _Complex: ctan, long double _Complex: ctanl, default: tan)(x)\n"
        "#define asin(x) _Generic((x), float: asinf, long double: asinl, float _Complex: casinf, double _Complex: casin, long double _Complex: casinl, default: asin)(x)\n"
        "#define acos(x) _Generic((x), float: acosf, long double: acosl, float _Complex: cacosf, double _Complex: cacos, long double _Complex: cacosl, default: acos)(x)\n"
        "#define atan(x) _Generic((x), float: atanf, long double: atanl, float _Complex: catanf, double _Complex: catan, long double _Complex: catanl, default: atan)(x)\n"
        "#define sinh(x) _Generic((x), float: sinhf, long double: sinhl, float _Complex: csinhf, double _Complex: csinh, long double _Complex: csinhl, default: sinh)(x)\n"
        "#define cosh(x) _Generic((x), float: coshf, long double: coshl, float _Complex: ccoshf, double _Complex: ccosh, long double _Complex: ccoshl, default: cosh)(x)\n"
        "#define tanh(x) _Generic((x), float: tanhf, long double: tanhl, float _Complex: ctanhf, double _Complex: ctanh, long double _Complex: ctanhl, default: tanh)(x)\n"
        "#define exp(x) _Generic((x), float: expf, long double: expl, float _Complex: cexpf, double _Complex: cexp, long double _Complex: cexpl, default: exp)(x)\n"
        "#define log(x) _Generic((x), float: logf, long double: logl, float _Complex: clogf, double _Complex: clog, long double _Complex: clogl, default: log)(x)\n"
        "#define log10(x) __ATOM_TG_REAL1(log10)\n"
        "#define log2(x) __ATOM_TG_REAL1(log2)\n"
        "#define floor(x) __ATOM_TG_REAL1(floor)\n"
        "#define ceil(x) __ATOM_TG_REAL1(ceil)\n"
        "#define round(x) __ATOM_TG_REAL1(round)\n"
        "#define trunc(x) __ATOM_TG_REAL1(trunc)\n"
        "#define rint(x) __ATOM_TG_REAL1(rint)\n"
        "#define nearbyint(x) __ATOM_TG_REAL1(nearbyint)\n"
        "#define atan2(y,x) _Generic((y)+(x), float: atan2f, long double: atan2l, default: atan2)((y),(x))\n"
        "#define pow(x,y) _Generic((x)+(y), float: powf, long double: powl, float _Complex: cpowf, double _Complex: cpow, long double _Complex: cpowl, default: pow)((x),(y))\n"
        "#define fmod(x,y) _Generic((x)+(y), float: fmodf, long double: fmodl, default: fmod)((x),(y))\n"
        "#define fmax(x,y) _Generic((x)+(y), float: fmaxf, long double: fmaxl, default: fmax)((x),(y))\n"
        "#define fmin(x,y) _Generic((x)+(y), float: fminf, long double: fminl, default: fmin)((x),(y))\n"
        "#define fdim(x,y) _Generic((x)+(y), float: fdimf, long double: fdiml, default: fdim)((x),(y))\n"
        "#define copysign(x,y) _Generic((x)+(y), float: copysignf, long double: copysignl, default: copysign)((x),(y))\n"
        "#define fma(x,y,z) _Generic((x)+(y)+(z), float: fmaf, long double: fmal, default: fma)((x),(y),(z))\n"
        "#define hypot(x,y) _Generic((x)+(y), float: hypotf, long double: hypotl, default: hypot)((x),(y))\n"
        "#undef __ATOM_TG_REAL1\n#endif\n";
    if (equal(name, "stdbit.h")) return
        "#ifndef __ATOM_STDBIT\n@__ATOM_STDBIT\n@__STDC_VERSION_STDBIT_H__ 202311L\n"
        "@__STDC_ENDIAN_LITTLE__ 1234\n@__STDC_ENDIAN_BIG__ 4321\n"
        "@__STDC_ENDIAN_NATIVE__ __STDC_ENDIAN_LITTLE__\n"
        "@__ATOM_STDBIT_BITS(x) __atom_type_bits(x)\n"
        "static inline unsigned long long __atom_stdbit_mask(unsigned int bits) {\n"
        "  if (bits >= 64) return ~0ULL;\n"
        "  return (1ULL << bits) - 1ULL;\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_lz(unsigned long long x, unsigned int bits) {\n"
        "  x = x & __atom_stdbit_mask(bits);\n"
        "  if (!x) return bits;\n"
        "  unsigned int n = 0; unsigned long long m = 1ULL << (bits - 1);\n"
        "  while (!(x & m)) { m = m >> 1; n = n + 1; }\n"
        "  return n;\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_tz(unsigned long long x, unsigned int bits) {\n"
        "  x = x & __atom_stdbit_mask(bits);\n"
        "  if (!x) return bits;\n"
        "  unsigned int n = 0;\n"
        "  while (!(x & 1ULL)) { x = x >> 1; n = n + 1; }\n"
        "  return n;\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_lo(unsigned long long x, unsigned int bits) {\n"
        "  if (bits < 64) x = (~x) & __atom_stdbit_mask(bits); else x = ~x;\n"
        "  return __atom_stdbit_lz(x, bits);\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_to(unsigned long long x, unsigned int bits) {\n"
        "  if (bits < 64) x = (~x) & __atom_stdbit_mask(bits); else x = ~x;\n"
        "  return __atom_stdbit_tz(x, bits);\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_pop(unsigned long long x, unsigned int bits) {\n"
        "  x = x & __atom_stdbit_mask(bits);\n"
        "  unsigned int n = 0;\n"
        "  while (x) { n = n + (unsigned int)(x & 1ULL); x = x >> 1; }\n"
        "  return n;\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_width(unsigned long long x, unsigned int bits) {\n"
        "  return bits - __atom_stdbit_lz(x, bits);\n"
        "}\n"
        "static inline unsigned long long __atom_stdbit_floor(unsigned long long x, unsigned int bits) {\n"
        "  x = x & __atom_stdbit_mask(bits);\n"
        "  if (!x) return 0;\n"
        "  return 1ULL << (bits - __atom_stdbit_lz(x, bits) - 1);\n"
        "}\n"
        "static inline unsigned long long __atom_stdbit_ceil(unsigned long long x, unsigned int bits) {\n"
        "  x = x & __atom_stdbit_mask(bits);\n"
        "  if (x <= 1ULL) return 1ULL;\n"
        "  unsigned int sh = bits - __atom_stdbit_lz(x - 1ULL, bits);\n"
        "  if (sh >= bits || sh >= 64) return 0;\n"
        "  return 1ULL << sh;\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_flz(unsigned long long x, unsigned int bits) {\n"
        "  unsigned int n = __atom_stdbit_lo(x, bits); return n < bits ? n + 1 : 0;\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_flo(unsigned long long x, unsigned int bits) {\n"
        "  unsigned int n = __atom_stdbit_lz(x, bits); return n < bits ? n + 1 : 0;\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_ftz(unsigned long long x, unsigned int bits) {\n"
        "  unsigned int n = __atom_stdbit_to(x, bits); return n < bits ? n + 1 : 0;\n"
        "}\n"
        "static inline unsigned int __atom_stdbit_fto(unsigned long long x, unsigned int bits) {\n"
        "  unsigned int n = __atom_stdbit_tz(x, bits); return n < bits ? n + 1 : 0;\n"
        "}\n"
        "static inline _Bool __atom_stdbit_hs(unsigned long long x, unsigned int bits) {\n"
        "  x = x & __atom_stdbit_mask(bits);\n"
        "  return x != 0 && (x & (x - 1ULL)) == 0;\n"
        "}\n"
        "@stdc_leading_zeros(x) __atom_stdbit_lz((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_leading_ones(x) __atom_stdbit_lo((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_trailing_zeros(x) __atom_stdbit_tz((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_trailing_ones(x) __atom_stdbit_to((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_first_leading_zero(x) __atom_stdbit_flz((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_first_leading_one(x) __atom_stdbit_flo((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_first_trailing_zero(x) __atom_stdbit_ftz((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_first_trailing_one(x) __atom_stdbit_fto((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_count_ones(x) __atom_stdbit_pop((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_count_zeros(x) (__ATOM_STDBIT_BITS(x) - __atom_stdbit_pop((unsigned long long)(x), __ATOM_STDBIT_BITS(x)))\n"
        "@stdc_has_single_bit(x) __atom_stdbit_hs((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_bit_width(x) __atom_stdbit_width((unsigned long long)(x), __ATOM_STDBIT_BITS(x))\n"
        "@stdc_bit_floor(x) ((typeof(x))__atom_stdbit_floor((unsigned long long)(x), __ATOM_STDBIT_BITS(x)))\n"
        "@stdc_bit_ceil(x) ((typeof(x))__atom_stdbit_ceil((unsigned long long)(x), __ATOM_STDBIT_BITS(x)))\n"
        "#endif\n";
    if (equal(name, "limits.h")) return
        "#ifndef __ATOM_LIMITS\n@__ATOM_LIMITS\n@__STDC_VERSION_LIMITS_H__ 202311L\n"
        "@CHAR_BIT 8\n@MB_LEN_MAX 16\n@BITINT_MAXWIDTH __BITINT_MAXWIDTH__\n"
        "@BOOL_WIDTH 1\n@BOOL_MAX 1\n"
        "@CHAR_WIDTH 8\n@SCHAR_WIDTH 8\n@UCHAR_WIDTH 8\n"
        "@CHAR_MIN (-128)\n@CHAR_MAX 127\n@SCHAR_MIN (-128)\n@SCHAR_MAX 127\n@UCHAR_MAX 255\n"
        "@SHRT_WIDTH 16\n@USHRT_WIDTH 16\n@SHRT_MIN (-32768)\n@SHRT_MAX 32767\n@USHRT_MAX 65535\n"
        "@INT_WIDTH 32\n@UINT_WIDTH 32\n@INT_MIN (-2147483647-1)\n@INT_MAX 2147483647\n@UINT_MAX 4294967295U\n"
        "@LONG_WIDTH 64\n@ULONG_WIDTH 64\n@LONG_MIN (-9223372036854775807L-1)\n@LONG_MAX 9223372036854775807L\n@ULONG_MAX 18446744073709551615UL\n"
        "@LLONG_WIDTH 64\n@ULLONG_WIDTH 64\n@LLONG_MIN (-9223372036854775807LL-1)\n@LLONG_MAX 9223372036854775807LL\n@ULLONG_MAX 18446744073709551615ULL\n#endif\n";
    if (equal(name, "stdint.h")) return
        "#ifndef __ATOM_STDINT\n@__ATOM_STDINT\n@__STDC_VERSION_STDINT_H__ 202311L\n"
        "@__ATOM_TYPES(T,N) typedef T int##N##_t,int_least##N##_t; typedef unsigned T uint##N##_t,uint_least##N##_t;\n"
        "__ATOM_TYPES(char,8) __ATOM_TYPES(short,16) __ATOM_TYPES(int,32) __ATOM_TYPES(long,64)\n#undef __ATOM_TYPES\n"
        "typedef char int_fast8_t;typedef unsigned char uint_fast8_t;\n"
        "typedef long intptr_t,intmax_t,int_fast16_t,int_fast32_t,int_fast64_t;\n"
        "typedef unsigned long uintptr_t,uintmax_t,uint_fast16_t,uint_fast32_t,uint_fast64_t;\n"
        "@INT8_WIDTH 8\n@INT16_WIDTH 16\n@INT32_WIDTH 32\n@INT64_WIDTH 64\n"
        "@UINT8_WIDTH 8\n@UINT16_WIDTH 16\n@UINT32_WIDTH 32\n@UINT64_WIDTH 64\n"
        "@INT8_MIN (-128)\n@INT8_MAX 127\n@UINT8_MAX 255\n"
        "@INT16_MIN (-32768)\n@INT16_MAX 32767\n@UINT16_MAX 65535\n"
        "@INT32_MIN (-2147483647-1)\n@INT32_MAX 2147483647\n@UINT32_MAX 4294967295U\n"
        "@INT64_MIN (-9223372036854775807L-1)\n@INT64_MAX 9223372036854775807L\n@UINT64_MAX 18446744073709551615UL\n"
        "@INT8_C(x) x\n@UINT8_C(x) x\n@INT16_C(x) x\n@UINT16_C(x) x\n"
        "@INT32_C(x) x\n@UINT32_C(x) x##U\n@INT64_C(x) x##L\n@UINT64_C(x) x##UL\n"
        "@INTMAX_C(x) x##L\n@UINTMAX_C(x) x##UL\n"
        "~_LEAST8 8\n~_LEAST16 16\n~_LEAST32 32\n~_LEAST64 64\n"
        "~_FAST8 8\n~_FAST16 64\n~_FAST32 64\n~_FAST64 64\n~PTR 64\n~MAX 64\n"
        "@SIZE_MAX UINT64_MAX\n@SIZE_WIDTH 64\n@PTRDIFF_MIN INT64_MIN\n@PTRDIFF_MAX INT64_MAX\n@PTRDIFF_WIDTH 64\n"
        "#ifndef WCHAR_MIN\n@WCHAR_MIN (-2147483647-1)\n#endif\n"
        "#ifndef WCHAR_MAX\n@WCHAR_MAX 2147483647\n#endif\n"
        "@WCHAR_WIDTH 32\n"
        "#ifndef WINT_MIN\n@WINT_MIN 0u\n#endif\n"
        "#ifndef WINT_MAX\n@WINT_MAX 0xffffffffu\n#endif\n"
        "@WINT_WIDTH 32\n"
        "@SIG_ATOMIC_MIN INT32_MIN\n@SIG_ATOMIC_MAX INT32_MAX\n@SIG_ATOMIC_WIDTH 32\n#endif\n";
    return 0;
}

/* Quoted includes try the containing directory before user search paths. */
long resolve_path(char *path, long name, long len, long angle, long embed) {
    if (!len) fail("invalid include path");
    builtin_text = 0;
    long absolute = source[name] == '/';
    long i = angle ? 0 : -1;
    if (absolute) i = dir_count;
    while (i <= dir_count) {
        long n = 0;
        char *dir = physical_name;
        if (i < 0) {
            n = slen(dir);
            while (n && dir[n-1] != '/') n = n - 1;
        } else if (i < dir_count) {
            dir = include_dirs[i];
            n = slen(dir);
        }
        if (n + len + 1 >= 4096) fail("include path is too long");
        long j = 0;
        while (j < n) {
            path[j] = dir[j];
            j = j + 1;
        }
        if (n && path[n-1] != '/') {
            path[n] = '/';
            n = n + 1;
        }
        j = 0;
        while (j < len) {
            path[n+j] = source[name+j];
            j = j + 1;
        }
        path[n+len] = 0;
        if (i == dir_count && !absolute) {
            if (!embed) builtin_text = builtin_header(path);
            return builtin_text != 0;
        }
        if (syscall(21, path, 4, 0) == 0) return 1;
        i = i + 1;
    }
    return 0;
}

long pp_source(char *buffer, long begin, long end);

void include_file(char *path) {
    long i = include_depth;
    parent_cursor[i] = cursor;
    parent_limit[i] = limit;
    parent_line[i] = scan_line;
    parent_name[i] = input_name;
    parent_path[i] = physical_name;
    parent_cond_floor[i] = cond_floor;
    cond_floor = cond_depth;
    include_depth = i + 1;
    scan_line = 1 - splice_count;
    if (builtin_text) cursor = expand_header(builtin_text);
    else cursor = read_input(path);
    physical_name = input_name = path;
    limit = source_size - 1;
}

long same_token_range(long a, long alen, long b, long blen) {
    if (alen == blen) {
        long i = 0;
        while (i < alen && source[a+i] == source[b+i]) i = i + 1;
        if (i == alen) return 1;
    }
    if (alen && blen && identifier_start_at(a) && identifier_start_at(b)) {
        if (identifier_scan(a, a + alen) == a + alen &&
            identifier_scan(b, b + blen) == b + blen)
            return identifier_equal(a, alen, b, blen);
    }
    return 0;
}

long same_token(long a, long b, long len) {
    return same_token_range(a, len, b, len);
}

long parameter_index(long id, long name, long len) {
    long i = 0;
    while (i < macro_arity[id] - 1) {
        long at = parameter_base[id] + i;
        if (identifier_equal(name, len, macro_parameter[at], macro_parameter_len[at]))
            return i;
        i = i + 1;
    }
    if (macro_variadic[id] && named(name, len, "__VA_ARGS__")) return i;
    return -1;
}

void macro_parameters(long id) {
    parameter_base[id] = parameter_used;
    macro_arity[id] = 0;
    macro_variadic[id] = 0;
    if (source[cursor] != '(') return;
    cursor = cursor + 1;
    macro_arity[id] = 1;
    horizontal_space();
    while (source[cursor] != ')') {
        if (source[cursor] == '.' && source[cursor+1] == '.' && source[cursor+2] == '.') {
            macro_variadic[id] = 1;
            cursor = cursor + 3;
            horizontal_space();
            if (source[cursor] != ')') fail("ellipsis must end a macro parameter list");
            break;
        }
        long name = cursor;
        if (!identifier_start_at(name)) fail("expected macro parameter name");
        cursor = identifier_end(name);
        long len = cursor - name;
        if (macro_arity[id] > 127 || parameter_used == 16384)
            fail("macro parameter capacity exceeded");
        if (named(name, len, "__VA_OPT__") || named(name, len, "__VA_ARGS__"))
            fail("reserved variadic macro parameter");
        if (parameter_index(id, name, len) >= 0) fail("duplicate macro parameter");
        long at = parameter_used;
        parameter_used = parameter_used + 1;
        macro_parameter[at] = name;
        macro_parameter_len[at] = len;
        macro_arity[id] = macro_arity[id] + 1;
        horizontal_space();
        if (source[cursor] == ')') break;
        if (source[cursor] != ',') fail("expected ',' in macro parameter list");
        cursor = cursor + 1;
        horizontal_space();
        if (source[cursor] == ')') fail("expected macro parameter after ','");
    }
    cursor = cursor + 1;
}

void validate_replacement(long id);
long identical_macro(long a, long b);

void directive(void) {
    input_line = current_line();
    long left = cursor;
    while (left > 0 && (source[left-1] == ' ' || source[left-1] == 9 ||
          source[left-1] == 11 || source[left-1] == 12)) left = left - 1;
    if (left > 0 && source[left-1] && source[left-1] != 10)
        fail("preprocessing directive must start the line");
    cursor = cursor + 1;
    horizontal_space();
    long p = cursor;
    cursor = identifier_end(p);
    long n = cursor - p;
    long active = active_cond();
    long negative = named(p, n, "ifndef") || named(p, n, "elifndef");
    long plain = named(p, n, "if") || named(p, n, "elif");
    if (named(p, n, "ifdef") || named(p, n, "ifndef") || named(p, n, "if")) {
        if (cond_depth >= 128) fail("conditional nesting capacity exceeded");
        long selected = 0;
        if (active) {
            if (plain) selected = condition_value();
            else selected = (macro_operand() != 0) != negative;
            directive_end();
        } else directive_skip();
        cond_active[cond_depth] = active && selected;
        cond_taken[cond_depth] = selected;
        cond_else[cond_depth] = 0;
        cond_depth = cond_depth + 1;
    } else if (named(p, n, "else") || named(p, n, "elif") ||
               named(p, n, "elifdef") || named(p, n, "elifndef")) {
        if (cond_depth <= cond_floor) fail("unmatched conditional branch");
        long i = cond_depth - 1;
        if (cond_else[i]) fail("conditional branch follows #else");
        long otherwise = named(p, n, "else");
        long parent = !i || cond_active[i-1];
        long selected = 0;
        if (otherwise) {
            cond_else[i] = 1;
            directive_end();
            selected = 1;
        } else if (parent && !cond_taken[i]) {
            if (plain) selected = condition_value();
            else selected = (macro_operand() != 0) != negative;
            directive_end();
        } else directive_skip();
        cond_active[i] = parent && !cond_taken[i] && selected;
        if (selected) cond_taken[i] = 1;
    } else if (named(p, n, "endif")) {
        if (cond_depth <= cond_floor) fail("unmatched #endif");
        directive_end();
        cond_depth = cond_depth - 1;
    } else if (!active) {
        directive_skip();
    } else if (named(p, n, "line")) {
        line_directive();
    } else if (named(p, n, "pragma")) {
        directive_skip();
    } else if (named(p, n, "include")) {
        file_directive(0);
    } else if (named(p, n, "embed")) {
        file_directive(1);
    } else if (named(p, n, "define")) {
        horizontal_space();
        long name = cursor;
        if (!identifier_start_at(name)) fail("expected a macro identifier");
        cursor = identifier_end(name);
        long len = cursor - name;
        if (location_macro(name, len)) fail("cannot redefine predefined macro");
        long previous = macro_lookup(name, len);
        if (previous && previous <= predefined_count) fail("cannot redefine predefined macro");
        if (macro_count >= 2047) fail("macro capacity exceeded");
        macro_count = macro_count + 1;
        long id = macro_count;
        macro_name[id] = name;
        macro_len[id] = len;
        macro_parameters(id);
        horizontal_space();
        macro_begin[id] = cursor;
        directive_skip();
        macro_end[id] = cursor;
        macro_has_hash[id] = 0;
        long i = macro_begin[id];
        while (i < cursor && source[i] != '#') i = i + 1;
        if (i < cursor) macro_has_hash[id] = 1;
        validate_replacement(id);
        if (previous) {
            if (!identical_macro(previous, id)) fail("incompatible macro redefinition");
            parameter_used = parameter_base[id];
            macro_count = macro_count - 1;
        }
    } else if (named(p, n, "undef")) {
        long id = macro_operand();
        if (id && id <= predefined_count) fail("cannot undefine predefined macro");
        if (id > 0) macro_len[id] = 0;
        directive_end();
    } else if (named(p, n, "warning")) {
        diagnostic_prefix();
        say(2, "warning: ");
        horizontal_space();
        long begin = cursor;
        directive_skip();
        write_all(2, source + begin, cursor - begin);
        say(2, "\n");
    } else if (named(p, n, "error")) {
        fail("active #error directive");
    } else if (!n) {
        directive_end();
    } else {
        fail("unsupported preprocessing directive");
    }
}

void pop_macro(void) {
    macro_depth = macro_depth - 1;
    macro_active[macro_stack[macro_depth]] = 0;
    scan_line = macro_line[macro_depth];
    cursor = macro_cursor[macro_depth];
    limit = macro_limit[macro_depth];
}

/* Expansion-only separators preserve token boundaries but disappear
 * during stringification. Disabled identifiers stay inert on rescans. */
unsigned char source_flags[262144];

long pp_flags(unsigned char *table, long pos) {
    return (table[pos >> 2] >> ((pos & 3) * 2)) & 3;
}

void set_pp_flags(unsigned char *table, long pos, long bits) {
    long shift = (pos & 3) * 2;
    long i = pos >> 2;
    table[i] = (table[i] & ~(3 << shift)) | (bits << shift);
}

long scan_gap;

void space(void) {
    long more = 1;
    while (more) {
        if (cursor >= limit && macro_depth > macro_floor) {
            pop_macro();
        } else if (cursor >= limit && prescan_depth) {
            more = 0;
        } else if (cursor >= limit && cond_depth != cond_floor) {
            input_line = current_line();
            fail("unterminated preprocessing conditional");
        } else if (cursor >= limit && include_depth) {
            include_depth = include_depth - 1;
            cursor = parent_cursor[include_depth];
            limit = parent_limit[include_depth];
            scan_line = parent_line[include_depth];
            input_name = parent_name[include_depth];
            physical_name = parent_path[include_depth];
            cond_floor = parent_cond_floor[include_depth];
        } else if (cursor >= limit) {
            more = 0;
        } else if (!macro_depth && !prescan_depth && source[cursor] == '#') {
            directive();
        } else {
            long c = source[cursor];
            if (c == ' ' || c == 9 || c == 13 || c == 10 || c == 12 || c == 11) {
                if (!(pp_flags(source_flags, cursor) & 1)) scan_gap = 1;
                if (c == 10) scan_line = scan_line + 1;
                cursor = cursor + 1;
            } else if (c == '/' && source[cursor + 1] == '/') {
                while (cursor < limit && source[cursor] != 10) cursor = cursor + 1;
            } else if (c == '/' && source[cursor + 1] == '*') {
                scan_gap = 1;
                input_line = current_line();
                cursor = cursor + 2;
                while (cursor + 1 < limit &&
                       (source[cursor] != '*' || source[cursor + 1] != '/')) {
                    if (source[cursor] == 10) scan_line = scan_line + 1;
                    cursor = cursor + 1;
                }
                if (cursor + 1 >= limit) fail("unterminated comment");
                cursor = cursor + 2;
            } else if (!prescan_depth && !active_cond()) {
                directive_skip();
            } else {
                more = 0;
            }
        }
    }
}

long floating(long t) {
    return t == TY_FLOAT || t == TY_DOUBLE || t == TY_EXT;
}

long complex_type(long t) {
    return t >= TY_CFLOAT && t <= TY_CEXT;
}

long complex_part(long t) {
    if (t == TY_CFLOAT) return TY_FLOAT;
    if (t == TY_CDOUBLE) return TY_DOUBLE;
    return TY_EXT;
}

long complex_of(long t) {
    if (t == TY_FLOAT) return TY_CFLOAT;
    if (t == TY_DOUBLE) return TY_CDOUBLE;
    return TY_CEXT;
}

long decimal_type(long t) {
    return t >= TY_DEC32 && t <= TY_DEC128;
}

long decimal_kind(long t) {
    return t - TY_DEC32;
}

/* Normalize the input digits by exact binary shifts in their original radix.
 * Keep a guard digit and the remaining tail for round-to-nearest-even. */
long real_token(void) {
    long p = start;
    long hex = source[p] == '0' && (source[p+1] == 'x' || source[p+1] == 'X');
    long base = hex ? 16 : 10;
    long marker = hex ? 'p' : 'e';
    if (hex) p = p + 2;
    long begin = p;
    while (digit(source[p]) < base || source[p] == 39) p = p + 1;
    if (source[p] != '.' && (source[p] | 32) != marker) return 0;
    if (in_condition) fail("floating constant in preprocessing expression");
    char d[23552];
    long first = 5200;
    long end = first;
    long point = -1;
    p = begin;
    while (1) {
        long c = source[p];
        if (c == '.' && point < 0) point = end;
        else if (digit(c) < base) {
            if (end >= 6224) fail("too many floating digits");
            d[end] = digit(c);
            end = end + 1;
        } else if (c != 39 || p == begin || digit(source[p-1]) >= base || digit(source[p+1]) >= base) break;
        p = p + 1;
    }
    if (first == end) fail("missing significand");
    if (point < 0) point = end;
    long exponent = 0;
    if ((source[p] | 32) == marker) {
        p = p + 1;
        long neg = source[p] == '-';
        if (neg || source[p] == '+') p = p + 1;
        if (digit(source[p]) >= 10) fail("missing floating exponent");
        while (digit(source[p]) < 10) {
            if (exponent < 10000) exponent = exponent * 10 + digit(source[p]);
            p = p + 1;
            if (source[p] == 39 && digit(source[p+1]) < 10) p = p + 1;
        }
        if (neg) exponent = -exponent;
    } else if (hex) fail("hexadecimal float requires an exponent");
    long single = 0;
    long extended = 0;
    long imaginary = 0;
    long decimal = -1;
    while (alpha(source[p])) {
        long suffix = source[p] | 32;
        long next = source[p + 1];
        if (!hex && (source[p] == 'd' || source[p] == 'D')) {
            if (single || extended || imaginary || decimal >= 0) fail("unsupported floating suffix");
            if (source[p] == 'd') {
                if (next == 'f') decimal = 0;
                else if (next == 'd') decimal = 1;
                else if (next == 'l') decimal = 2;
                else fail("unsupported floating suffix");
            } else {
                if (next == 'F') decimal = 0;
                else if (next == 'D') decimal = 1;
                else if (next == 'L') decimal = 2;
                else fail("unsupported floating suffix");
            }
            p = p + 2;
            if (alpha(source[p]) || digit(source[p]) < 10 || source[p] == 39)
                fail("unsupported floating suffix");
            break;
        }
        if (suffix == 'f') {
            if (single || extended) fail("unsupported floating suffix");
            single = 1;
        } else if (suffix == 'l') {
            if (single || extended) fail("unsupported floating suffix");
            extended = 1;
        } else if (suffix == 'i' || suffix == 'j') {
            if (imaginary) fail("unsupported floating suffix");
            imaginary = 1;
        } else fail("unsupported floating suffix");
        p = p + 1;
        if (source[p] == 39 || digit(source[p]) < 10)
            fail("unsupported floating suffix");
    }
    if (digit(source[p]) < 10 || source[p] == 39) fail("unsupported floating suffix");
    cursor = p;
    if (decimal >= 0) {
        long frac = end - point;
        long q0 = exponent - frac;
        long s = first;
        while (s < end && !d[s]) s = s + 1;
        struct __atom_dec x;
        x.sign = 0;
        x.kind = 0;
        x.exp = q0;
        x.len = 0;
        if (s < end) {
            long prec = __atom_dec_prec(decimal);
            long n = end - s;
            long keep = n;
            if (keep > prec + 2) keep = prec + 2;
            long i = 0;
            while (i < keep) {
                x.d[keep - 1 - i] = (unsigned char)d[s + i];
                i = i + 1;
            }
            x.len = keep;
            x.exp = q0 + (n - keep);
            long sticky = 0;
            i = s + keep;
            while (i < end) {
                if (d[i]) sticky = 1;
                i = i + 1;
            }
            __atom_dec_finish(decimal, &x, sticky ? 1 : 0);
            if (x.kind == 1) fail("floating constant out of range");
        } else __atom_dec_finish(decimal, &x, 0);
        unsigned long hi;
        unsigned long lo;
        __atom_dec_encode(decimal, &x, &hi, &lo);
        decimal_hi = (long)hi;
        decimal_lo = (long)lo;
        literal_type = TY_DEC32 + decimal;
        number = 0;
        ext_sign_exp = 0;
        return NUM;
    }
    long bits = single ? 23 : extended ? 63 : 52;
    long bias = single ? 127 : extended ? 16383 : 1023;
    if (extended) ext_sign_exp = 0;
    literal_type = imaginary ? (single ? TY_CFLOAT : extended ? TY_CEXT : TY_CDOUBLE)
                             : (single ? TY_FLOAT : extended ? TY_EXT : TY_DOUBLE);
    number = 0;
    while (first < end && !d[first]) first = first + 1;
    if (first == end) return NUM;
    if (hex) {
        exponent = exponent + 4 * (point - first - 1);
        point = first + 1;
    } else {
        point = point + exponent;
        exponent = 0;
        if (point - first < (extended ? -4952 : -330)) return NUM;
        if (point - first > (extended ? 4933 : 310)) fail("floating constant out of range");
    }
    while (first + 1 < point || (first + 1 == point && d[first] > 1)) {
        long i = first;
        long carry = 0;
        while (i < end) {
            long v = carry * base + d[i];
            d[i] = v >> 1;
            carry = v & 1;
            i = i + 1;
        }
        if (carry) {
            d[end] = base / 2;
            end = end + 1;
        }
        if (!d[first]) first = first + 1;
        exponent = exponent + 1;
    }
    if (exponent > bias && first < point) fail("floating constant out of range");
    if (exponent < -bias - bits) return NUM;
    long remaining = bits + 1;
    if (exponent < 1 - bias) {
        remaining = remaining + exponent + bias - 1;
        exponent = 1 - bias;
    }
    unsigned long mantissa = 0;
    while (1) {
        if (first < point || exponent <= 1 - bias || mantissa) {
            long bit = first < point && d[first];
            if (bit) d[first] = 0;
            if (!remaining) {
                while (first < end && !d[first]) first = first + 1;
                if (bit && ((mantissa & 1) || first < end)) {
                    mantissa = mantissa + 1;
                    if (extended && !mantissa) {
                        exponent = exponent + 1;
                        mantissa = 1ul << 63;
                    }
                }
                break;
            }
            mantissa = mantissa * 2 + bit;
            remaining = remaining - 1;
        } else exponent = exponent - 1;
        long carry = 0;
        long i = end;
        while (i > first) {
            i = i - 1;
            long v = d[i] * 2 + carry;
            carry = v >= base;
            d[i] = v - carry * base;
        }
        if (carry) {
            first = first - 1;
            d[first] = carry;
        }
    }
    if (extended) {
        if (exponent > bias) fail("floating constant out of range");
        number = mantissa;
        ext_sign_exp = (mantissa >> 63) ? exponent + bias : 0;
        literal_type = imaginary ? TY_CEXT : TY_EXT;
        return NUM;
    }
    if (exponent == bias && mantissa == (2ul << bits)) fail("floating constant out of range");
    number = ((exponent + bias - 1) << bits) + mantissa;
    literal_type = imaginary ? (single ? TY_CFLOAT : TY_CDOUBLE) : (single ? TY_FLOAT : TY_DOUBLE);
    return NUM;
}

void skip_literal_escape(void) {
    cursor = cursor + 1;
    if (cursor >= limit) fail("unterminated escape");
    long c = source[cursor];
    cursor = cursor + 1;
    if (c == 92 || c == 34 || c == 39 || c == '?') return;
    char *escapes = "abtnvfr";
    long i = 0;
    while (i < 7) {
        if (c == escapes[i]) return;
        i = i + 1;
    }
    if (c >= '0' && c <= '7') {
        long digits = 1;
        while (digits < 3 && cursor < limit && source[cursor] >= '0' && source[cursor] <= '7') {
            cursor = cursor + 1;
            digits = digits + 1;
        }
        return;
    }
    if (c == 'x' || c == 'o' || c == 'u' || c == 'U' || c == 'N') {
        if (cursor < limit && source[cursor] == '{') {
            cursor = cursor + 1;
            long digits = 0;
            while (cursor < limit && source[cursor] != '}') {
                if (source[cursor] == 10) fail("unterminated escape");
                cursor = cursor + 1;
                digits = digits + 1;
            }
            if (cursor >= limit || !digits) fail("invalid delimited escape");
            cursor = cursor + 1;
            return;
        }
        if (c == 'x') {
            long begin = cursor;
            while (cursor < limit && digit(source[cursor]) < 16) cursor = cursor + 1;
            if (cursor == begin) fail("expected hexadecimal escape digits");
            return;
        }
        if (c == 'o') fail("expected '{' after \\o");
        if (c == 'N') fail("unsupported escape");
        long n = c == 'u' ? 4 : 8;
        long k = 0;
        while (k < n) {
            if (cursor >= limit || digit(source[cursor]) >= 16)
                fail("expected hexadecimal escape digits");
            cursor = cursor + 1;
            k = k + 1;
        }
        return;
    }
    fail("unsupported escape");
}

long scan_string_constant(long enc, long quote) {
    literal_encoding = enc;
    while (cursor < limit && source[cursor] != quote && source[cursor] != 10) {
        if (source[cursor] == 92) skip_literal_escape();
        else cursor = cursor + 1;
    }
    if (cursor >= limit || source[cursor] != quote) fail("unterminated string literal");
    cursor = cursor + 1;
    return STR;
}

long scan_char_constant(long enc, long quote) {
    long p = cursor;
    if (p >= limit || source[p] == quote || source[p] == 10) fail("expected a character");
    long count = 0;
    long nb = 0;
    unsigned long packed = 0;
    long value = 0;
    while (p < limit && source[p] != quote) {
        if (source[p] == 10) fail("unterminated character literal");
        long cpflag = 0;
        long v = literal_element(&p, limit, &cpflag);
        if (enc == 0) {
            unsigned char buf[4];
            long cb = 0;
            if (cpflag) cb = encode_utf8(v, buf);
            else {
                if (v > 255) fail("escape exceeds byte range");
                buf[0] = (unsigned char)v;
                cb = 1;
            }
            long k = 0;
            while (k < cb) {
                if (nb >= 4) fail("character constant too long");
                packed = (packed << 8) | (unsigned long)buf[k];
                nb = nb + 1;
                k = k + 1;
            }
        } else {
            if (count) fail("character not encodable in a single code unit");
            if (enc == 1) {
                if (cpflag) {
                    unsigned char buf[4];
                    long cb = encode_utf8(v, buf);
                    if (cb != 1) fail("character not encodable in a single code unit");
                    value = buf[0];
                } else {
                    if (v > 255) fail("escape exceeds character range");
                    value = v;
                }
            } else if (enc == 2) {
                if (cpflag) {
                    if (v > 0xFFFF) fail("character not encodable in a single code unit");
                    value = v;
                } else {
                    if (v > 0xFFFF) fail("escape exceeds character range");
                    value = v;
                }
            } else {
                if (cpflag) {
                    if (v > 0x10FFFF) fail("character not encodable in a single code unit");
                    value = v;
                } else {
                    if ((unsigned long)v > 0xFFFFFFFFul) fail("escape exceeds character range");
                    value = v & 0xFFFFFFFFul;
                }
            }
            count = count + 1;
        }
    }
    if (p >= limit || source[p] != quote) fail("unterminated character literal");
    if (enc == 0) {
        if (!nb) fail("expected a character");
        if (nb == 1) {
            long b = (long)(packed & 255);
            value = b > 127 ? b - 256 : b;
        } else value = (long)(int)(unsigned int)packed;
        literal_type = TY_INT;
    } else if (enc == 1) literal_type = TY_UCHAR;
    else if (enc == 2) literal_type = TY_USHORT;
    else if (enc == 3) literal_type = TY_UINT;
    else {
        literal_type = TY_INT;
        value = (long)(int)(unsigned int)value;
    }
    number = value;
    cursor = p + 1;
    literal_encoding = enc;
    return NUM;
}

long scan(void) {
    space();
    token_line = current_line();
    input_line = token_line;
    start = cursor;
    literal_encoding = 0;
    if (cursor >= limit) return 0;
    unsigned long c0 = (unsigned char)source[cursor];
    long enc = 0;
    long plen = 0;
    if (c0 == 'u' && source[cursor + 1] == '8' &&
        (source[cursor + 2] == 34 || source[cursor + 2] == 39)) {
        enc = 1;
        plen = 2;
    } else if ((c0 == 'u' || c0 == 'U' || c0 == 'L') &&
               (source[cursor + 1] == 34 || source[cursor + 1] == 39)) {
        enc = c0 == 'u' ? 2 : c0 == 'U' ? 3 : 4;
        plen = 1;
    }
    if (enc) {
        cursor = cursor + plen;
        long quote = source[cursor];
        cursor = cursor + 1;
        if (quote == 39) return scan_char_constant(enc, quote);
        return scan_string_constant(enc, quote);
    }
    if (c0 == 39) {
        cursor = cursor + 1;
        return scan_char_constant(0, 39);
    }
    if (c0 == 34) {
        cursor = cursor + 1;
        return scan_string_constant(0, 34);
    }
    if (identifier_start_at(cursor)) {
        cursor = identifier_scan(cursor, limit);
        return ID;
    }
    long c = (long)c0;
    cursor = cursor + 1;
    if ((c >= '0' && c <= '9') || (c == '.' && digit(source[cursor]) < 10)) {
        if (real_token()) return NUM;
        long base = 10;
        unsigned long value = c - '0';
        if (c == '0' && (!in_line_directive || digit(source[cursor]) > 9)) {
            base = 8;
            long prefix = source[cursor];
            if (prefix == 'x' || prefix == 'X') base = 16;
            if (prefix == 'b' || prefix == 'B') base = 2;
            if (base != 8) {
                cursor = cursor + 1;
                if (digit(source[cursor]) >= base) fail("expected a digit after base prefix");
            }
        }
        while (digit(source[cursor]) < base || source[cursor] == 39) {
            if (source[cursor] == 39) {
                cursor = cursor + 1;
                if (digit(source[cursor]) >= base) fail("expected digit after separator");
            }
            unsigned long d = digit(source[cursor]);
            if (value > (~0ul - d) / base) fail("integer literal too large");
            value = value * base + d;
            cursor = cursor + 1;
        }
        long uns = 0;
        long longs = 0;
        long wb = 0;
        long suffix = source[cursor];
        if (suffix == 'u' || suffix == 'U') {
            uns = 1;
            cursor = cursor + 1;
        }
        suffix = source[cursor];
        if ((suffix == 'w' && source[cursor+1] == 'b') ||
            (suffix == 'W' && source[cursor+1] == 'B')) {
            wb = 1;
            cursor = cursor + 2;
        } else if (suffix == 'l' || suffix == 'L') {
            longs = 1;
            cursor = cursor + 1;
            if (source[cursor] == suffix) {
                longs = 2;
                cursor = cursor + 1;
            }
        }
        if (!uns && (source[cursor] == 'u' || source[cursor] == 'U')) {
            uns = 1;
            cursor = cursor + 1;
        }
        if (identifier_start_at(cursor) || (source[cursor] >= '0' && source[cursor] <= '9'))
            fail("unsupported integer literal");
        if (!uns && base == 10 && value > 9223372036854775807ul)
            fail("decimal literal too large for a signed integer");
        if (wb) {
            long bits = 2 - uns;
            unsigned long rest = value >> 1;
            while (rest) {
                bits = bits + 1;
                rest = rest >> 1;
            }
            if (bits > 64) fail("bit-precise literal exceeds 64 bits");
            literal_type = TY_BIT + bits * 2 + uns;
        } else if (uns || value > 9223372036854775807ul) {
            if (!longs && value <= 0xfffffffful) literal_type = TY_UINT;
            else if (longs == 2) literal_type = TY_ULLONG;
            else literal_type = TY_ULONG;
        } else if (longs == 2) literal_type = TY_LLONG;
        else if (!longs && value <= 2147483647ul) literal_type = TY_INT;
        else if (!in_condition && !longs && base != 10 && value <= 0xfffffffful) literal_type = TY_UINT;
        else literal_type = TY_LONG;
        number = (long)value;
        return NUM;
    }
    long b = source[cursor];
    if (c == '.' && b == '.' && source[cursor+1] == '.') {
        cursor = cursor + 2;
        return DOTS;
    }
    if (c == '-' && b == '>') {
        cursor = cursor + 1;
        return ARROW;
    }
    char *pairs = "==!=<=>=<<>>&&||++--";
    long i = 0;
    while (i <= DEC - EQ) {
        if (c == pairs[i*2] && b == pairs[i*2+1]) {
            c = EQ + i;
            cursor = cursor + 1;
            break;
        }
        i = i + 1;
    }
    if (source[cursor] == '=') {
        char *compound = "%&*+-/^|";
        i = 0;
        while (compound[i] && compound[i] != c) i = i + 1;
        if (compound[i] || c == SHL || c == SHR) {
            cursor = cursor + 1;
            return c + COMPOUND;
        }
    }
    if (!c) fail("embedded NUL in source");
    return c;
}

void scan_expanded(void);

long have_lookahead;
long lookahead_fields[10];

void token_fields(long *fields, long restore) {
    if (restore) {
        token = fields[0];
        start = fields[1];
        length = fields[2];
        number = fields[3];
        literal_type = fields[4];
        input_line = fields[5];
        ext_sign_exp = fields[6];
        decimal_hi = fields[7];
        decimal_lo = fields[8];
        literal_encoding = fields[9];
    } else {
        fields[0] = token;
        fields[1] = start;
        fields[2] = length;
        fields[3] = number;
        fields[4] = literal_type;
        fields[5] = input_line;
        fields[6] = ext_sign_exp;
        fields[7] = decimal_hi;
        fields[8] = decimal_lo;
        fields[9] = literal_encoding;
    }
}

void next(void) {
    if (have_lookahead) {
        token_fields(lookahead_fields, 1);
        have_lookahead = 0;
        return;
    }
    scan_expanded();
    if (dump_tokens && token) {
        if (dump_tokens == 1) {
            decimal(1, token_line);
            say(1, "\t");
        }
        write_all(1, source + start, length);
        if (dump_tokens == 1) say(1, "\n");
        else say(1, " ");
    }
}

long peek_token(void) {
    if (!have_lookahead) {
        long saved[10];
        token_fields(saved, 0);
        next();
        token_fields(lookahead_fields, 0);
        token_fields(saved, 1);
        have_lookahead = 1;
    }
    return lookahead_fields[0];
}

long named(long pos, long len, char *s) {
    long i = 0;
    while (i < len && s[i] && s[i] == source[pos + i]) i = i + 1;
    return i == len && !s[i];
}

long word(char *s) {
    return token == ID && named(start, length, s);
}

long accept(long t) {
    if (token != t) return 0;
    next();
    return 1;
}

long keyword(char *s) {
    if (!word(s)) return 0;
    next();
    return 1;
}

void expect(long t) {
    if (!accept(t)) fail("unexpected token");
}

/* Keep attribute spelling and feature tests in sync. */
long attribute_kind(void) {
    if (token != ID) fail("expected attribute name");
    long p = start;
    long n = length;
    if (n > 4 && source[p] == '_' && source[p+1] == '_' &&
        source[p+n-2] == '_' && source[p+n-1] == '_') {
        p = p + 2;
        n = n - 4;
    }
    if (named(p, n, "fallthrough")) return 1;
    if (named(p, n, "maybe_unused")) return 2;
    if (named(p, n, "deprecated")) return 4;
    if (named(p, n, "nodiscard")) return 8;
    if (named(p, n, "noreturn") || named(p, n, "_Noreturn")) return 16;
    return 0;
}
