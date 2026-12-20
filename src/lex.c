#include "atom.h"
#include "unicode_data.h"
#include "builtin_header_packed.h"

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
            if (value > 255) fail_frontend(DIAG_ESCAPE_EXCEEDS_BYTE_RANGE);
            *pos = *pos + 1;
        }
        if (*pos == begin) fail_frontend(DIAG_EXPECTED_HEXADECIMAL_ESCAPE_DIGITS);
        return value;
    }
    if (c == 92 || c == 34 || c == 39 || c == '?') return c;
    fail_frontend(DIAG_UNSUPPORTED_ESCAPE);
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
    } else fail_frontend(DIAG_INVALID_UTF_8_SEQUENCE);
    long i = 0;
    while (i < extra) {
        unsigned long d = (unsigned char)source[p + 1 + i];
        if ((d & 0xC0) != 0x80) fail_frontend(DIAG_INVALID_UTF_8_SEQUENCE);
        cp = (cp << 6) | (d & 0x3F);
        i = i + 1;
    }
    if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
        (extra == 3 && cp < 0x10000) || cp > 0x10FFFF ||
        (cp >= 0xD800 && cp <= 0xDFFF))
        fail_frontend(DIAG_INVALID_UTF_8_SEQUENCE);
    *pos = p + 1 + extra;
    return (long)cp;
}

