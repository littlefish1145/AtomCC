#include "atom.h"
#include "unicode_data.h"
#include "tgmath_text.h"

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

/* Decode once, on the first non-ASCII identifier. Keep the existing
 * binary searches and avoid decoding a block on every lookup. */
unsigned long unicode_ranges[UNICODE_RANGE_COUNT];
unsigned long unicode_compositions[UNICODE_COMPOSITION_COUNT];
long unicode_ready;

unsigned long unicode_integer(long *cursor) {
    unsigned long value = 0;
    long shift = 0;
    long byte;
    do {
        byte = unicode_encoded[(*cursor)++];
        value |= (unsigned long)(byte & 127) << shift;
        shift += 7;
    } while (byte >= 128);
    return value;
}

void unicode_prepare(void) {
    if (unicode_ready) return;
    unicode_ready = 1;
    long cursor = 0;
    unsigned long start = 0;
    long i = 0;
    while (i < UNICODE_RANGE_COUNT) {
        start += unicode_integer(&cursor);
        unsigned long row = unicode_integer(&cursor);
        unsigned long flags = unicode_flag_codes[row & 63];
        unicode_ranges[i++] = start | ((row >> 6) << 21) | (flags << 42);
    }
    unsigned long pair = 0;
    i = 0;
    while (i < UNICODE_COMPOSITION_COUNT) {
        pair += unicode_integer(&cursor);
        unicode_compositions[i++] = pair;
    }
}

long unicode_flags(long cp) {
    if (cp < 128) {
        if (alpha(cp)) return 3;
        if (cp >= '0' && cp <= '9') return 2;
        return 0;
    }
    unicode_prepare();
    long low = 0;
    long high = sizeof(unicode_ranges) / 8;
    while (low < high) {
        long mid = (low + high) / 2;
        unsigned long row = unicode_ranges[mid];
        long first = row & 0x1fffff;
        long last = first + ((row >> 21) & 0x1fffff);
        if (cp < first) high = mid;
        else if (cp > last) low = mid + 1;
        else return row >> 42;
    }
    return 0;
}

long unicode_composes(long a, long b) {
    if (a >= 0x1100 && a < 0x1113 && b >= 0x1161 && b < 0x1176) return 1;
    if (a >= 0xac00 && a <= 0xd7a3 && (a - 0xac00) % 28 == 0 &&
        b > 0x11a7 && b < 0x11c3) return 1;
    unsigned long pair = (unsigned long)a * 0x110000 + b;
    unicode_prepare();
    long low = 0;
    long high = sizeof(unicode_compositions) / 8;
    while (low < high) {
        long mid = (low + high) / 2;
        if (unicode_compositions[mid] < pair) low = mid + 1;
        else if (unicode_compositions[mid] > pair) high = mid;
        else return 1;
    }
    return 0;
}