long encode_utf8(long cp, unsigned char *out) {
    if (cp < 0) fail_frontend(DIAG_INVALID_CHARACTER_ENCODING);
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
        if (cp >= 0xD800 && cp <= 0xDFFF) fail_frontend(DIAG_INVALID_CHARACTER_ENCODING);
        out[0] = (unsigned char)(0xE0 | (cp >> 12));
        out[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (unsigned char)(0x80 | (cp & 0x3F));
        return 3;
    }
    if (cp > 0x10FFFF) fail_frontend(DIAG_INVALID_CHARACTER_ENCODING);
    out[0] = (unsigned char)(0xF0 | (cp >> 18));
    out[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (unsigned char)(0x80 | (cp & 0x3F));
    return 4;
}

long parse_ucn(long *pos) {
    long p = *pos;
    if (source[p] != 92 || (source[p + 1] != 'u' && source[p + 1] != 'U'))
        fail_frontend(DIAG_INVALID_UNIVERSAL_CHARACTER_NAME);
    long kind = source[p + 1];
    p = p + 2;
    unsigned long v = 0;
    if (source[p] == '{') {
        p = p + 1;
        long digits = 0;
        while (source[p] && source[p] != '}') {
            long d = digit(source[p]);
            if (d >= 16) fail_frontend(DIAG_INVALID_UNIVERSAL_CHARACTER_NAME);
            v = v * 16 + (unsigned long)d;
            if (v > 0x10FFFF) fail_frontend(DIAG_UNIVERSAL_CHARACTER_NAME_OUT_OF_RANGE);
            p = p + 1;
            digits = digits + 1;
        }
        if (!digits || source[p] != '}') fail_frontend(DIAG_INVALID_UNIVERSAL_CHARACTER_NAME);
        p = p + 1;
    } else {
        long n = kind == 'u' ? 4 : 8;
        long i = 0;
        while (i < n) {
            long d = digit(source[p]);
            if (d >= 16) fail_frontend(DIAG_INVALID_UNIVERSAL_CHARACTER_NAME);
            v = v * 16 + (unsigned long)d;
            p = p + 1;
            i = i + 1;
        }
    }
    if (v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF))
        fail_frontend(DIAG_INVALID_UNIVERSAL_CHARACTER_NAME);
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
            if (q > end) fail_frontend(DIAG_INVALID_UTF_8_SEQUENCE);
        } else if (cp == 92 && q < end && (source[q] == 'u' || source[q] == 'U')) {
            q = p;
            cp = parse_ucn(&q);
            if (q > end) fail_frontend(DIAG_INVALID_UNIVERSAL_CHARACTER_NAME);
        } else break;
        long flags = unicode_flags(cp);
        if (!(flags & (first ? 1 : 2))) fail_frontend(DIAG_INVALID_UNICODE_IDENTIFIER_CHARACTER);
        long ccc = flags >> 3;
        if ((flags & 4) || (ccc && last_ccc > ccc) ||
            (starter >= 0 && (!last_ccc || last_ccc < ccc) && unicode_composes(starter, cp)))
            fail_frontend(DIAG_IDENTIFIER_IS_NOT_IN_UNICODE_NFC);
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
        if (q > end) fail_frontend(DIAG_INVALID_UTF_8_SEQUENCE);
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
    if (p >= end) fail_frontend(DIAG_EXPECTED_A_CHARACTER);
    unsigned long raw = (unsigned char)source[p];
    if (raw != 92) {
        if (raw < 128) {
            *pos = p + 1;
            *codepoint = 1;
            return (long)raw;
        }
        long q = p;
        long cp = utf8_decode(&q);
        if (q > end) fail_frontend(DIAG_INVALID_UTF_8_SEQUENCE);
        *pos = q;
        *codepoint = 1;
        return cp;
    }
    p = p + 1;
    if (p >= end) fail_frontend(DIAG_UNTERMINATED_ESCAPE);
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
            fail_frontend(DIAG_NAMED_UNIVERSAL_CHARACTER_ESCAPES_ARE_NOT_SUPPORTED);
        fail_frontend(DIAG_UNSUPPORTED_ESCAPE);
    }
    if (c == 'x' || c == 'o') {
        long base = c == 'x' ? 16 : 8;
        unsigned long v = 0;
        if (p < end && source[p] == '{') {
            p = p + 1;
            long digits = 0;
            while (p < end && source[p] != '}') {
                long d = digit(source[p]);
                if (d >= base) fail_frontend(DIAG_INVALID_ESCAPE_DIGIT);
                if (v > 0xFFFFFFFFul / (unsigned long)base) fail_frontend(DIAG_ESCAPE_EXCEEDS_CHARACTER_RANGE);
                v = v * (unsigned long)base + (unsigned long)d;
                p = p + 1;
                digits = digits + 1;
            }
            if (!digits || p >= end || source[p] != '}') fail_frontend(DIAG_INVALID_DELIMITED_ESCAPE);
            p = p + 1;
        } else if (c == 'x') {
            long begin = p;
            while (p < end && digit(source[p]) < 16) {
                long d = digit(source[p]);
                if (v > 0xFFFFFFFFul / 16) fail_frontend(DIAG_ESCAPE_EXCEEDS_CHARACTER_RANGE);
                v = v * 16 + (unsigned long)d;
                p = p + 1;
            }
            if (p == begin) fail_frontend(DIAG_EXPECTED_HEXADECIMAL_ESCAPE_DIGITS);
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
    fail_frontend(DIAG_UNSUPPORTED_ESCAPE);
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

long listed_name(long pos, long len, char *names) {
    long id = 1;
    while (*names) {
        if (named(pos, len, names)) return id;
        names += slen(names) + 1;
        id++;
    }
    return 0;
}

/* Public builtins occupy the first group so feature probes and expression
 * parsing use the same spellings. Internal builtins are never advertised. */
#define PUBLIC_BUILTIN_COUNT 9
#define BUILTIN_ATOMIC_LAST 20
#define BUILTIN_FENV 21
#define BUILTIN_ATOMIC_ORDER 22
#define BUILTIN_COMPLEX_REAL 23
#define BUILTIN_COMPLEX_IMAG 24

long builtin_expression_id(void) {
    if (token != ID || length < 8 || source[start] != '_' || source[start+1] != '_')
        return 0;
    long base = 0;
    long prefix = 10;
    char *names;
    if (length > 10 && named(start, 10, "__builtin_")) {
        names = "va_start\0va_arg\0va_copy\0va_end\0offsetof\0complex\0"
                "add_overflow\0sub_overflow\0mul_overflow\0";
    } else if (named(start, 7, "__atom_")) {
        base = PUBLIC_BUILTIN_COUNT;
        prefix = 7;
        names = "atomic_load\0atomic_store\0atomic_exchange\0atomic_fetch_add\0"
                "atomic_fetch_sub\0atomic_fetch_and\0atomic_fetch_or\0atomic_fetch_xor\0"
                "atomic_cmpxchg\0atomic_fence\0atomic_lock_free\0"
                "fenv\0atomic_order_check\0cx_real\0cx_imag\0cx_conj\0";
    } else return 0;
    long id = listed_name(start + prefix, length - prefix, names);
    return id ? id + base : 0;
}

enum ProbeKind {
    PROBE_INCLUDE = 1, PROBE_EMBED, PROBE_INCLUDE_NEXT, PROBE_C_ATTRIBUTE,
    PROBE_BUILTIN, PROBE_FEATURE, PROBE_EXTENSION, PROBE_ATTRIBUTE,
    PROBE_IDENTIFIER, PROBE_MODULE
};

long probe_name(long p, long n) {
    if (n < 8 || source[p] != '_' || source[p+1] != '_') return 0;
    return listed_name(p + 2, n - 2,
        "has_include\0has_embed\0has_include_next\0has_c_attribute\0"
        "has_builtin\0has_feature\0has_extension\0has_attribute\0"
        "is_identifier\0building_module\0");
}

long location_macro(long p, long n) {
    return named(p, n, "__FILE__") || named(p, n, "__LINE__");
}

long macro_operand(void) {
    horizontal_space();
    long pos = cursor;
    if (!identifier_start_at(pos)) fail_frontend(DIAG_EXPECTED_A_MACRO_IDENTIFIER);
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
    if (cursor < limit && source[cursor] != 10) fail_frontend(DIAG_UNEXPECTED_TEXT_AFTER_DIRECTIVE);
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
const unsigned char *builtin_text;
char builtin_decoded[BUILTIN_DECODED_CAPACITY];

/* Built-in text uses @ for #define and ~ for a family of integer limits. */
long expand_header(char *text);

long resource_slot = -1;
long system_dir_start;
long hosted;
long no_system_includes;
char *resource_dir;
char *sysroot = "";
char system_paths[4][4096];

long append_path(char *out, long n, char *part) {
    while (*part) {
        if (n == 4095) fail_frontend(DIAG_INCLUDE_PATH_IS_TOO_LONG);
        out[n++] = *part++;
    }
    out[n] = 0;
    return n;
}

void add_include_dir(char *path) {
    if (dir_count == 128) fail_frontend(DIAG_TOO_MANY_INCLUDE_DIRECTORIES);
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
            fail_frontend(DIAG_RESOURCE_DIR_MUST_CONTAIN_A_READABLE_INCLUDE_DIRECTORY);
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
    if (!len) fail_frontend(DIAG_INVALID_INCLUDE_PATH);
    builtin_text = 0;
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
        if (n + len + 1 >= 4096) fail_frontend(DIAG_INCLUDE_PATH_IS_TOO_LONG);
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
                builtin_text = tgmath_packed;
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
    if (builtin_text) {
        long size = packed_text_size(builtin_text);
        unpack_text(builtin_decoded, builtin_text, size);
        builtin_decoded[size] = 0;
        cursor = expand_header(builtin_decoded);
    } else cursor = read_input(path);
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
            if (source[cursor] != ')') fail_frontend(DIAG_ELLIPSIS_MUST_END_A_MACRO_PARAMETER_LIST);
            break;
        }
        long name = cursor;
        if (!identifier_start_at(name)) fail_frontend(DIAG_EXPECTED_MACRO_PARAMETER_NAME);
        cursor = identifier_end(name);
        long len = cursor - name;
        if (macro_arity[id] > 127 || parameter_used >= 131072)
            fail_frontend(DIAG_MACRO_PARAMETER_CAPACITY_EXCEEDED);
        if (named(name, len, "__VA_OPT__") || named(name, len, "__VA_ARGS__"))
            fail_frontend(DIAG_RESERVED_VARIADIC_MACRO_PARAMETER);
        if (parameter_index(id, name, len) >= 0) fail_frontend(DIAG_DUPLICATE_MACRO_PARAMETER);
        long at = parameter_used;
        parameter_used = parameter_used + 1;
        macro_parameter[at] = name;
        macro_parameter_len[at] = len;
        macro_arity[id] = macro_arity[id] + 1;
        horizontal_space();
        if (source[cursor] == ')') break;
        if (source[cursor] != ',') fail_frontend(DIAG_EXPECTED_COMMA_IN_MACRO_PARAMETER_LIST);
        cursor = cursor + 1;
        horizontal_space();
        if (source[cursor] == ')') fail_frontend(DIAG_EXPECTED_MACRO_PARAMETER_AFTER_COMMA);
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
            if (once_count == 4096) fail_frontend(DIAG_TOO_MANY_PRAGMA_ONCE_FILES);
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
    fail_frontend(DIAG_EXPECTED_ON_COMMA_OFF_OR_DEFAULT_IN_STDC_FLOATING_PRAGMA);
}

void directive(void) {
    input_line = current_line();
    long left = cursor;
    while (left > 0 && (source[left-1] == ' ' || source[left-1] == 9 ||
          source[left-1] == 11 || source[left-1] == 12)) left = left - 1;
    if (left > 0 && source[left-1] && source[left-1] != 10)
        fail_frontend(DIAG_PREPROCESSING_DIRECTIVE_MUST_START_THE_LINE);
    cursor = cursor + 1;
    horizontal_space();
    long p = cursor;
    cursor = identifier_end(p);
    long n = cursor - p;
    long active = active_cond();
    long negative = named(p, n, "ifndef") || named(p, n, "elifndef");
    long plain = named(p, n, "if") || named(p, n, "elif");
    if (named(p, n, "ifdef") || named(p, n, "ifndef") || named(p, n, "if")) {
        if (cond_depth >= 128) fail_frontend(DIAG_CONDITIONAL_NESTING_CAPACITY_EXCEEDED);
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
        if (cond_depth <= cond_floor) fail_frontend(DIAG_UNMATCHED_CONDITIONAL_BRANCH);
        long i = cond_depth - 1;
        if (cond_else[i]) fail_frontend(DIAG_CONDITIONAL_BRANCH_FOLLOWS_HASH_ELSE);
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
        if (cond_depth <= cond_floor) fail_frontend(DIAG_UNMATCHED_HASH_ENDIF);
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
        if (!identifier_start_at(name)) fail_frontend(DIAG_EXPECTED_A_MACRO_IDENTIFIER);
        cursor = identifier_end(name);
        long len = cursor - name;
        if (location_macro(name, len)) fail_frontend(DIAG_CANNOT_REDEFINE_PREDEFINED_MACRO);
        long previous = macro_lookup(name, len);
        long predefined = previous && previous <= predefined_count;
        /* glibc repeats these definitions verbatim in stdc-predef.h. */
        if (predefined && (!hosted || search_slot < system_dir_start ||
            search_slot >= dir_count || (!named(name, len, "__STDC_IEC_60559_COMPLEX__") &&
            !named(name, len, "__STDC_ISO_10646__")))) fail_frontend(DIAG_CANNOT_REDEFINE_PREDEFINED_MACRO);
        if (macro_count >= 8191) fail_frontend(DIAG_MACRO_CAPACITY_EXCEEDED);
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
                if (previous <= predefined_count) fail_frontend(DIAG_CANNOT_REDEFINE_PREDEFINED_MACRO);
                fail_frontend(DIAG_INCOMPATIBLE_MACRO_REDEFINITION);
            }
            parameter_used = parameter_base[id];
            macro_count = macro_count - 1;
        }
    } else if (named(p, n, "undef")) {
        long id = macro_operand();
        if (id && id <= predefined_count) fail_frontend(DIAG_CANNOT_UNDEFINE_PREDEFINED_MACRO);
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
        fail_frontend(DIAG_ACTIVE_HASH_ERROR_DIRECTIVE);
    } else if (!n) {
        directive_end();
    } else {
        fail_frontend(DIAG_UNSUPPORTED_PREPROCESSING_DIRECTIVE);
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
            fail_frontend(DIAG_UNTERMINATED_PREPROCESSING_CONDITIONAL);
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
                if (cursor + 1 >= limit) fail_frontend(DIAG_UNTERMINATED_COMMENT);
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
    if (in_condition) fail_frontend(DIAG_FLOATING_CONSTANT_IN_PREPROCESSING_EXPRESSION);
    char d[23552];
    long first = 5200;
    long end = first;
    long point = -1;
    p = begin;
    while (1) {
        long c = source[p];
        if (c == '.' && point < 0) point = end;
        else if (digit(c) < base) {
            if (end >= 6224) fail_frontend(DIAG_TOO_MANY_FLOATING_DIGITS);
            d[end] = digit(c);
            end = end + 1;
        } else if (c != 39 || p == begin || digit(source[p-1]) >= base || digit(source[p+1]) >= base) break;
        p = p + 1;
    }
    if (first == end) fail_frontend(DIAG_MISSING_SIGNIFICAND);
    if (point < 0) point = end;
    long exponent = 0;
    if ((source[p] | 32) == marker) {
        p = p + 1;
        long neg = source[p] == '-';
        if (neg || source[p] == '+') p = p + 1;
        if (digit(source[p]) >= 10) fail_frontend(DIAG_MISSING_FLOATING_EXPONENT);
        while (digit(source[p]) < 10) {
            if (exponent < 10000) exponent = exponent * 10 + digit(source[p]);
            p = p + 1;
            if (source[p] == 39 && digit(source[p+1]) < 10) p = p + 1;
        }
        if (neg) exponent = -exponent;
    } else if (hex) fail_frontend(DIAG_HEXADECIMAL_FLOAT_REQUIRES_AN_EXPONENT);
    long single = 0;
    long extended = 0;
    long imaginary = 0;
    long decimal = -1;
    while (alpha(source[p])) {
        long suffix = source[p] | 32;
        long next = source[p + 1];
        if (!hex && (source[p] == 'd' || source[p] == 'D')) {
            if (single || extended || imaginary || decimal >= 0) fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
            if (source[p] == 'd') {
                if (next == 'f') decimal = 0;
                else if (next == 'd') decimal = 1;
                else if (next == 'l') decimal = 2;
                else fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
            } else {
                if (next == 'F') decimal = 0;
                else if (next == 'D') decimal = 1;
                else if (next == 'L') decimal = 2;
                else fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
            }
            p = p + 2;
            if (alpha(source[p]) || digit(source[p]) < 10 || source[p] == 39)
                fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
            break;
        }
        if (suffix == 'f') {
            if (single || extended) fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
            single = 1;
        } else if (suffix == 'l') {
            if (single || extended) fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
            extended = 1;
        } else if (suffix == 'i' || suffix == 'j') {
            if (imaginary) fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
            imaginary = 1;
        } else fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
        p = p + 1;
        if (source[p] == 39 || digit(source[p]) < 10)
            fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
    }
    if (digit(source[p]) < 10 || source[p] == 39) fail_frontend(DIAG_UNSUPPORTED_FLOATING_SUFFIX);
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
            if (x.kind == 1) fail_frontend(DIAG_FLOATING_CONSTANT_OUT_OF_RANGE);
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
        if (point - first > (extended ? 4933 : 310)) fail_frontend(DIAG_FLOATING_CONSTANT_OUT_OF_RANGE);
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
    if (exponent > bias && first < point) fail_frontend(DIAG_FLOATING_CONSTANT_OUT_OF_RANGE);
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
        if (exponent > bias) fail_frontend(DIAG_FLOATING_CONSTANT_OUT_OF_RANGE);
        number = mantissa;
        ext_sign_exp = (mantissa >> 63) ? exponent + bias : 0;
        literal_type = imaginary ? TY_CEXT : TY_EXT;
        return NUM;
    }
    if (exponent == bias && mantissa == (2ul << bits)) fail_frontend(DIAG_FLOATING_CONSTANT_OUT_OF_RANGE);
    number = ((exponent + bias - 1) << bits) + mantissa;
    literal_type = imaginary ? (single ? TY_CFLOAT : TY_CDOUBLE) : (single ? TY_FLOAT : TY_DOUBLE);
    return NUM;
}

void skip_literal_escape(void) {
    cursor = cursor + 1;
    if (cursor >= limit) fail_frontend(DIAG_UNTERMINATED_ESCAPE);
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
                if (source[cursor] == 10) fail_frontend(DIAG_UNTERMINATED_ESCAPE);
                cursor = cursor + 1;
                digits = digits + 1;
            }
            if (cursor >= limit || !digits) fail_frontend(DIAG_INVALID_DELIMITED_ESCAPE);
            cursor = cursor + 1;
            return;
        }
        if (c == 'x') {
            long begin = cursor;
            while (cursor < limit && digit(source[cursor]) < 16) cursor = cursor + 1;
            if (cursor == begin) fail_frontend(DIAG_EXPECTED_HEXADECIMAL_ESCAPE_DIGITS);
            return;
        }
        if (c == 'o') fail("expected '{' after \\o");
        if (c == 'N') fail_frontend(DIAG_UNSUPPORTED_ESCAPE);
        long n = c == 'u' ? 4 : 8;
        long k = 0;
        while (k < n) {
            if (cursor >= limit || digit(source[cursor]) >= 16)
                fail_frontend(DIAG_EXPECTED_HEXADECIMAL_ESCAPE_DIGITS);
            cursor = cursor + 1;
            k = k + 1;
        }
        return;
    }
    fail_frontend(DIAG_UNSUPPORTED_ESCAPE);
}