long identifier_scan(long p, long end) {
    long first = 1;
    long starter = -1;
    long last_ccc = 0;
    while (p < end) {
        long cp = (unsigned char)source[p];
        long q = p + 1;
        if (alpha(cp) || (cp >= '0' && cp <= '9')) {
        } else if (cp >= 128) {
            q = p;
            cp = utf8_decode(&q);
            if (q > end) fail("invalid UTF-8 sequence");
        } else if (cp == 92 && q < end && (source[q] == 'u' || source[q] == 'U')) {
            q = p;
            cp = parse_ucn(&q);
            if (q > end) fail("invalid universal character name");
        } else break;
        long flags = unicode_flags(cp);
        if (!(flags & (first ? 1 : 2))) fail("invalid Unicode identifier character");
        long ccc = flags >> 3;
        if ((flags & 4) || (ccc && last_ccc > ccc) ||
            (starter >= 0 && (!last_ccc || last_ccc < ccc) && unicode_composes(starter, cp)))
            fail("identifier is not in Unicode NFC");
        if (!ccc) starter = cp;
        last_ccc = ccc;
        first = 0;
        p = q;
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
long parent_search_slot[32];
long search_slot = -1;
long resolved_slot;
long once_count;
long once_device[4096];
long once_inode[4096];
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
long macro_name[8192];
long macro_len[8192];
long macro_begin[8192];
long macro_end[8192];
char macro_variadic[8192];
char macro_has_hash[8192];
long macro_arity[8192]; /* Zero denotes an object-like macro, otherwise arity + 1. */
long parameter_used;
int parameter_base[8192];
int macro_parameter[131072];
int macro_parameter_len[131072];
long macro_active[8192];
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
    return named(p, n, "__has_c_attribute") || named(p, n, "__has_include") ||
        named(p, n, "__has_include_next") || named(p, n, "__has_embed") ||
        named(p, n, "__has_builtin") || named(p, n, "__has_feature") ||
        named(p, n, "__has_extension") || named(p, n, "__has_attribute") ||
        named(p, n, "__is_identifier") || named(p, n, "__building_module");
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

void file_directive(long kind);
void line_directive(void);

char *include_dirs[128];
long dir_count;
char *builtin_text;
char **builtin_tail;

/* Built-in text uses @ for #define and ~ for a family of integer limits. */
long expand_header(char *text, char **tail);

char *builtin_header(char *name) {
    if (equal(name, "stdarg.h")) return
            "#ifdef __need___va_list\n#undef __need___va_list\n"
            "typedef __builtin_va_list __gnuc_va_list;\n"
            "#elif !defined(__ATOM_STDARG)\n@__ATOM_STDARG\n"
            "@__STDC_VERSION_STDARG_H__ 202311L\n"
            "typedef __builtin_va_list va_list;\n"
            "@va_start(ap,...) __builtin_va_start(ap)\n"
            "@va_arg __builtin_va_arg\n@va_copy __builtin_va_copy\n"
            "@va_end(ap) ((void)(ap))\n#endif\n";
    if (equal(name, "string.h")) return
        "#ifndef __ATOM_STRING\n@__ATOM_STRING\n@__STDC_VERSION_STRING_H__ 202311L\n"
        "#include <stddef.h>\n"
        "void *memcpy(void *restrict,const void *restrict,size_t);\n"
        "void *memmove(void *,const void *,size_t);\n"
        "void *memset(void *,int,size_t);\n"
        "int memcmp(const void *,const void *,size_t);\n"
        "void *memchr(const void *,int,size_t);\n"
        "@memchr(p,c,n) _Generic((1?(p):(void *)1),const void *:(const void *)(memchr)((p),(c),(n)),default:(memchr)((p),(c),(n)))\n#endif\n";
    if (equal(name, "stdlib.h")) return
        "#ifndef __ATOM_STDLIB\n@__ATOM_STDLIB\n@__STDC_VERSION_STDLIB_H__ 202311L\n"
        "#include <stddef.h>\n@EXIT_SUCCESS 0\n@EXIT_FAILURE 1\n"
        "void *malloc(size_t);void *calloc(size_t,size_t);void *realloc(void *,size_t);void free(void *);\n"
        "[[noreturn]] void abort(void);[[noreturn]] void exit(int);\n#endif\n";
    if (equal(name, "stdalign.h")) return "\n";
    if (equal(name, "stdnoreturn.h")) return "@noreturn _Noreturn\n@__noreturn_is_defined 1\n";
    if (equal(name, "stdckdint.h")) return
        "@__STDC_VERSION_STDCKDINT_H__ 202311L\n"
        "@ckd_add(r,a,b) __builtin_add_overflow((a),(b),(r))\n"
        "@ckd_sub(r,a,b) __builtin_sub_overflow((a),(b),(r))\n"
        "@ckd_mul(r,a,b) __builtin_mul_overflow((a),(b),(r))\n";
    if (equal(name, "stdbool.h")) return "@__bool_true_false_are_defined 1\n";
    if (equal(name, "stddef.h")) return
        "#ifndef __ATOM_STDDEF\n@__ATOM_STDDEF\n@__STDC_VERSION_STDDEF_H__ 202311L\n"
        "typedef unsigned long size_t;typedef long ptrdiff_t;typedef int wchar_t;\n"
        "typedef __atom_max_align max_align_t;typedef typeof(nullptr) nullptr_t;\n"
        "@NULL nullptr\n@offsetof(t,m) __builtin_offsetof(t,m)\n#endif\n";
    if (equal(name, "fenv.h")) return
        "#ifndef __ATOM_FENV\n@__ATOM_FENV\n@__STDC_VERSION_FENV_H__ 202311L\n"
        "@FE_TONEAREST 0\n@FE_DOWNWARD 1024\n@FE_UPWARD 2048\n@FE_TOWARDZERO 3072\n"
        "typedef struct __atom_environment { unsigned int __x87[7]; unsigned int __mxcsr; } fenv_t;\n"
        "@FE_DFL_ENV ((const fenv_t *)-1)\n"
        "int fegetround(void);int fesetround(int);\n"
        "int fegetenv(fenv_t *);int fesetenv(const fenv_t *);int feholdexcept(fenv_t *);\n"
        "@FE_INVALID 1\n"
        "@FE_DIVBYZERO 4\n"
        "@FE_OVERFLOW 8\n"
        "@FE_UNDERFLOW 16\n"
        "@FE_INEXACT 32\n"
        "@FE_ALL_EXCEPT 61\n"
        "typedef unsigned short fexcept_t;\n"
        "typedef struct __atom_mode {unsigned short __cw,__pad;unsigned int __mxcsr;} femode_t;\n"
        "@FE_DFL_MODE ((const femode_t *)-1L)\n"
        "int fegetmode(femode_t *);int fesetmode(const femode_t *);int feupdateenv(const fenv_t *);\n"
        "int fetestexcept(int);int feclearexcept(int);int feraiseexcept(int);int fesetexcept(int);\n"
        "int fegetexceptflag(fexcept_t *,int);int fesetexceptflag(const fexcept_t *,int);\n"
        "int fetestexceptflag(const fexcept_t *,int);\n"
        "@fetestexcept(p) __atom_fenv(0,p)\n"
        "@feclearexcept(p) __atom_fenv(1,p)\n"
        "@feraiseexcept(p) __atom_fenv(2,p)\n"
        "@fegetexceptflag(p,m) __atom_fenv(3,p,m)\n"
        "@fesetexceptflag(p,m) __atom_fenv(4,p,m)\n"
        "@fetestexceptflag(p,m) __atom_fenv(5,p,m)\n"
        "@fesetexcept(p) __atom_fenv(6,p)\n"
        "@fegetenv(p) __atom_fenv(7,p)\n"
        "@fesetenv(p) __atom_fenv(8,p)\n"
        "@feholdexcept(p) __atom_fenv(9,p)\n"
        "@feupdateenv(p) __atom_fenv(10,p)\n"
        "@fegetmode(p) __atom_fenv(11,p)\n"
        "@fesetmode(p) __atom_fenv(12,p)\n"
        "@fegetround() __atom_fenv(13)\n"
        "@fesetround(p) __atom_fenv(14,p)\n"
        "#endif\n";
    if (equal(name, "float.h")) return
        "#ifndef __ATOM_FLOAT\n@__ATOM_FLOAT\n@__STDC_VERSION_FLOAT_H__ 202311L\n"
        "@FLT_RADIX 2\n@FLT_ROUNDS ((45 >> (__atom_fenv(13) >> 9)) & 3)\n@FLT_EVAL_METHOD 0\n@DECIMAL_DIG 21\n"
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
        "@atomic_init(p,v) (__atom_atomic_store((p),(v)))\n"
        "@atomic_is_lock_free(p) __atom_atomic_lock_free((p))\n"
        "@atomic_load(p) __atom_atomic_load((p))\n"
        "@atomic_load_explicit(p,o) __atom_atomic_load(((__atom_atomic_order_check((o),0)),(p)))\n"
        "@atomic_store(p,v) (__atom_atomic_store((p),(v)))\n"
        "@atomic_store_explicit(p,v,o) (__atom_atomic_store(((__atom_atomic_order_check((o),1)),(p)),(v)))\n"
        "@atomic_exchange(p,v) __atom_atomic_exchange((p),(v))\n"
        "@atomic_exchange_explicit(p,v,o) __atom_atomic_exchange(((__atom_atomic_order_check((o),2)),(p)),(v))\n"
        "@atomic_compare_exchange_strong(p,e,d) __atom_atomic_cmpxchg((p),(e),(d))\n"
        "@atomic_compare_exchange_strong_explicit(p,e,d,s,f) __atom_atomic_cmpxchg(((__atom_atomic_order_check((s),2)),(__atom_atomic_order_check((f),3)),(p)),(e),(d))\n"
        "@atomic_compare_exchange_weak(p,e,d) __atom_atomic_cmpxchg((p),(e),(d))\n"
        "@atomic_compare_exchange_weak_explicit(p,e,d,s,f) __atom_atomic_cmpxchg(((__atom_atomic_order_check((s),2)),(__atom_atomic_order_check((f),3)),(p)),(e),(d))\n"
        "@atomic_fetch_add(p,v) __atom_atomic_fetch_add((p),(v))\n"
        "@atomic_fetch_add_explicit(p,v,o) __atom_atomic_fetch_add(((__atom_atomic_order_check((o),2)),(p)),(v))\n"
        "@atomic_fetch_sub(p,v) __atom_atomic_fetch_sub((p),(v))\n"
        "@atomic_fetch_sub_explicit(p,v,o) __atom_atomic_fetch_sub(((__atom_atomic_order_check((o),2)),(p)),(v))\n"
        "@atomic_fetch_or(p,v) __atom_atomic_fetch_or((p),(v))\n"
        "@atomic_fetch_or_explicit(p,v,o) __atom_atomic_fetch_or(((__atom_atomic_order_check((o),2)),(p)),(v))\n"
        "@atomic_fetch_xor(p,v) __atom_atomic_fetch_xor((p),(v))\n"
        "@atomic_fetch_xor_explicit(p,v,o) __atom_atomic_fetch_xor(((__atom_atomic_order_check((o),2)),(p)),(v))\n"
        "@atomic_fetch_and(p,v) __atom_atomic_fetch_and((p),(v))\n"
        "@atomic_fetch_and_explicit(p,v,o) __atom_atomic_fetch_and(((__atom_atomic_order_check((o),2)),(p)),(v))\n"
        "@atomic_thread_fence(o) ((__atom_atomic_order_check((o),2)),__atom_atomic_fence())\n"
        "@atomic_signal_fence(o) ((__atom_atomic_order_check((o),2)),__atom_atomic_fence())\n"
        "@atomic_flag_test_and_set(p) (__atom_atomic_exchange((p),1) != 0)\n"
        "@atomic_flag_test_and_set_explicit(p,o) (__atom_atomic_exchange(((__atom_atomic_order_check((o),2)),(p)),1) != 0)\n"
        "@atomic_flag_clear(p) (__atom_atomic_store((p),0))\n"
        "@atomic_flag_clear_explicit(p,o) (__atom_atomic_store(((__atom_atomic_order_check((o),1)),(p)),0))\n"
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

long resource_slot = -1;
long system_dir_start;
long hosted;
long no_system_includes;
char *resource_dir;
char *sysroot = "";
char system_paths[4][4096];

long append_path(char *out, long n, char *part) {
    while (*part) {
        if (n == 4095) fail("include path is too long");
        out[n++] = *part++;
    }
    out[n] = 0;
    return n;
}

void add_include_dir(char *path) {
    if (dir_count == 128) fail("too many include directories");
    include_dirs[dir_count++] = path;
}

/* Native Clang installs commonly expose resources under lib/clang/VERSION.
 * Pick the greatest numeric major version without starting a subprocess. */
long find_clang_resource(char *base, char *out) {
    long fd = syscall(2, base, 65536, 0);
    if (fd < 0) return 0;
    long best = -1;
    long records[512];
    long used;
    while ((used = syscall(217, fd, records, sizeof records)) > 0) {
        char *record = (char *)records;
        long pos = 0;
        while (pos < used) {
            char *name = record + pos + 19;
            long size = (unsigned char)record[pos + 16] + 256 * (unsigned char)record[pos + 17];
            pos += size;
            if (*name < '0' || *name > '9') continue;
            char *p = name;
            long major = 0;
            while (*p >= '0' && *p <= '9' && major < 10000)
                major = major * 10 + *p++ - '0';
            if ((*p && *p != '.') || major <= best) continue;
            char path[4096];
            long n = append_path(path, 0, base);
            n = append_path(path, n, "/");
            n = append_path(path, n, name);
            n = append_path(path, n, "/include");
            append_path(path, n, "/stddef.h");
            if (!syscall(21, path, 4, 0)) {
                path[n] = 0;
                append_path(out, 0, path);
                best = major;
            }
        }
    }
    syscall(3, fd, 0, 0);
    return best >= 0;
}

void configure_headers(void) {
    system_dir_start = dir_count;
    if (no_system_includes) return;
    char root[4096];
    long n = append_path(root, 0, sysroot);
    if (resource_dir) {
        long r = append_path(system_paths[0], 0, resource_dir);
        append_path(system_paths[0], r, "/include");
        if (syscall(21, system_paths[0], 4, 0))
            fail("-resource-dir must contain a readable include directory");
        resource_slot = dir_count;
        add_include_dir(system_paths[0]);
    } else if (hosted) {
        append_path(root, n, "/usr/lib/clang");
        long found = find_clang_resource(root, system_paths[0]);
        if (!found) {
            append_path(root, n, "/usr/local/lib/clang");
            found = find_clang_resource(root, system_paths[0]);
        }
        if (found) {
            resource_slot = dir_count;
            add_include_dir(system_paths[0]);
        }
        else diagnostic("Clang resource headers not found; use -resource-dir to enable them");
    }
    if (!hosted) return;
    char *suffixes[] = {"/usr/local/include", "/usr/include/x86_64-linux-gnu", "/usr/include"};
    long i = 0;
    while (i < 3) {
        append_path(system_paths[i+1], append_path(system_paths[i+1], 0, sysroot), suffixes[i]);
        add_include_dir(system_paths[i+1]);
        i++;
    }
}

/* Quoted includes try the containing directory before user search paths. */
long resolve_path(char *path, long name, long len, long angle, long embed, long next_header) {
    if (!len) fail("invalid include path");
    builtin_text = 0;
    builtin_tail = 0;
    long absolute = source[name] == '/';
    long i = angle ? 0 : -1;
    if (next_header) {
        if (absolute) return 0;
        i = search_slot + 1;
    } else if (absolute) i = dir_count;
    resolved_slot = -1;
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
            resolved_slot = i;
            return builtin_text != 0;
        }
        /* These headers need target macros supplied by the native headers. */
        if (i == resource_slot && !absolute && i >= 0) {
            char *header = path + n;
            if (equal(header, "limits.h") || equal(header, "float.h") ||
                (!hosted && (equal(header, "stdint.h") ||
                equal(header, "stdatomic.h")))) {
                i++;
                continue;
            }
        }
        long info[32];
        if (syscall(4, path, info, 0) == 0 && (info[3] & 61440) == 32768 &&
            syscall(21, path, 4, 0) == 0) {
            if (!absolute) resolved_slot = i;
            if (hosted && !absolute && !embed && i >= system_dir_start &&
                equal(path + n, "tgmath.h")) {
                builtin_text = TGMATH_TEXT;
                builtin_tail = tgmath_tail;
            }
            return 1;
        }
        i = i + 1;
    }
    return 0;
}

long pp_source(char *buffer, long begin, long end);

void include_file(char *path) {
    if (!builtin_text && once_count) {
        long info[32];
        if (syscall(4, path, info, 0) == 0) {
            long j = 0;
            while (j < once_count) {
                if (info[0] == once_device[j] && info[1] == once_inode[j]) return;
                j++;
            }
        }
    }
    long i = include_depth;
    parent_cursor[i] = cursor;
    parent_limit[i] = limit;
    parent_line[i] = scan_line;
    parent_name[i] = input_name;
    parent_path[i] = physical_name;
    parent_search_slot[i] = search_slot;
    search_slot = resolved_slot;
    parent_cond_floor[i] = cond_floor;
    cond_floor = cond_depth;
    include_depth = i + 1;
    scan_line = 1 - splice_count;
    if (builtin_text) cursor = expand_header(builtin_text, builtin_tail);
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
        if (macro_arity[id] > 127 || parameter_used >= 131072)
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

/* Binary FP always uses the live hardware environment and never contracts
 * operations. These conservative choices are valid for all three settings. */
long pragma_space(long p, long end) {
    while (p < end) {
        if (source[p] <= 32) p = p + 1;
        else if (p+1 < end && source[p] == '/' && source[p+1] == '/') return end;
        else if (p+1 < end && source[p] == '/' && source[p+1] == '*') {
            p = p + 2;
            while (p+1 < end && (source[p] != '*' || source[p+1] != '/')) p = p + 1;
            p = p + 2;
        } else break;
    }
    return p;
}

void check_pragma(long p, long end) {
    p = pragma_space(p, end);
    if (p >= end) return;
    long next_word = identifier_scan(p, end);
    if (named(p, next_word-p, "once") && pragma_space(next_word, end) == end) {
        long info[32];
        if (physical_name && syscall(4, physical_name, info, 0) == 0) {
            long i = 0;
            while (i < once_count) {
                if (info[0] == once_device[i] && info[1] == once_inode[i]) return;
                i++;
            }
            if (once_count == 4096) fail("too many pragma once files");
            once_device[once_count] = info[0];
            once_inode[once_count++] = info[1];
        }
        return;
    }
    if (!named(p, next_word-p, "STDC")) return;
    p = pragma_space(next_word, end);
    if (p >= end || source[p] != 'F') return;
    next_word = identifier_scan(p, end);
    if (!named(p, next_word-p, "FENV_ACCESS") && !named(p, next_word-p, "FP_CONTRACT")) return;
    p = pragma_space(next_word, end);
    if (p < end) {
        next_word = identifier_scan(p, end);
        long n = next_word - p;
        if ((named(p,n,"ON") || named(p,n,"OFF") || named(p,n,"DEFAULT")) &&
            pragma_space(next_word, end) == end) return;
    }
    fail("expected ON, OFF or DEFAULT in STDC floating pragma");
}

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
        long begin = cursor;
        directive_skip();
        check_pragma(begin, cursor);
    } else if (named(p, n, "include") || named(p, n, "include_next")) {
        file_directive(named(p, n, "include_next") ? 2 : 0);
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
        long predefined = previous && previous <= predefined_count;
        /* glibc repeats these definitions verbatim in stdc-predef.h. */
        if (predefined && (!hosted || search_slot < system_dir_start ||
            search_slot >= dir_count || (!named(name, len, "__STDC_IEC_60559_COMPLEX__") &&
            !named(name, len, "__STDC_ISO_10646__")))) fail("cannot redefine predefined macro");
        if (macro_count >= 8191) fail("macro capacity exceeded");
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
            if (!identical_macro(previous, id)) {
                if (previous <= predefined_count) fail("cannot redefine predefined macro");
                fail("incompatible macro redefinition");
            }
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
unsigned char source_flags[SOURCE_CAPACITY / 4];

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
            search_slot = parent_search_slot[include_depth];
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

/* Static auto declarations replay expanded tokens through the ordinary
 * initializer, without invoking the preprocessor a second time. */
#define AUTO_WORDS 81920
long *auto_tokens;
long auto_used;
long auto_pos;

void read_token(void) {
    if (have_lookahead) {
        token_fields(lookahead_fields, 1);
        have_lookahead = 0;
        return;
    }
    if (auto_pos >= 0 && auto_pos < auto_used) {
        token_fields(auto_tokens + auto_pos, 1);
        auto_pos = auto_pos + 10;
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

void next(void) {
    if (auto_pos < 0) {
        if (auto_used >= AUTO_WORDS) fail("auto initializer token capacity exceeded");
        token_fields(auto_tokens + auto_used, 0);
        auto_used = auto_used + 10;
    }
    read_token();
}

long peek_token(void) {
    if (!have_lookahead) {
        long saved[10];
        token_fields(saved, 0);
        read_token();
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
    if (named(p, n, "unsequenced")) return 64;
    if (named(p, n, "reproducible")) return 128;
    return 0;
}