long scan_string_constant(long enc, long quote) {
    literal_encoding = enc;
    while (cursor < limit && source[cursor] != quote && source[cursor] != 10) {
        if (source[cursor] == 92) skip_literal_escape();
        else cursor = cursor + 1;
    }
    if (cursor >= limit || source[cursor] != quote) fail_frontend(DIAG_UNTERMINATED_STRING_LITERAL);
    cursor = cursor + 1;
    return STR;
}

long scan_char_constant(long enc, long quote) {
    long p = cursor;
    if (p >= limit || source[p] == quote || source[p] == 10) fail_frontend(DIAG_EXPECTED_A_CHARACTER);
    long count = 0;
    long nb = 0;
    unsigned long packed = 0;
    long value = 0;
    while (p < limit && source[p] != quote) {
        if (source[p] == 10) fail_frontend(DIAG_UNTERMINATED_CHARACTER_LITERAL);
        long cpflag = 0;
        long v = literal_element(&p, limit, &cpflag);
        if (enc == 0) {
            unsigned char buf[4];
            long cb = 0;
            if (cpflag) cb = encode_utf8(v, buf);
            else {
                if (v > 255) fail_frontend(DIAG_ESCAPE_EXCEEDS_BYTE_RANGE);
                buf[0] = (unsigned char)v;
                cb = 1;
            }
            long k = 0;
            while (k < cb) {
                if (nb >= 4) fail_frontend(DIAG_CHARACTER_CONSTANT_TOO_LONG);
                packed = (packed << 8) | (unsigned long)buf[k];
                nb = nb + 1;
                k = k + 1;
            }
        } else {
            if (count) fail_frontend(DIAG_CHARACTER_NOT_ENCODABLE_IN_A_SINGLE_CODE_UNIT);
            if (enc == 1) {
                if (cpflag) {
                    unsigned char buf[4];
                    long cb = encode_utf8(v, buf);
                    if (cb != 1) fail_frontend(DIAG_CHARACTER_NOT_ENCODABLE_IN_A_SINGLE_CODE_UNIT);
                    value = buf[0];
                } else {
                    if (v > 255) fail_frontend(DIAG_ESCAPE_EXCEEDS_CHARACTER_RANGE);
                    value = v;
                }
            } else if (enc == 2) {
                if (cpflag) {
                    if (v > 0xFFFF) fail_frontend(DIAG_CHARACTER_NOT_ENCODABLE_IN_A_SINGLE_CODE_UNIT);
                    value = v;
                } else {
                    if (v > 0xFFFF) fail_frontend(DIAG_ESCAPE_EXCEEDS_CHARACTER_RANGE);
                    value = v;
                }
            } else {
                if (cpflag) {
                    if (v > 0x10FFFF) fail_frontend(DIAG_CHARACTER_NOT_ENCODABLE_IN_A_SINGLE_CODE_UNIT);
                    value = v;
                } else {
                    if ((unsigned long)v > 0xFFFFFFFFul) fail_frontend(DIAG_ESCAPE_EXCEEDS_CHARACTER_RANGE);
                    value = v & 0xFFFFFFFFul;
                }
            }
            count = count + 1;
        }
    }
    if (p >= limit || source[p] != quote) fail_frontend(DIAG_UNTERMINATED_CHARACTER_LITERAL);
    if (enc == 0) {
        if (!nb) fail_frontend(DIAG_EXPECTED_A_CHARACTER);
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
                if (digit(source[cursor]) >= base) fail_frontend(DIAG_EXPECTED_A_DIGIT_AFTER_BASE_PREFIX);
            }
        }
        while (digit(source[cursor]) < base || source[cursor] == 39) {
            if (source[cursor] == 39) {
                cursor = cursor + 1;
                if (digit(source[cursor]) >= base) fail_frontend(DIAG_EXPECTED_DIGIT_AFTER_SEPARATOR);
            }
            unsigned long d = digit(source[cursor]);
            if (value > (~0ul - d) / base) fail_frontend(DIAG_INTEGER_LITERAL_TOO_LARGE);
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
            fail_frontend(DIAG_UNSUPPORTED_INTEGER_LITERAL);
        if (!uns && base == 10 && value > 9223372036854775807ul)
            fail_frontend(DIAG_DECIMAL_LITERAL_TOO_LARGE_FOR_A_SIGNED_INTEGER);
        if (wb) {
            long bits = 2 - uns;
            unsigned long rest = value >> 1;
            while (rest) {
                bits = bits + 1;
                rest = rest >> 1;
            }
            if (bits > 64) fail_frontend(DIAG_BIT_PRECISE_LITERAL_EXCEEDS_64_BITS);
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
    if (!c) fail_frontend(DIAG_EMBEDDED_NUL_IN_SOURCE);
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
        if (auto_used >= AUTO_WORDS) fail_frontend(DIAG_AUTO_INITIALIZER_TOKEN_CAPACITY_EXCEEDED);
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
    if (!accept(t)) fail_frontend(DIAG_UNEXPECTED_TOKEN);
}

/* Keep attribute spelling and feature tests in sync. */
long attribute_kind(void) {
    if (token != ID) fail_frontend(DIAG_EXPECTED_ATTRIBUTE_NAME);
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
