#include "atom.h"
#include "decimal_helpers.h"

#define ST_STATIC 1
#define ST_EXTERN 2
#define ST_REGISTER 4

/* Base type in the low bits, with TY_POINTER added for each pointer level. */

enum GlobalKind : unsigned char {
    GLOBAL_OBJECT = 1, GLOBAL_FUNCTION, GLOBAL_ARRAY, GLOBAL_TYPEDEF, GLOBAL_ENUMERATOR
};

long globals;
long g_name[8192];
long g_len[8192];
long g_type[8192];
int g_source_type[8192];
int g_signature[8192];
int g_source_signature[8192];
long runtime_helpers[8];
long runtime_dec_helpers[128];
char helper_global[8192];
long signature_count;
int signature_result[8192];
char signature_arity[8192];
char signature_variadic[8192];
int signature_base[8192];
int signature_args[262144];
long signature_used;
long declarator_name;
long declarator_length;
long declarator_count;
enum GlobalKind g_kind[8192];
long g_address[8192];
long g_defined[8192];
long g_size[8192];
long g_const[8192];
long g_value[8192];
char g_static[8192];
int g_unit[8192];
int g_visible_unit[8192];
int g_declared_count[8192];
long input_unit;
long declared_global;
char g_inline[8192];
int g_inline_unit[8192];
int g_body_unit[8192];
char g_prior_definition[8192];
long g_prior_address[8192];
char g_external_definition[8192];
char g_inline_violation[8192];
char g_allocated[8192];
char g_initialized[8192];
char g_tentative[8192];
char g_tls_decl[8192];
long synthetic_count;
long l_global[4096];
char l_register[4096];

long global_value_defined(long g) {
    if (g_kind[g] == GLOBAL_FUNCTION) return g_defined[g];
    return (g_kind[g] == GLOBAL_OBJECT || g_kind[g] == GLOBAL_ARRAY) && g_allocated[g];
}

long local_count;
long l_name[4096];
long l_len[4096];
long l_type[4096];
long l_array[4096];
long l_offset[4096];
long l_const[4096];
long l_value[4096];
char l_attributes[4096];
char label_attributes[4096];
int type_attributes[4096];
char member_attributes[16384];
long pending_decl_flags;
long last_declarator_flags;
long last_parameter_flags;
long frame;
long scope_start;
long return_type;
long return_slot;
long active_function;
char g_attributes[8192];
char g_tls[8192];
long g_tls_off[8192];
long g_tls_align[8192];
long tls_size;
long tls_align;
long discarded_call;
long tag_count;
long tag_base;
int tag_name[8192];
int tag_len[8192];
int tag_type[8192];
long type_definitions;
long next_enum = TY_ENUM;
char enum_underlying[2048];
char enum_fixed[2048];
char enum_defined[2048];
int enum_unit[2048];
int enum_name[2048];
int enum_name_len[2048];
int enum_first[2048];
long enumerator_count;
int enumerator_name[16384];
int enumerator_len[16384];
long enumerator_value[16384];
short enumerator_next[16384];
long next_aggregate = TY_AGGREGATE + 2;
int aggregate_size[2048];
int aggregate_unit[2048];
int aggregate_name[2048];
int aggregate_name_len[2048];
char aggregate_align[2048];
char flexible[2048];
char member_quals[2048];
char aggregate_union[2048];
char aggregate_started[2048];
int aggregate_first[2048];
long member_count;
int member_name[16384];
int member_len[16384];
int member_type[16384];
int member_offset[16384];
char member_shift[16384];
char member_align[16384];
char member_bits[16384];
int member_array[16384];
short member_next[16384];
short member_owner[16384];
int anonymous_parent[2048];

long object_mode;
long fix_count;
char fix_kind[16384];
long fix_symbol[16384];
long fix_site[16384];
long data_fix_count;
int data_fix_site[8192];
int data_fix_symbol[8192];
long data_fix_addend[8192];
long infer_no_equals;
long sa_symbol;
long sa_addend;
long sa_type;
long sa_lvalue;
long sa_bitfield;
long result;
/* 0: value, 1: object, 2: constexpr, m + 2: bit-field in member m. */
long lvalue;
long register_lvalue;
long const_address;
long const_fix;
long const_value;
long array_size;
long constant_context;
long loop_target;
long break_count;
long switch_type;
long switch_base;
long switch_default;
long case_count;
long case_value[8192];
long case_target[8192];
long label_count;
int label_name[4096];
int label_len[4096];
int label_address[4096];
int label_pending[4096];
/* Each live VLA links to the preceding declaration, including across
 * nested blocks. Offsets refer to slots in the fixed RBP frame. */
long vla_top;
long vla_count;
int vla_parent[4096];
int vla_saved[4096];
long break_vla;
long continue_vla;
long switch_vla;
int label_vla[4096];
long exit_count;
int exit_site[4096];
int exit_label[4096];
int exit_vla[4096];
long nesting;
long breaks[8192];

long same(long p, long len, long q, long n) {
    return identifier_equal(p, len, q, n);
}

long link_global(long p, long n) {
    long fallback = 0;
    long i = globals;
    while (i) {
        if (same(p, n, g_name[i], g_len[i])) {
            if (g_unit[i] == input_unit) return i;
            if (!g_static[i] && g_kind[i] < GLOBAL_TYPEDEF) fallback = i;
        }
        i = i - 1;
    }
    return fallback;
}

/* Source lookup sees declarations from the current input only.
 * Link lookup can find an external symbol before this input redeclares it. */
long global(long p, long n) {
    long i = globals;
    while (i) {
        if (g_visible_unit[i] == input_unit && same(p, n, g_name[i], g_len[i])) return i;
        i = i - 1;
    }
    return 0;
}

long new_global(long p, long n, long type) {
    if (globals >= 8191) fail_frontend(DIAG_GLOBAL_SYMBOL_CAPACITY_EXCEEDED);
    globals = globals + 1;
    g_unit[globals] = input_unit;
    g_visible_unit[globals] = input_unit;
    g_name[globals] = p;
    g_len[globals] = n;
    g_type[globals] = type;
    g_source_type[globals] = type;
    return globals;
}

long local(long p, long n) {
    long i = local_count;
    while (i) {
        if (same(p, n, l_name[i], l_len[i])) return i;
        i = i - 1;
    }
    return 0;
}

long scalar_base(long type) {
    if (type >= TY_ENUM && type < TY_AGGREGATE) return enum_underlying[type];
    return type;
}

long aggregate(long type) {
    return type >= TY_AGGREGATE && type < TY_FUNCTION;
}

long function_type(long type) {
    return type >= TY_FUNCTION && type < TY_ARRAY;
}

/* Bit-precise types encode their precision and a low unsigned bit. */
long bitint(long t) {
    return t >= TY_BIT && t < TY_FLOAT;
}

long arrays;
int element[8192];
int bound[8192];
int array_bytes[8192];

long array_type(long t) {
    return t >= TY_ARRAY && t < TY_QUAL;
}

long plain(long t);
long qualifiers(long t);

long compatible_aggregate(long a, long b);
long compatible_enum(long a, long b);

long compatible_type(long a, long b) {
    if (a == b) return 1;
    if (a / TY_POINTER != b / TY_POINTER) return 0;
    a = a % TY_POINTER;
    b = b % TY_POINTER;
    if (qualifiers(a) || qualifiers(b))
        return qualifiers(a) == qualifiers(b) && compatible_type(plain(a), plain(b));
    if (function_type(a) && function_type(b)) {
        long x = a - TY_FUNCTION;
        long y = b - TY_FUNCTION;
        if (signature_arity[x] != signature_arity[y] || signature_variadic[x] != signature_variadic[y] ||
            !compatible_type(signature_result[x], signature_result[y])) return 0;
        long i = 0;
        while (i < signature_arity[x]) {
            if (!compatible_type(signature_args[signature_base[x] + i], signature_args[signature_base[y] + i])) return 0;
            i = i + 1;
        }
        return 1;
    }
    if (array_type(a) && array_type(b)) {
        long x = bound[a - TY_ARRAY];
        long y = bound[b - TY_ARRAY];
        if (x > 0 && y > 0 && x != y) return 0;
        return compatible_type(element[a - TY_ARRAY], element[b - TY_ARRAY]);
    }
    if (aggregate(a) && aggregate(b)) return compatible_aggregate(a, b);
    if (a >= TY_ENUM && a < TY_AGGREGATE && b >= TY_ENUM && b < TY_AGGREGATE)
        return compatible_enum(a, b);
    if (a >= TY_ENUM && b >= TY_ENUM) return 0;
    return scalar_base(a) == scalar_base(b);
}

/* C23 permits compatible tagged definitions in one translation unit.
 * Compare recursive pairs coinductively, retaining anonymous identity. */
int matching_a[128];
int matching_b[128];
long matching_depth;

long compatible_aggregate(long a, long b) {
    long x = a - TY_AGGREGATE;
    long y = b - TY_AGGREGATE;
    long local_pair = aggregate_unit[x] == aggregate_unit[y];
    if ((local_pair && !aggregate_name_len[x]) || aggregate_union[x] != aggregate_union[y] ||
        !same(aggregate_name[x], aggregate_name_len[x], aggregate_name[y], aggregate_name_len[y])) return 0;
    if (!aggregate_size[x] || !aggregate_size[y]) return !local_pair;
    if (aggregate_size[x] != aggregate_size[y] || aggregate_align[x] != aggregate_align[y]) return 0;
    long i = 0;
    while (i < matching_depth) {
        if (matching_a[i] == a && matching_b[i] == b) return 1;
        i = i + 1;
    }
    if (matching_depth == 128) fail_frontend(DIAG_RECURSIVE_TYPE_COMPARISON_CAPACITY_EXCEEDED);
    matching_a[matching_depth] = a;
    matching_b[matching_depth] = b;
    matching_depth = matching_depth + 1;
    long m = aggregate_first[x];
    long n = aggregate_first[y];
    long valid = 1;
    long count = 0;
    while (m) {
        if (!local_pair && aggregate_union[x]) {
            n = aggregate_first[y];
            while (n && !same(member_name[m], member_len[m], member_name[n], member_len[n]))
                n = member_next[n];
        }
        if (!n || !same(member_name[m], member_len[m], member_name[n], member_len[n]) ||
            member_array[m] != member_array[n] || member_bits[m] != member_bits[n] ||
            member_offset[m] != member_offset[n] || member_shift[m] != member_shift[n] ||
            member_align[m] != member_align[n] ||
            !compatible_type(member_type[m], member_type[n])) {
            valid = 0;
            break;
        }
        count = count + 1;
        m = member_next[m];
        n = member_next[n];
    }
    n = aggregate_first[y];
    while (n) {
        count = count - 1;
        n = member_next[n];
    }
    matching_depth = matching_depth - 1;
    return valid && !count;
}

long compatible_enum(long a, long b) {
    if ((enum_unit[a] == enum_unit[b] && !enum_name_len[a]) ||
        enum_underlying[a] != enum_underlying[b] || enum_fixed[a] != enum_fixed[b] ||
        !same(enum_name[a], enum_name_len[a], enum_name[b], enum_name_len[b])) return 0;
    if (!enum_defined[a] || !enum_defined[b]) return enum_unit[a] != enum_unit[b];
    long x = enum_first[a];
    long total = 0;
    while (x) {
        long y = enum_first[b];
        while (y && (!same(enumerator_name[x], enumerator_len[x], enumerator_name[y], enumerator_len[y]) ||
                     enumerator_value[x] != enumerator_value[y])) y = enumerator_next[y];
        if (!y) return 0;
        total = total + 1;
        x = enumerator_next[x];
    }
    x = enum_first[b];
    while (x) {
        total = total - 1;
        x = enumerator_next[x];
    }
    return !total;
}

long variable_array(long t) {
    return array_type(t) && bound[t - TY_ARRAY] && !array_bytes[t - TY_ARRAY];
}

/* Qualified types occupy a separate range so that each pointer level
 * retains its own qualifiers. Only the outer layer is lost on a load. */
int qual_base[16384];
int qual_bits[16384];
long qual_count;

long qualifiers(long t) {
    if (t >= TY_QUAL && t < TY_POINTER) return qual_bits[t - TY_QUAL];
    return 0;
}

long plain(long t) {
    if (qualifiers(t)) return qual_base[t - TY_QUAL];
    return t;
}

long array_of(long t, long n);

long element_type(long t) {
    while (array_type(t)) t = element[t - TY_ARRAY];
    return t;
}

long object_quals(long t) {
    t = element_type(t);
    long base = plain(t);
    if (aggregate(base)) return qualifiers(t) | member_quals[base - TY_AGGREGATE];
    return qualifiers(t);
}

long unqualified(long t) {
    if (array_type(t)) return array_of(unqualified(element[t - TY_ARRAY]), bound[t - TY_ARRAY]);
    return plain(t);
}

long qualify(long t, long q) {
    if (!q) return t;
    if (array_type(t)) return array_of(qualify(element[t - TY_ARRAY], q), bound[t - TY_ARRAY]);
    q = q | qualifiers(t);
    t = plain(t);
    if (function_type(t)) fail_frontend(DIAG_QUALIFIED_FUNCTION_TYPE);
    if ((q & 4) && (t < TY_POINTER || function_type(t - TY_POINTER)))
        fail_frontend(DIAG_RESTRICT_REQUIRES_AN_OBJECT_POINTER);
    if ((q & 8) && (t == TY_VOID || function_type(t)))
        fail_frontend(DIAG_INVALID_ATOMIC_TYPE);
    long i = qual_count;
    while (i && (qual_base[i] != t || qual_bits[i] != q)) i = i - 1;
    if (!i) {
        if (qual_count == 16383) fail_frontend(DIAG_QUALIFIED_TYPE_CAPACITY_EXCEEDED);
        qual_count = qual_count + 1;
        i = qual_count;
        qual_base[i] = t;
        qual_bits[i] = q;
    }
    return TY_QUAL + i;
}

long width(long type) {
    type = plain(type);
    if (array_type(type)) return array_bytes[type - TY_ARRAY];
    if (type == TY_EXT) return 16;
    if (type == TY_CFLOAT) return 8;
    if (type == TY_CDOUBLE) return 16;
    if (type == TY_CEXT) return 32;
    if (type == TY_DEC32) return 4;
    if (type == TY_DEC64) return 8;
    if (type == TY_DEC128) return 16;
    if (floating(type)) return type == TY_FLOAT ? 4 : 8;
    if (type == TY_VA) return 24;
    if (bitint(type)) {
        long n = (type - TY_BIT) >> 1;
        if (n <= 8) return 1;
        if (n <= 16) return 2;
        if (n <= 32) return 4;
        return 8;
    }
    if (type >= TY_POINTER) return 8;
    if (aggregate(type)) return aggregate_size[type - TY_AGGREGATE];
    if (function_type(type)) return 0;
    type = scalar_base(type);
    /* Four bits per scalar type, following the TY_ order in atom.h. */
    return (0x88842218108410ul >> (type * 4)) & 15;
}

/* A negative stride names the complete VLA type. Each negative bound
 * names the fixed frame slot holding that dimension's evaluated length. */
long stride(long t) {
    if (variable_array(t)) return -t;
    return width(t);
}

void scale_index(long reg, long size) {
    if (size >= 0) {
        scale(reg, size);
        return;
    }
    long t = -size;
    while (variable_array(t)) {
        long n = bound[t - TY_ARRAY];
        if (n > 0) scale(reg, n);
        else {
            insn(0xaf0f48); /* imul reg, [rbp + offset] */
            byte(0x85 + 8 * reg);
            bytes(n, 4);
        }
        t = element[t - TY_ARRAY];
    }
    scale(reg, width(t));
}

void runtime_size(long size) {
    immediate(1);
    scale_index(0, size);
}

void index_object(long size) {
    if (size < 0) {
        scale_index(0, size);
        size = 1;
    }
    indexed_address(size);
}

long precision(long t) {
    if (bitint(t)) return (t - TY_BIT) >> 1;
    return width(t) * 8;
}

long alignment(long type) {
    type = element_type(type);
    if (qualifiers(type) & 8) {
        long w = width(type);
        if (w == 2 || w == 4 || w == 8 || w == 16) return w;
    }
    type = plain(type);
    if (type == TY_VA) return 8;
    if (type == TY_CFLOAT) return 4;
    if (type == TY_CDOUBLE) return 8;
    if (type == TY_CEXT) return 16;
    if (aggregate(type)) return aggregate_align[type - TY_AGGREGATE];
    return width(type);
}

long unsigned_type(long type) {
    type = scalar_base(type);
    if (bitint(type)) return type & 1;
    return type < TY_BIT && ((0x2ea0 >> type) & 1);
}

long promote(long type) {
    if (!bitint(type) && width(type) < 4) return TY_INT;
    return scalar_base(type);
}

long integer_constant(void);

long integer_specifier(void) {
    return word("_BitInt") || word("signed") || word("unsigned") || word("char") ||
           word("short") || word("int") || word("long");
}

long qualifier(void) {
    if (word("_Atomic")) return peek_token() != '(';
    return word("const") || word("volatile") || word("restrict");
}

long read_qualifiers(void) {
    long q = 0;
    while (qualifier()) {
        if (word("_Atomic") && peek_token() == '(') break;
        if (word("const")) q = q | 1;
        else if (word("volatile")) q = q | 2;
        else if (word("restrict")) q = q | 4;
        else q = q | 8;
        next();
    }
    return q;
}

long integer_specifiers(long *q) {
    long sign = 0;
    long size = 0;
    long longs = 0;
    long has_int = 0;
    long bits = 0;
    while (integer_specifier() || qualifier()) {
        if (qualifier()) {
            *q = *q | read_qualifiers();
            continue;
        }
        if (keyword("_BitInt")) {
            if (bits) fail_frontend(DIAG_DUPLICATE_BITINT);
            expect('(');
            bits = integer_constant();
            expect(')');
            if (bits <= 0 || bits > 64) fail_frontend(DIAG_UNSUPPORTED_BITINT_WIDTH);
            continue;
        }
        if (word("signed") || word("unsigned")) {
            if (sign) fail_frontend(DIAG_DUPLICATE_INTEGER_SIGN);
            sign = 1 + word("unsigned");
        } else if (word("long")) {
            if (size || longs == 2) fail_frontend(DIAG_INVALID_INTEGER_RANK);
            longs = longs + 1;
        } else if (word("int")) {
            if (has_int) fail_frontend(DIAG_DUPLICATE_INT_SPECIFIER);
            has_int = 1;
        } else {
            if (size || longs) fail_frontend(DIAG_INVALID_INTEGER_RANK);
            if (word("char")) size = 1;
            else size = 2;
        }
        next();
    }
    if (longs == 1 && !bits && !size && !sign && !has_int && keyword("double")) return TY_EXT;
    if (bits) {
        if (size || longs || has_int || (bits == 1 && sign != 2)) fail_frontend(DIAG_INVALID_BITINT_TYPE);
        return TY_BIT + bits * 2 + (sign == 2);
    }
    if (size == 1) {
        if (has_int) fail_frontend(DIAG_CHAR_CANNOT_BE_COMBINED_WITH_INT);
        if (sign == 2) return TY_UCHAR;
        return TY_CHAR;
    }
    if (size == 2) {
        if (sign == 2) return TY_USHORT;
        return TY_SHORT;
    }
    if (longs == 2) {
        if (sign == 2) return TY_ULLONG;
        return TY_LLONG;
    }
    if (longs) {
        if (sign == 2) return TY_ULONG;
        return TY_LONG;
    }
    if (sign == 2) return TY_UINT;
    return TY_INT;
}

long alias_type(void) {
    if (token != ID) return 0;
    if (word("__atom_max_align")) return TY_AGGREGATE;
    if (word("__builtin_va_list")) return array_of(TY_VA_STATE, 1);
    long l = local(start, length);
    if (l) {
        if (l_array[l] == -1) return l_type[l];
        return 0;
    }
    long g = global(start, length);
    if (g && g_kind[g] == GLOBAL_TYPEDEF) return g_type[g];
    return 0;
}

long typename(void) {
    return qualifier() || word("_Atomic") || integer_specifier() || word("float") || word("double") || word("void") ||
           word("bool") || word("_Bool") || word("_Complex") || word("_Decimal32") ||
           word("_Decimal64") || word("_Decimal128") || word("typeof") || word("typeof_unqual") ||
           word("enum") || word("struct") || word("union") || alias_type();
}

void expression(long min);
void expression_list(void);
void descend(void);
void ascend(void);
void change_stack(long amount);
void relocation(long kind, long symbol, long site);
long enum_specifier(void);
long aggregate_specifier(long is_union);
void initializer(long t, long count, long at);
long static_assertion(void);

/* Union selection belongs to a particular constant object, not its type.
 * Roll back temporary selections with the data emitted for an expression. */
int union_at[16384];
short union_field[16384];
long union_count;

long discardable_store_end;

void mark_output(long *mark) {
    mark[0] = pc;
    mark[1] = dc;
    mark[2] = fix_count;
    mark[3] = branch_count;
    mark[4] = last_return_end;
    mark[5] = last_join;
    mark[6] = literal_count;
    mark[7] = union_count;
}

void discard_output(long *mark) {
    discardable_store_end = 0;
    while (pc > mark[0]) {
        pc = pc - 1;
        code[pc] = 0;
    }
    address_end = 0;
    pending_cc = pending_sib = frame_load = 0;
    constant_end = 0;
    dc = mark[1];
    fix_count = mark[2];
    branch_count = mark[3];
    last_return_end = mark[4];
    last_join = mark[5];
    literal_count = mark[6];
    union_count = mark[7];
}

long type(void);

long expression_type(void) {
    if (!array_size) return result;
    if (array_size < -1048576) return -array_size - 1048576;
    if (array_size < 0) return array_of(result - TY_POINTER, 0);
    long item = result - TY_POINTER;
    return array_of(item, array_size / width(item));
}

long type_specifier(void) {
    long t;
    long q = read_qualifiers();
    if (word("_Atomic") && peek_token() == '(') {
        next();
        expect('(');
        long inner = type();
        expect(')');
        if (array_type(inner) || qualifiers(inner) || (q & 8)) fail_frontend(DIAG_INVALID_ATOMIC_TYPE);
        t = qualify(inner, q | 8);
        q = read_qualifiers();
        if (q & 8) fail_frontend(DIAG_DUPLICATE_ATOMIC);
        return qualify(t, q);
    }
    if (keyword("_Complex")) {
        q = q | read_qualifiers();
        long real = TY_DOUBLE;
        if (keyword("float")) real = TY_FLOAT;
        else if (keyword("double")) real = TY_DOUBLE;
        else if (keyword("long")) {
            q = q | read_qualifiers();
            if (!keyword("double")) fail_frontend(DIAG_EXPECTED_DOUBLE_AFTER_LONG);
            real = TY_EXT;
        }
        q = q | read_qualifiers();
        if (keyword("_Complex")) fail_frontend(DIAG_DUPLICATE_COMPLEX);
        return qualify(complex_of(real), q | read_qualifiers());
    }
    if (keyword("_Decimal32")) t = TY_DEC32;
    else if (keyword("_Decimal64")) t = TY_DEC64;
    else if (keyword("_Decimal128")) t = TY_DEC128;
    else if (integer_specifier()) t = integer_specifiers(&q);
    else if (keyword("float")) t = TY_FLOAT;
    else if (keyword("double")) {
        q = q | read_qualifiers();
        t = keyword("long") ? TY_EXT : TY_DOUBLE;
    }
    else if (keyword("void")) t = TY_VOID;
    else if (keyword("enum")) t = enum_specifier();
    else if (keyword("struct")) t = aggregate_specifier(0);
    else if (keyword("union")) t = aggregate_specifier(1);
    else if (keyword("bool") || keyword("_Bool")) t = TY_BOOL;
    else if (word("typeof") || word("typeof_unqual")) {
        long strip = word("typeof_unqual");
        next();
        descend();
        expect('(');
        if (typename()) {
            t = type();
        } else {
            long mark[8];
            mark_output(mark);
            expression_list();
            if (lvalue > 2) fail_frontend(DIAG_TYPEOF_APPLIED_TO_BIT_FIELD);
            t = expression_type();
            array_size = 0;
            if (!variable_array(plain(t) % TY_POINTER)) discard_output(mark);
        }
        expect(')');
        ascend();
        if (strip) t = unqualified(t);
    } else {
        t = alias_type();
        if (!t) fail_frontend(DIAG_EXPECTED_A_SUPPORTED_TYPE);
        next();
    }
    if (floating(t)) {
        long had_complex = 0;
        for (;;) {
            q = q | read_qualifiers();
            if (!keyword("_Complex")) break;
            if (had_complex) fail_frontend(DIAG_DUPLICATE_COMPLEX);
            had_complex = 1;
            t = complex_of(t);
        }
    } else if (word("_Complex")) fail_frontend(DIAG_INVALID_COMPLEX_TYPE);
    return qualify(t, q | read_qualifiers());
}

void attribute_args(long close) {
    descend();
    while (!accept(close)) {
        if (accept('(')) attribute_args(')');
        else if (accept('[')) attribute_args(']');
        else if (accept('{')) attribute_args('}');
        else {
            if (!token || token == ')' || token == ']' || token == '}')
                fail_frontend(DIAG_UNBALANCED_ATTRIBUTE_ARGUMENTS);
            next();
        }
    }
    ascend();
}

long attributes(long statement_position) {
    long flags = 0;
    while (token == '[' && peek_token() == '[') {
        next();
        next();
        while (token != ']') {
            if (accept(',')) continue;
            long kind = attribute_kind();
            next();
            if (accept(':')) {
                expect(':');
                expect(ID);
                kind = 0;
            }
            if (accept('(')) {
                if (!kind) attribute_args(')');
                else {
                    if (!(kind & 12) || token != STR) fail_frontend(DIAG_INVALID_ATTRIBUTE_ARGUMENT);
                    while (token == STR) next();
                    expect(')');
                }
            }
            flags = flags | kind;
            if (!accept(',')) break;
        }
        expect(']');
        expect(']');
    }
    if (flags & 1) {
        if (!statement_position || !switch_type || !accept(';') ||
            (!word("case") && !word("default")))
            fail_frontend(DIAG_FALLTHROUGH_MUST_PRECEDE_A_CASE_OR_DEFAULT);
    }
    return flags;
}

void validate_type_attributes(long flags) {
    if (flags & 16) fail_frontend(DIAG_NORETURN_ATTRIBUTE_ONLY_APPLIES_TO_FUNCTIONS);
    if (flags & 1) fail_frontend(DIAG_FALLTHROUGH_MUST_PRECEDE_A_CASE_OR_DEFAULT);
    if (flags & (64 | 128)) fail_frontend(DIAG_FUNCTION_ATTRIBUTE_REQUIRES_A_FUNCTION_TYPE);
}

void validate_function_attributes(long flags) {
    if (flags & 1) fail_frontend(DIAG_FALLTHROUGH_MUST_PRECEDE_A_CASE_OR_DEFAULT);
}

void validate_object_attributes(long flags) {
    if (flags & 16) fail_frontend(DIAG_NORETURN_ATTRIBUTE_ONLY_APPLIES_TO_FUNCTIONS);
    if (flags & 8) fail_frontend(DIAG_NODISCARD_ATTRIBUTE_ONLY_APPLIES_TO_FUNCTIONS_OR_TYPES);
    if (flags & 1) fail_frontend(DIAG_FALLTHROUGH_MUST_PRECEDE_A_CASE_OR_DEFAULT);
    if (flags & (64 | 128)) fail_frontend(DIAG_FUNCTION_ATTRIBUTE_REQUIRES_A_FUNCTION_TYPE);
}

void validate_member_attributes(long flags) {
    if (flags & 16) fail_frontend(DIAG_NORETURN_ATTRIBUTE_ONLY_APPLIES_TO_FUNCTIONS);
    if (flags & 8) fail_frontend(DIAG_NODISCARD_ATTRIBUTE_ONLY_APPLIES_TO_FUNCTIONS_OR_TYPES);
    if (flags & 1) fail_frontend(DIAG_FALLTHROUGH_MUST_PRECEDE_A_CASE_OR_DEFAULT);
    if (flags & (64 | 128)) fail_frontend(DIAG_FUNCTION_ATTRIBUTE_REQUIRES_A_FUNCTION_TYPE);
}

void validate_statement_attributes(long flags) {
    if (flags & ~1) fail_frontend(DIAG_ATTRIBUTE_CANNOT_BE_APPLIED_TO_A_STATEMENT);
}

long type_is_nodiscard(long t) {
    t = plain(t);
    if (t > 0 && t < TY_FUNCTION && (type_attributes[t] & 8)) return 1;
    return 0;
}

long intern_signature(long result_type, int *params, long count, long variadic) {
    long i = 1;
    while (i <= signature_count) {
        if (signature_arity[i] == count && signature_variadic[i] == variadic &&
            signature_result[i] == result_type) {
            long j = 0;
            while (j < count && signature_args[signature_base[i] + j] == params[j])
                j = j + 1;
            if (j == count) return TY_FUNCTION + i;
        }
        i = i + 1;
    }
    if (signature_count >= 8191) fail_frontend(DIAG_FUNCTION_TYPE_CAPACITY_EXCEEDED);
    if (count > 262144 - signature_used) fail_frontend(DIAG_FUNCTION_PARAMETER_TYPE_CAPACITY_EXCEEDED);
    signature_base[i] = signature_used;
    signature_used = signature_used + count;
    signature_count = i;
    signature_result[i] = result_type;
    signature_arity[i] = count;
    signature_variadic[i] = variadic;
    long j = 0;
    while (j < count) {
        signature_args[signature_base[i] + j] = params[j];
        j = j + 1;
    }
    return TY_FUNCTION + i;
}

long array_of(long t, long n) {
    if (array_type(t) && !bound[t - TY_ARRAY]) fail_frontend(DIAG_INCOMPLETE_INNER_ARRAY);
    long size = width(t);
    if (aggregate(plain(t)) && flexible[plain(t) - TY_AGGREGATE]) fail_frontend(DIAG_ARRAY_OF_FLEXIBLE_STRUCTURES);
    if (!variable_array(t) && (!size || n > 2147483647 / size))
        fail_frontend(DIAG_INVALID_ARRAY_ELEMENT_TYPE_OR_SIZE);
    long i = arrays;
    while (i && (element[i] != t || bound[i] != n)) i = i - 1;
    if (!i) {
        if (arrays == 8191) fail_frontend(DIAG_ARRAY_TYPE_CAPACITY_EXCEEDED);
        arrays = arrays + 1;
        i = arrays;
        element[i] = t;
        bound[i] = n;
        array_bytes[i] = n < 0 ? 0 : n * size;
    }
    return TY_ARRAY + i;
}

/* Record operators from the identifier outwards, then apply them in reverse.
 * Nested parameter declarations share the stack but restore their own mark. */
int decl_ops[4096];
long top_op;
long parameter_mark[8];
long parameter_star;
void record_op(long op) {
    if (top_op == 4096) fail_frontend(DIAG_DECLARATOR_CAPACITY_EXCEEDED);
    decl_ops[top_op] = op;
    top_op = top_op + 1;
}

void parameter_list(long bind);
long array_bound(long dynamic);

/* In a parameter, (name) groups a declarator but (type) starts a prototype. */
long grouped_name(void) {
    if (peek_token() != ID) return 0;
    long saved[10];
    token_fields(saved, 0);
    token_fields(lookahead_fields, 1);
    long group = !typename();
    token_fields(saved, 1);
    return group;
}

/* Modes: abstract, named, parameter, file-scope non-typedef, local declaration,
 * block-scope abstract type. */
void declarator_ops(long mode, long mark) {
    descend();
    if (token == '[' && peek_token() == '[') fail_frontend(DIAG_ATTRIBUTE_CANNOT_BE_APPLIED_TO_TYPE);
    if (accept('*')) {
        pending_decl_flags = pending_decl_flags | attributes(0);
        long q = read_qualifiers();
        declarator_ops(mode, mark);
        record_op(-TY_POINTER - q);
        ascend();
        return;
    }
    long pos = start;
    long len = 0;
    if (token == '(' && (mode == -1 || mode == 1 || mode == 3 || mode == 4 || peek_token() == '*' ||
        peek_token() == '(' || peek_token() == '[' || (mode == 2 && grouped_name()))) {
        next();
        declarator_ops(mode, mark);
        expect(')');
        pos = declarator_name;
        len = declarator_length;
    } else if (mode && mode != 5 && token == ID) {
        len = length;
        next();
    } else if (mode == -1 || mode == 1 || mode == 3 || mode == 4) fail_frontend(DIAG_EXPECTED_A_DECLARATOR_NAME);
    pending_decl_flags = pending_decl_flags | attributes(0);
    while (token == '(' || (token == '[' && peek_token() != '[')) {
        if (accept('(')) {
            long tags = tag_count;
            long outside = tag_base;
            long locals = local_count;
            long bind = mode == 3 && top_op == mark;
            tag_base = tags + 1;
            long saved_frame = frame;
            long saved_scope = scope_start;
            long prototype_mark[8];
            long saved_star = parameter_star;
            parameter_star = 0;
            scope_start = locals;
            if (bind) {
                mark_output(parameter_mark);
                frame = 0;
                scope_start = 0;
            } else mark_output(prototype_mark);
            parameter_list(bind);
            if (!bind) {
                parameter_star = saved_star;
                discard_output(prototype_mark);
                frame = saved_frame;
                scope_start = saved_scope;
                tag_count = tags;
                tag_base = outside;
                local_count = locals;
            }
        } else if (mode == 2 && top_op == mark) {
            /* The outer parameter array adjusts to a pointer. Bracket
             * qualifiers apply to that pointer, not its element. */
            next();
            long minimum = keyword("static");
            long q = read_qualifiers();
            if (!minimum) minimum = keyword("static");
            if (minimum || !accept(']')) array_bound(minimum ? 1 : 2);
            record_op(-512 - q);
        } else {
            if (peek_token() == ']') {
                if (mode == 1 && top_op == mark) break;
                next();
                next();
                record_op(0);
                continue;
            }
            next();
            record_op(array_bound(mode == 2 ? 2 : mode >= 4));
        }
    }
    declarator_name = pos;
    declarator_length = len;
    ascend();
}

long declarator(long t, long mode) {
    long saved_pending = pending_decl_flags;
    pending_decl_flags = 0;
    long mark = top_op;
    declarator_ops(mode, mark);
    long collected = pending_decl_flags;
    pending_decl_flags = saved_pending;
    while (top_op > mark) {
        top_op = top_op - 1;
        long op = decl_ops[top_op];
        if (op <= -TY_POINTER) {
            if (t > 2147483647 + op) fail_frontend(DIAG_TOO_MANY_POINTER_LEVELS);
            t = qualify(t + TY_POINTER, -op - TY_POINTER);
        } else if (op <= -512) {
            if (!stride(t)) fail_frontend(DIAG_INVALID_ARRAY_ELEMENT_TYPE);
            t = qualify(t + TY_POINTER, -512 - op);
        } else if (op < 0) {
            if (array_type(t) || function_type(t)) fail_frontend(DIAG_INVALID_FUNCTION_RETURN_TYPE);
            long flags = -op - 1;
            top_op = top_op - (flags >> 1);
            t = intern_signature(plain(t), decl_ops + top_op, flags >> 1, flags & 1);
        } else t = array_of(t, op > SOURCE_CAPACITY ? SOURCE_CAPACITY - op : op);
    }
    last_declarator_flags = collected;
    return t;
}

long type(void) {
    return declarator(type_specifier(), active_function ? 5 : 0);
}

long type_alignment(void) {
    long mark[8];
    mark_output(mark);
    long align = alignment(type());
    discard_output(mark);
    return align;
}

long parameter_type(void) {
    long flags = attributes(0);
    long qual = 0;
    for (;;) {
        if (word("register")) next();
        else if (word("const") || word("volatile") || word("restrict") ||
                 (word("_Atomic") && peek_token() != '('))
            qual = qual | read_qualifiers();
        else break;
    }
    long t = type_specifier();
    for (;;) {
        if (word("register")) next();
        else if (word("const") || word("volatile") || word("restrict") ||
                 (word("_Atomic") && peek_token() != '('))
            qual = qual | read_qualifiers();
        else break;
    }
    if (qual) t = qualify(t, qual);
    t = declarator(t, 2);
    flags = flags | last_declarator_flags;
    long trailing = attributes(0);
    if (trailing) fail_frontend(DIAG_ATTRIBUTE_CANNOT_BE_APPLIED_TO_TYPE);
    validate_object_attributes(flags);
    last_parameter_flags = flags;
    if (array_type(t)) return element[t - TY_ARRAY] + TY_POINTER;
    if (function_type(t) || t == TY_VA) t = t + TY_POINTER;
    return t;
}

long integer_rank(long t) {
    if (bitint(t)) return precision(t) * 2;
    if (t == TY_LLONG || t == TY_ULLONG) return 130;
    if (t == TY_LONG || t == TY_ULONG) return 129;
    return 65;
}

long integer_type(long a, long b) {
    a = promote(a);
    b = promote(b);
    long rank_a = integer_rank(a);
    long rank_b = integer_rank(b);
    if (rank_a < rank_b) {
        long swap = a;
        a = b;
        b = swap;
    }
    if (!unsigned_type(a) && unsigned_type(b) && precision(a) <= precision(b)) {
        if (bitint(a)) return a | 1;
        if (a == TY_LLONG) return TY_ULLONG;
        if (a == TY_LONG) return TY_ULONG;
        return TY_UINT;
    }
    return a;
}

long narrow_bits(long t, long value) {
    long shift = 64 - precision(t);
    unsigned long high = (unsigned long)value << shift;
    if (unsigned_type(t)) return high >> shift;
    return (long)high >> shift;
}

void normalize_type(long t) {
    if (floating(t) || complex_type(t) || decimal_type(t)) return;
    if (bitint(t) && precision(t) != width(t) * 8) {
        long shift = 64 - precision(t);
        insn(0xe0c148);
        byte(shift);
        bytes(unsigned_type(t) ? 0xe8c148 : 0xf8c148, 3);
        byte(shift);
    } else normalize(width(t), unsigned_type(t));
}

void load_type(long t) {
    if (plain(t) == TY_EXT || complex_type(plain(t)) || decimal_type(plain(t))) return;
    load(width(t), unsigned_type(t) || t == TY_FLOAT);
    if (bitint(t)) normalize_type(t);
}

void extract_field(long m) {
    long right = 64 - member_bits[m];
    long left = right - member_shift[m];
    if (left) {
        insn(0xe0c148);
        byte(left);
    }
    if (right) {
        bytes(unsigned_type(plain(member_type[m])) ? 0xe8c148 : 0xf8c148, 3);
        byte(right);
    }
}

void read_field(long m) {
    load(width(member_type[m]), 1);
    extract_field(m);
}

/* RCX points to the allocation unit. Merge only changed bits and leave
 * the truncated assignment value in RAX. Preserve RDX for postfix ++. */
void write_field(long m) {
    long size = width(member_type[m]);
    long shift = member_shift[m];
    if (shift) {
        insn(0xe0c148);
        byte(shift);
    }
    insn(0xc78948);  /* rdi = shifted input */
    insn(0xc88948);
    load(size, 1);
    insn(0xc68948);  /* rsi = original unit */
    insn(0xf83148);
    insn(0xb849);
    bytes((~0ul >> (64 - member_bits[m])) << shift, 8);
    insn(0xc0214c);  /* and rax, r8 */
    insn(0xf03148);
    store(size);
    insn(0xf88948);
    extract_field(m);
}

long field_promotion(long m, long t) {
    if (m && !bitint(t) && member_bits[m] < 32) return TY_INT;
    return t;
}

long atomic_indirect(long t) {
    return aggregate(t) || complex_type(t) || decimal_type(t) || t == TY_EXT;
}

long atomic_target_type(long ptr);
void atomic_snapshot(long t);
long atomic_needs_runtime(long t);
void atomic_generic_load(long t);

void rvalue(void) {
    long atomic = qualifiers(result) & 8;
    result = plain(result);
    if (atomic && lvalue && (atomic_indirect(result) || result == TY_EXT)) {
        atomic_target_type(result + TY_POINTER);
        if (atomic_needs_runtime(result)) atomic_generic_load(result);
        else {
            load(width(result), 1);
            atomic_snapshot(result);
        }
        lvalue = 0;
    }
    if (result == TY_VA) {
        result = TY_VA + TY_POINTER;
        lvalue = 0;
    }
    if (function_type(result)) result = result + TY_POINTER;
    if (lvalue == 2 && !aggregate(result) && ((result != TY_EXT && !complex_type(result) && !decimal_type(result)) || constant_context)) {
        erase_code(const_address);
        fix_count = const_fix;
        immediate(const_value);
    } else if (lvalue > 2) {
        long m = lvalue - 2;
        read_field(m);
        result = field_promotion(m, result);
    } else if (lvalue && !aggregate(result)) {
        load_type(result);
    }
    lvalue = 0;
    array_size = 0;
}

void assignable(long to, long from) {
    if (to == TY_VA || !width(to) || !width(from) || aggregate(to) || aggregate(from))
        fail_frontend(DIAG_INVALID_SCALAR_CONVERSION);
}

/* Values travel through the expression stack as raw IEEE bits. */
long fp_prefix(long t) {
    return t == TY_FLOAT ? 0xf3 : 0xf2;
}

void fp_bits(long t, long out, long modrm) {
    byte(0x66);
    if (t == TY_DOUBLE) byte(0x48);
    byte(15);
    byte(out ? 0x7e : 0x6e);
    byte(modrm);
}

void fp_input(long from, long to, long reg, long src) {
    if (from >= TY_POINTER || from == TY_NULL || aggregate(from)) fail_frontend(DIAG_INVALID_FLOATING_OPERAND);
    if (floating(from)) {
        fp_bits(from, 0, 0xc0 + reg * 8 + src);
        if (from != to) {
            byte(fp_prefix(from));
            insn(0x5a0f);
            byte(0xc0 + reg * 9);
        }
    } else {
        long finish = 0;
        if (unsigned_type(from) && precision(from) == 64) {
            /* For the high half, halve with a sticky low bit before rounding. */
            bytes(0xc08548 + src * 0x90000, 3);
            long small = jump(0x890f);
            bytes(0xc28948 + src * 0x80000, 3);
            insn(0xead148);
            insn(0xc0920f41);
            insn(0xc20844);
            byte(fp_prefix(to));
            insn(0x2a0f48);
            byte(0xc2 + reg * 8);
            byte(fp_prefix(to));
            insn(0x580f);
            byte(0xc0 + reg * 9);
            finish = jump(0xe9);
            patch(small, pc);
        }
        byte(fp_prefix(to));
        insn(0x2a0f48);
        byte(0xc0 + reg * 8 + src);
        if (finish) patch(finish, pc);
    }
}

long reserve_frame(long t, long count);

/* Extended values travel by address. Spill each result before evaluating
 * another expression so calls and deep nesting never retain live ST slots. */
void ext_spill(void) {
    local_address(reserve_frame(TY_EXT, 0));
    insn(0x38db); /* fstp tbyte [rax] */
}

void ext_load(long t, long left) {
    if (t == TY_EXT) {
        bytes(left ? 0x29db : 0x28db, 2);
        return;
    }
    if (aggregate(t) || t >= TY_POINTER || t == TY_NULL || t == TY_VA || !width(t)) fail_frontend(DIAG_INVALID_FLOATING_OPERAND);
    byte(left ? 0x51 : 0x50);
    if (floating(t)) bytes(t == TY_FLOAT ? 0x2404d9 : 0x2404dd, 3);
    else {
        insn(0x242cdf); /* fild qword [rsp] */
        if (unsigned_type(t) && width(t) == 8) {
            insn(0x243c8348);
            byte(0);
            long positive = jump(0x890f);
            insn(0x2444c7);
            byte(4);
            insn(0x5f800000); /* 2^64 */
            insn(0x042444d8);
            patch(positive, pc);
        }
    }
    byte(0x5a);
}

long ext_cast(long from, long to, long n);

void fp_truth(long t) {
    if (constant_context && constant_end == pc) {
        long value = ext_cast(t, TY_BOOL, constant_value);
        erase_code(constant_start);
        immediate(value);
        return;
    }
    if (t == TY_EXT) {
        bytes(0x008b48, 3);
        return;
    }
    /* Shift out the sign so both zeros are false, including -0. */
    if (t == TY_DOUBLE) byte(0x48);
    insn(0xe0d1);
}

union RealBits { long bits; double d; float f; };

double fp_value(long type, long bits) {
    union RealBits u;
    u.bits = bits;
    if (type == TY_FLOAT) return u.f;
    if (type == TY_DOUBLE) return u.d;
    if (unsigned_type(type)) return (unsigned long)bits;
    return bits;
}

long fp_pack(long type, double value) {
    union RealBits u;
    u.bits = 0;
    if (type == TY_FLOAT) u.f = value;
    else u.d = value;
    return u.bits;
}

/* Constant facts are one word wide. Index zero is positive zero.
 * Use the target's own extended arithmetic in both bootstrap stages. */
union Extended {
    long double value;
    unsigned long words[2];
};
union Extended extended[16384];
long extended_count;

long ext_slot(void) {
    if (extended_count == 16383) fail_frontend(DIAG_EXTENDED_CONSTANT_CAPACITY_EXCEEDED);
    extended_count = extended_count + 1;
    return extended_count;
}

long ext_pack(long double value) {
    long i = ext_slot();
    extended[i].value = value;
    return i;
}

long double ext_value(long t, long n) {
    if (t >= TY_POINTER || t == TY_NULL) fail_frontend(DIAG_INVALID_FLOATING_OPERAND);
    if (t == TY_EXT) {
        if (n < 0 || n > extended_count) fail_frontend(DIAG_INVALID_EXTENDED_CONSTANT);
        return extended[n].value;
    }
    if (floating(t)) return fp_value(t, n);
    if (unsigned_type(t)) return (unsigned long)n;
    return n;
}

void ext_write(long at, long i) {
    put(data, at - data_base, extended[i].words[0], 8);
    put(data, at - data_base + 8, extended[i].words[1], 2);
}

long ext_cast(long from, long to, long n) {
    long double x = ext_value(from, n);
    if (to == TY_EXT) return ext_pack(x);
    union RealBits u;
    u.bits = 0;
    if (to == TY_DOUBLE) u.d = x;
    else if (to == TY_FLOAT) u.f = x;
    else if (to == TY_BOOL) return x != 0;
    else if (unsigned_type(to)) return narrow_bits(to, (unsigned long)x);
    else return narrow_bits(to, (long)x);
    return u.bits;
}

/* Complex constant facts store each component at its target precision. */
long double complex_re[8192];
long double complex_im[8192];
long complex_count;

long complex_pack(long t, long double re, long double im) {
    if (complex_count == 8191) fail_frontend(DIAG_COMPLEX_CONSTANT_CAPACITY_EXCEEDED);
    complex_count = complex_count + 1;
    long i = complex_count;
    t = plain(t);
    if (t == TY_CFLOAT) {
        float r = (float)re;
        float m = (float)im;
        complex_re[i] = r;
        complex_im[i] = m;
    } else if (t == TY_CDOUBLE) {
        double r = (double)re;
        double m = (double)im;
        complex_re[i] = r;
        complex_im[i] = m;
    } else {
        complex_re[i] = re;
        complex_im[i] = im;
    }
    return i;
}

long double complex_real(long t, long i) {
    if (i < 1 || i > complex_count) fail_frontend(DIAG_INVALID_COMPLEX_CONSTANT);
    if (t == TY_CFLOAT) return (float)complex_re[i];
    if (t == TY_CDOUBLE) return (double)complex_re[i];
    return complex_re[i];
}

long double complex_imag(long t, long i) {
    if (i < 1 || i > complex_count) fail_frontend(DIAG_INVALID_COMPLEX_CONSTANT);
    if (t == TY_CFLOAT) return (float)complex_im[i];
    if (t == TY_CDOUBLE) return (double)complex_im[i];
    return complex_im[i];
}

long complex_truth_const(long t, long i) {
    if (complex_real(t, i) != 0) return 1;
    if (complex_imag(t, i) != 0) return 1;
    return 0;
}

void complex_validate_operand(long t) {
    t = plain(t);
    if (!width(t) || aggregate(t) || t >= TY_POINTER || t == TY_NULL || t == TY_VA)
        fail_frontend(DIAG_INVALID_COMPLEX_OPERAND);
}

long complex_common_part(long a, long b) {
    long x = complex_type(a) ? complex_part(a) : floating(a) ? a : 0;
    long y = complex_type(b) ? complex_part(b) : floating(b) ? b : 0;
    if (x == TY_EXT || y == TY_EXT) return TY_EXT;
    if (x == TY_DOUBLE || y == TY_DOUBLE) return TY_DOUBLE;
    return TY_FLOAT;
}

long double complex_operand_real(long t, long n) {
    if (complex_type(t)) return complex_real(t, n);
    return ext_value(t, n);
}

long double complex_operand_imag(long t, long n) {
    if (complex_type(t)) return complex_imag(t, n);
    return 0.0L;
}

long complex_cast_const(long from, long to, long n) {
    from = plain(from);
    to = plain(to);
    if (complex_type(to)) {
        if (complex_type(from))
            return complex_pack(to, complex_real(from, n), complex_imag(from, n));
        return complex_pack(to, ext_value(from, n), 0.0L);
    }
    if (complex_type(from)) {
        if (to == TY_BOOL) return complex_truth_const(from, n);
        return ext_cast(TY_EXT, to, ext_pack(complex_real(from, n)));
    }
    fail_frontend(DIAG_INVALID_COMPLEX_CONVERSION);
    return 0;
}

int fold_isnan_f(float x) { union { float f; unsigned int u; } v; v.f = x; return (v.u & 0x7fffffffU) > 0x7f800000U; }
int fold_isinf_f(float x) { union { float f; unsigned int u; } v; v.f = x; return (v.u & 0x7fffffffU) == 0x7f800000U; }
int fold_isfinite_f(float x) { union { float f; unsigned int u; } v; v.f = x; return (v.u & 0x7fffffffU) < 0x7f800000U; }
float fold_inf_f(void) { union { float f; unsigned int u; } v; v.u = 0x7f800000U; return v.f; }
float fold_copysign_f(float m, float s) { union { float f; unsigned int u; } a; union { float f; unsigned int u; } b; a.f = m; b.f = s; a.u = (a.u & 0x7fffffffU) | (b.u & 0x80000000U); return a.f; }
float fold_abs_f(float x) { union { float f; unsigned int u; } v; v.f = x; v.u = v.u & 0x7fffffffU; return v.f; }
float fold_mono_f(float x) { if (fold_isinf_f(x)) return fold_copysign_f(1.0F, x); return fold_copysign_f(0.0F, x); }
float fold_pow2_f(int k) { union { float f; unsigned int u; } v; v.u = ((unsigned int)(k + 127)) << 23; return v.f; }
int fold_ilogb_f(float x) { union { float f; unsigned int u; } v; v.f = x; int e = (int)((v.u >> 23) & 255U); if (!e) return -126; e = e - 127; if (e > 126) e = 126; return e; }
int fold_isnan_d(double x) { union { double f; unsigned long u; } v; v.f = x; return (v.u & 0x7fffffffffffffffUL) > 0x7ff0000000000000UL; }
int fold_isinf_d(double x) { union { double f; unsigned long u; } v; v.f = x; return (v.u & 0x7fffffffffffffffUL) == 0x7ff0000000000000UL; }
int fold_isfinite_d(double x) { union { double f; unsigned long u; } v; v.f = x; return (v.u & 0x7fffffffffffffffUL) < 0x7ff0000000000000UL; }
double fold_inf_d(void) { union { double f; unsigned long u; } v; v.u = 0x7ff0000000000000UL; return v.f; }
double fold_copysign_d(double m, double s) { union { double f; unsigned long u; } a; union { double f; unsigned long u; } b; a.f = m; b.f = s; a.u = (a.u & 0x7fffffffffffffffUL) | (b.u & 0x8000000000000000UL); return a.f; }
double fold_abs_d(double x) { union { double f; unsigned long u; } v; v.f = x; v.u = v.u & 0x7fffffffffffffffUL; return v.f; }
double fold_mono_d(double x) { if (fold_isinf_d(x)) return fold_copysign_d(1.0, x); return fold_copysign_d(0.0, x); }
double fold_pow2_d(int k) { union { double f; unsigned long u; } v; v.u = ((unsigned long)(k + 1023)) << 52; return v.f; }
int fold_ilogb_d(double x) { union { double f; unsigned long u; } v; v.f = x; int e = (int)((v.u >> 52) & 2047UL); if (!e) return -1022; e = e - 1023; if (e > 1022) e = 1022; return e; }
int fold_isnan_l(long double x) { union { long double f; unsigned long w[2]; } v; v.f = x; return (v.w[1] & 0x7fffUL) == 0x7fffUL && v.w[0] != 0x8000000000000000UL; }
int fold_isinf_l(long double x) { union { long double f; unsigned long w[2]; } v; v.f = x; return (v.w[1] & 0x7fffUL) == 0x7fffUL && v.w[0] == 0x8000000000000000UL; }
int fold_isfinite_l(long double x) { union { long double f; unsigned long w[2]; } v; v.f = x; return (v.w[1] & 0x7fffUL) != 0x7fffUL; }
long double fold_inf_l(void) { union { long double f; unsigned long w[2]; } v; v.w[0] = 0x8000000000000000UL; v.w[1] = 0x7fffUL; return v.f; }
long double fold_copysign_l(long double m, long double s) { union { long double f; unsigned long w[2]; } a; union { long double f; unsigned long w[2]; } b; a.f = m; b.f = s; a.w[1] = (a.w[1] & 0x7fffUL) | (b.w[1] & 0x8000UL); return a.f; }
long double fold_abs_l(long double x) { union { long double f; unsigned long w[2]; } v; v.f = x; v.w[1] = v.w[1] & 0x7fffUL; return v.f; }
long double fold_mono_l(long double x) { if (fold_isinf_l(x)) return fold_copysign_l(1.0L, x); return fold_copysign_l(0.0L, x); }
long double fold_pow2_l(int k) { union { long double f; unsigned long w[2]; } v; v.w[0] = 0x8000000000000000UL; v.w[1] = (unsigned long)(k + 16383); return v.f; }
int fold_ilogb_l(long double x) { union { long double f; unsigned long w[2]; } v; v.f = x; int e = (int)(v.w[1] & 0x7fffUL); if (!e) return -16382; e = e - 16383; if (e > 16382) e = 16382; return e; }
void fold_mul_f(float ar, float ai, float br, float bi, float *pr, float *pi) {
    float ac = ar * br, bd = ai * bi, ad = ar * bi, bc = ai * br;
    float x = ac - bd, y = ad + bc;
    int recalc = 0;
    if (fold_isnan_f(x) && fold_isnan_f(y)) {
        if (fold_isinf_f(ar) || fold_isinf_f(ai)) {
            ar = fold_mono_f(ar); ai = fold_mono_f(ai);
            if (fold_isnan_f(br)) br = fold_copysign_f(0.0F, br);
            if (fold_isnan_f(bi)) bi = fold_copysign_f(0.0F, bi);
            recalc = 1;
        }
        if (fold_isinf_f(br) || fold_isinf_f(bi)) {
            br = fold_mono_f(br); bi = fold_mono_f(bi);
            if (fold_isnan_f(ar)) ar = fold_copysign_f(0.0F, ar);
            if (fold_isnan_f(ai)) ai = fold_copysign_f(0.0F, ai);
            recalc = 1;
        }
        if (!recalc && (fold_isinf_f(ac) || fold_isinf_f(bd) || fold_isinf_f(ad) || fold_isinf_f(bc))) {
            if (fold_isnan_f(ar)) ar = fold_copysign_f(0.0F, ar);
            if (fold_isnan_f(ai)) ai = fold_copysign_f(0.0F, ai);
            if (fold_isnan_f(br)) br = fold_copysign_f(0.0F, br);
            if (fold_isnan_f(bi)) bi = fold_copysign_f(0.0F, bi);
            recalc = 1;
        }
        if (recalc) {
            float infv = fold_inf_f();
            x = infv * (ar * br - ai * bi);
            y = infv * (ar * bi + ai * br);
        }
    }
    *pr = x; *pi = y;
}
void fold_mul_d(double ar, double ai, double br, double bi, double *pr, double *pi) {
    double ac = ar * br, bd = ai * bi, ad = ar * bi, bc = ai * br;
    double x = ac - bd, y = ad + bc;
    int recalc = 0;
    if (fold_isnan_d(x) && fold_isnan_d(y)) {
        if (fold_isinf_d(ar) || fold_isinf_d(ai)) {
            ar = fold_mono_d(ar); ai = fold_mono_d(ai);
            if (fold_isnan_d(br)) br = fold_copysign_d(0.0, br);
            if (fold_isnan_d(bi)) bi = fold_copysign_d(0.0, bi);
            recalc = 1;
        }
        if (fold_isinf_d(br) || fold_isinf_d(bi)) {
            br = fold_mono_d(br); bi = fold_mono_d(bi);
            if (fold_isnan_d(ar)) ar = fold_copysign_d(0.0, ar);
            if (fold_isnan_d(ai)) ai = fold_copysign_d(0.0, ai);
            recalc = 1;
        }
        if (!recalc && (fold_isinf_d(ac) || fold_isinf_d(bd) || fold_isinf_d(ad) || fold_isinf_d(bc))) {
            if (fold_isnan_d(ar)) ar = fold_copysign_d(0.0, ar);
            if (fold_isnan_d(ai)) ai = fold_copysign_d(0.0, ai);
            if (fold_isnan_d(br)) br = fold_copysign_d(0.0, br);
            if (fold_isnan_d(bi)) bi = fold_copysign_d(0.0, bi);
            recalc = 1;
        }
        if (recalc) {
            double infv = fold_inf_d();
            x = infv * (ar * br - ai * bi);
            y = infv * (ar * bi + ai * br);
        }
    }
    *pr = x; *pi = y;
}
void fold_mul_l(long double ar, long double ai, long double br, long double bi, long double *pr, long double *pi) {
    long double ac = ar * br, bd = ai * bi, ad = ar * bi, bc = ai * br;
    long double x = ac - bd, y = ad + bc;
    int recalc = 0;
    if (fold_isnan_l(x) && fold_isnan_l(y)) {
        if (fold_isinf_l(ar) || fold_isinf_l(ai)) {
            ar = fold_mono_l(ar); ai = fold_mono_l(ai);
            if (fold_isnan_l(br)) br = fold_copysign_l(0.0L, br);
            if (fold_isnan_l(bi)) bi = fold_copysign_l(0.0L, bi);
            recalc = 1;
        }
        if (fold_isinf_l(br) || fold_isinf_l(bi)) {
            br = fold_mono_l(br); bi = fold_mono_l(bi);
            if (fold_isnan_l(ar)) ar = fold_copysign_l(0.0L, ar);
            if (fold_isnan_l(ai)) ai = fold_copysign_l(0.0L, ai);
            recalc = 1;
        }
        if (!recalc && (fold_isinf_l(ac) || fold_isinf_l(bd) || fold_isinf_l(ad) || fold_isinf_l(bc))) {
            if (fold_isnan_l(ar)) ar = fold_copysign_l(0.0L, ar);
            if (fold_isnan_l(ai)) ai = fold_copysign_l(0.0L, ai);
            if (fold_isnan_l(br)) br = fold_copysign_l(0.0L, br);
            if (fold_isnan_l(bi)) bi = fold_copysign_l(0.0L, bi);
            recalc = 1;
        }
        if (recalc) {
            long double infv = fold_inf_l();
            x = infv * (ar * br - ai * bi);
            y = infv * (ar * bi + ai * br);
        }
    }
    *pr = x; *pi = y;
}
void fold_div_f(float ar, float ai, float br, float bi, float *pr, float *pi) {
    double da = ar, db = ai, dcc = br, dd = bi;
    double den = (dcc * dcc) + (dd * dd);
    float qr = (float)(((da * dcc) + (db * dd)) / den);
    float qi = (float)(((db * dcc) - (da * dd)) / den);
    if (fold_isnan_f(qr) && fold_isnan_f(qi)) {
        if (br == 0.0F && bi == 0.0F && (!fold_isnan_f(ar) || !fold_isnan_f(ai))) {
            float sb = fold_copysign_f(fold_inf_f(), br);
            qr = sb * ar; qi = sb * ai;
        } else if ((fold_isinf_f(ar) || fold_isinf_f(ai)) && fold_isfinite_f(br) && fold_isfinite_f(bi)) {
            float ma = fold_mono_f(ar), mb = fold_mono_f(ai), infv = fold_inf_f();
            qr = infv * (ma * br + mb * bi);
            qi = infv * (mb * br - ma * bi);
        } else if ((fold_isinf_f(br) || fold_isinf_f(bi)) && fold_isfinite_f(ar) && fold_isfinite_f(ai)) {
            float cb = fold_mono_f(br), db2 = fold_mono_f(bi);
            qr = 0.0F * (ar * cb + ai * db2);
            qi = 0.0F * (ai * cb - ar * db2);
        }
    }
    *pr = qr; *pi = qi;
}
void fold_div_d(double ar, double ai, double br, double bi, double *pr, double *pi) {
    double den, ratio, qr, qi;
    double rb = 0x1.fffffffffffffp1022;
    double rmin = 0x1p-1022;
    double rmin2 = 0x1p-52;
    double rmins = 0x1p52;
    double rmax2 = 0x1.fffffffffffffp970;
    int swap = fold_abs_d(br) < fold_abs_d(bi);
    double lead = swap ? bi : br;
    if (fold_abs_d(lead) >= rb) {
        ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2;
        lead = swap ? bi : br;
    }
    double magnitude = fold_abs_d(lead);
    if (magnitude < rmin2 ||
        ((fold_abs_d(ar) < rmin && fold_abs_d(ai) < rmax2 && magnitude < rmax2) ||
         (fold_abs_d(ai) < rmin && fold_abs_d(ar) < rmax2 && magnitude < rmax2))) {
        ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins;
        lead = swap ? bi : br;
    }
    double side = swap ? br : bi;
    ratio = side / lead;
    den = (side * ratio) + lead;
    double x = swap ? ar : ai;
    double y = swap ? ai : ar;
    double xr, yi;
    if (fold_abs_d(ratio) > rmin) {
        xr = x * ratio;
        qr = (xr + y) / den;
        yi = y * ratio;
    } else {
        xr = side * (x / lead);
        qr = (swap ? xr + y : y + xr) / den;
        yi = side * (y / lead);
    }
    qi = (swap ? yi - x : x - yi) / den;
    if (fold_isnan_d(qr) && fold_isnan_d(qi)) {
        if (br == 0.0 && bi == 0.0 && (!fold_isnan_d(ar) || !fold_isnan_d(ai))) {
            double sb = fold_copysign_d(fold_inf_d(), br);
            qr = sb * ar; qi = sb * ai;
        } else if ((fold_isinf_d(ar) || fold_isinf_d(ai)) && fold_isfinite_d(br) && fold_isfinite_d(bi)) {
            double ma = fold_mono_d(ar), mb = fold_mono_d(ai), infv = fold_inf_d();
            qr = infv * (ma * br + mb * bi);
            qi = infv * (mb * br - ma * bi);
        } else if ((fold_isinf_d(br) || fold_isinf_d(bi)) && fold_isfinite_d(ar) && fold_isfinite_d(ai)) {
            double cb = fold_mono_d(br), db2 = fold_mono_d(bi);
            qr = 0.0 * (ar * cb + ai * db2);
            qi = 0.0 * (ai * cb - ar * db2);
        }
    }
    *pr = qr; *pi = qi;
}
void fold_div_l(long double ar, long double ai, long double br, long double bi, long double *pr, long double *pi) {
    long double den, ratio, qr, qi;
    long double rb = 0x1.fffffffffffffffep16382L;
    long double rmin = 0x1p-16382L;
    long double rmin2 = 0x1p-63L;
    long double rmins = 0x1p63L;
    long double rmax2 = 0x1.fffffffffffffffep16319L;
    int swap = fold_abs_l(br) < fold_abs_l(bi);
    long double lead = swap ? bi : br;
    if (fold_abs_l(lead) >= rb) {
        ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2;
        lead = swap ? bi : br;
    }
    long double magnitude = fold_abs_l(lead);
    if (magnitude < rmin2 ||
        ((fold_abs_l(ar) < rmin && fold_abs_l(ai) < rmax2 && magnitude < rmax2) ||
         (fold_abs_l(ai) < rmin && fold_abs_l(ar) < rmax2 && magnitude < rmax2))) {
        ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins;
        lead = swap ? bi : br;
    }
    long double side = swap ? br : bi;
    ratio = side / lead;
    den = (side * ratio) + lead;
    long double x = swap ? ar : ai;
    long double y = swap ? ai : ar;
    long double xr, yi;
    if (fold_abs_l(ratio) > rmin) {
        xr = x * ratio;
        qr = (xr + y) / den;
        yi = y * ratio;
    } else {
        xr = side * (x / lead);
        qr = (swap ? xr + y : y + xr) / den;
        yi = side * (y / lead);
    }
    qi = (swap ? yi - x : x - yi) / den;
    if (fold_isnan_l(qr) && fold_isnan_l(qi)) {
        if (br == 0.0L && bi == 0.0L && (!fold_isnan_l(ar) || !fold_isnan_l(ai))) {
            long double sb = fold_copysign_l(fold_inf_l(), br);
            qr = sb * ar; qi = sb * ai;
        } else if ((fold_isinf_l(ar) || fold_isinf_l(ai)) && fold_isfinite_l(br) && fold_isfinite_l(bi)) {
            long double ma = fold_mono_l(ar), mb = fold_mono_l(ai), infv = fold_inf_l();
            qr = infv * (ma * br + mb * bi);
            qi = infv * (mb * br - ma * bi);
        } else if ((fold_isinf_l(br) || fold_isinf_l(bi)) && fold_isfinite_l(ar) && fold_isfinite_l(ai)) {
            long double cb = fold_mono_l(br), db2 = fold_mono_l(bi);
            qr = 0.0L * (ar * cb + ai * db2);
            qi = 0.0L * (ai * cb - ar * db2);
        }
    }
    *pr = qr; *pi = qi;
}
long complex_fold_binary(long op, long at, long av, long bt, long bv, long *out_type) {
    complex_validate_operand(at);
    complex_validate_operand(bt);
    if (op != '+' && op != '-' && op != '*' && op != '/' && op != EQ && op != NE)
        fail_frontend(DIAG_INVALID_COMPLEX_OPERATOR);
    long t = complex_common_part(at, bt);
    long c = complex_of(t);
    if (op == EQ || op == NE) *out_type = TY_INT;
    else *out_type = c;
    long double ar0 = complex_operand_real(at, av);
    long double ai0 = complex_operand_imag(at, av);
    long double br0 = complex_operand_real(bt, bv);
    long double bi0 = complex_operand_imag(bt, bv);
    if (t == TY_FLOAT) {
        float ar = (float)ar0;
        float ai = (float)ai0;
        float br = (float)br0;
        float bi = (float)bi0;
        if (op == EQ) return ar == br && ai == bi;
        if (op == NE) return ar != br || ai != bi;
        if (op == '+') return complex_pack(c, ar + br, ai + bi);
        if (op == '-') return complex_pack(c, ar - br, ai - bi);
        float rr, ri;
        if (op == '*') fold_mul_f(ar, ai, br, bi, &rr, &ri);
        else fold_div_f(ar, ai, br, bi, &rr, &ri);
        return complex_pack(c, rr, ri);
    }
    if (t == TY_DOUBLE) {
        double ar = (double)ar0;
        double ai = (double)ai0;
        double br = (double)br0;
        double bi = (double)bi0;
        if (op == EQ) return ar == br && ai == bi;
        if (op == NE) return ar != br || ai != bi;
        if (op == '+') return complex_pack(c, ar + br, ai + bi);
        if (op == '-') return complex_pack(c, ar - br, ai - bi);
        double rr, ri;
        if (op == '*') fold_mul_d(ar, ai, br, bi, &rr, &ri);
        else fold_div_d(ar, ai, br, bi, &rr, &ri);
        return complex_pack(c, rr, ri);
    }
    if (op == EQ) return ar0 == br0 && ai0 == bi0;
    if (op == NE) return ar0 != br0 || ai0 != bi0;
    if (op == '+') return complex_pack(c, ar0 + br0, ai0 + bi0);
    if (op == '-') return complex_pack(c, ar0 - br0, ai0 - bi0);
    long double rr, ri;
    if (op == '*') fold_mul_l(ar0, ai0, br0, bi0, &rr, &ri);
    else fold_div_l(ar0, ai0, br0, bi0, &rr, &ri);
    return complex_pack(c, rr, ri);
}

void complex_write(long at, long t, long i) {
    long n = width(t);
    long k = 0;
    while (k < n) {
        data[at - data_base + k] = 0;
        k = k + 1;
    }
    long c = complex_part(t);
    long double re = complex_real(t, i);
    long double im = complex_imag(t, i);
    if (c == TY_FLOAT) {
        union RealBits a, b;
        a.bits = 0;
        b.bits = 0;
        a.f = (float)re;
        b.f = (float)im;
        put(data, at - data_base, a.bits, 4);
        put(data, at - data_base + 4, b.bits, 4);
    } else if (c == TY_DOUBLE) {
        union RealBits a, b;
        a.bits = 0;
        b.bits = 0;
        a.d = (double)re;
        b.d = (double)im;
        put(data, at - data_base, a.bits, 8);
        put(data, at - data_base + 8, b.bits, 8);
    } else {
        union Extended a, b;
        a.value = re;
        b.value = im;
        put(data, at - data_base, a.words[0], 8);
        put(data, at - data_base + 8, a.words[1], 2);
        put(data, at - data_base + 16, b.words[0], 8);
        put(data, at - data_base + 24, b.words[1], 2);
    }
}

unsigned long decimal_const_hi[4096];
unsigned long decimal_const_lo[4096];
long decimal_const_count;

long decimal_const_store(unsigned long hi, unsigned long lo) {
    if (decimal_const_count >= 4095) fail_frontend(DIAG_DECIMAL_CONSTANT_CAPACITY_EXCEEDED);
    decimal_const_count = decimal_const_count + 1;
    decimal_const_hi[decimal_const_count] = hi;
    decimal_const_lo[decimal_const_count] = lo;
    return decimal_const_count;
}

void decimal_const_load(long t, long idx, unsigned long *hi, unsigned long *lo) {
    (void)t;
    if (idx < 1 || idx > decimal_const_count) fail_frontend(DIAG_INVALID_DECIMAL_CONSTANT);
    *hi = decimal_const_hi[idx];
    *lo = decimal_const_lo[idx];
}

void decimal_write(long at, long t, long idx) {
    unsigned long hi;
    unsigned long lo;
    decimal_const_load(t, idx, &hi, &lo);
    long n = width(t);
    long i = 0;
    while (i < n) {
        data[at - data_base + i] = 0;
        i = i + 1;
    }
    if (t == TY_DEC32) put(data, at - data_base, lo, 4);
    else if (t == TY_DEC64) put(data, at - data_base, lo, 8);
    else {
        put(data, at - data_base, lo, 8);
        put(data, at - data_base + 8, hi, 8);
    }
}

/* For unsigned results above INT64_MAX, remove 2^63 before truncation
 * and restore the high bit afterwards. */
void ext_truncate(long t) {
    long wide = unsigned_type(t) && width(t) == 8;
    if (wide) {
        byte(0x68);
        insn(0x5f000000);
        insn(0x2404d9);
        byte(0x5a);
        insn(0xe9db); /* fucomi st, st(1) */
        insn(0xc2960f); /* setbe dl */
        long small = jump(0x870f);
        insn(0xe9de);
        long done = jump(0xe9);
        patch(small, pc);
        insn(0xd8dd);
        patch(done, pc);
    }
    /* Baseline AMD64 lacks SSE3 FISTTP. Temporarily select truncation. */
    byte(0x50);
    insn(0x243cd9);     /* fnstcw [rsp] */
    insn(0x2404b70f);
    insn(0x0ccc80);     /* or ah, 12 */
    insn(0x02244489);
    insn(0x02246cd9);   /* fldcw [rsp+2] */
    insn(0x08247cdf);   /* fistp qword [rsp+8] */
    insn(0x242cd9);     /* fldcw [rsp] */
    byte(0x58);
    if (wide) {
        insn(0x3fe2c148);
        insn(0x24140948);
    }
}

void fp_convert(long from, long to) {
    if (from == to) return;
    if (from >= TY_POINTER || to >= TY_POINTER || from == TY_NULL || to == TY_NULL)
        fail_frontend(DIAG_INVALID_FLOATING_CONVERSION);
    if (constant_context && constant_end == pc && !floating(to)) {
        long value = ext_cast(from, to, constant_value);
        erase_code(constant_start);
        immediate(value);
        return;
    }
    if (to == TY_EXT || from == TY_EXT) {
        if (constant_context && constant_end == pc) {
            long value = ext_cast(from, to, constant_value);
            erase_code(constant_start);
            immediate(value);
            return;
        }
        if (constant_context) fail_frontend(DIAG_UNSUPPORTED_LONG_DOUBLE_CONSTANT_CONVERSION);
        if (to == TY_BOOL) {
            fp_truth(from);
            boolean_value();
            return;
        }
        ext_load(from, 0);
        if (to == TY_EXT) ext_spill();
        else {
            byte(0x50);
            if (to == TY_FLOAT) insn(0x241cd9);
            else if (to == TY_DOUBLE) insn(0x241cdd);
            else ext_truncate(to);
            byte(0x58);
            if (to == TY_FLOAT) insn(0xc089);
            normalize_type(to);
        }
        return;
    }
    if (constant_context && constant_end == pc && floating(to)) {
        long value = fp_pack(to, fp_value(from, constant_value));
        erase_code(constant_start);
        immediate(value);
    } else if (floating(to)) {
        fp_input(from, to, 0, 0);
        fp_bits(to, 1, 0xc0);
    } else if (to == TY_BOOL) {
        fp_truth(from);
        boolean_value();
    } else {
        fp_bits(from, 0, 0xc0);
        byte(fp_prefix(from));
        insn(0xc02c0f48);
        if (unsigned_type(to) && precision(to) == 64) {
            insn(0xc08548);
            long small = jump(0x890f);
            immediate(from == TY_FLOAT ? 0x5f000000 : 0x43e0000000000000);
            fp_bits(from, 0, 0xc8);
            byte(fp_prefix(from));
            insn(0xc15c0f);
            byte(fp_prefix(from));
            insn(0xc02c0f48);
            insn(0xf8ba0f48);
            byte(63);
            patch(small, pc);
        }
        normalize_type(to);
    }
}

void fp_compare(long op) {
    if (op == EQ || op == NE) {
        /* Unordered compares set both ZF and PF. */
        bytes(op == EQ ? 0xc0940f : 0xc0950f, 3);
        bytes(op == EQ ? 0xc19b0f : 0xc19a0f, 3);
        bytes(op == EQ ? 0xc820 : 0xc808, 2);
        insn(0xc0b60f);
    } else if (op == '<' || op == '>') condition(0x97);
    else if (op == LE || op == GE) condition(0x93);
    else fail_frontend(DIAG_INVALID_FLOATING_OPERATOR);
    result = TY_INT;
}

void fp_binary(long op, long lhs, long rhs) {
    if (lhs == TY_EXT || rhs == TY_EXT) {
        ext_load(lhs, 1);
        ext_load(rhs, 0);
        if (op == '+' || op == '-' || op == '*' || op == '/') {
            if (op == '+') insn(0xc1de);
            if (op == '-') insn(0xe9de);
            if (op == '*') insn(0xc9de);
            if (op == '/') insn(0xf9de);
            ext_spill();
            result = TY_EXT;
        } else {
            if (op != '<' && op != LE) insn(0xc9d9);
            insn(0xd8dde9df); /* fucomip, fstp */
            fp_compare(op);
        }
        return;
    }
    long t = lhs == TY_DOUBLE || rhs == TY_DOUBLE ? TY_DOUBLE : TY_FLOAT;
    fp_input(lhs, t, 0, 1);
    fp_input(rhs, t, 1, 0);
    if (op == '+' || op == '-' || op == '*' || op == '/') {
        byte(fp_prefix(t));
        byte(15);
        if (op == '+') byte(0x58);
        if (op == '-') byte(0x5c);
        if (op == '*') byte(0x59);
        if (op == '/') byte(0x5e);
        byte(0xc1);
        fp_bits(t, 1, 0xc0);
        result = t;
        return;
    }
    if (t == TY_DOUBLE) byte(0x66);
    insn(0x2e0f);
    byte(op == '<' || op == LE ? 0xc8 : 0xc1);
    fp_compare(op);
}

void x87_fstp_frame(long offset) {
    byte(0xdb);
    if (optimize && offset >= -128 && offset <= 127) {
        byte(0x7d);
        byte(offset);
    } else {
        byte(0xbd);
        bytes(offset, 4);
    }
}

void mov_rcx_rax(void) {
    insn(0xc18948);
}

void mov_rax_rcx(void) {
    insn(0xc88948);
}

/* Copy [RAX] to [rbp + offset], leaving the destination address in RAX. */
void copy_rax_to_frame(long size, long offset) {
    byte(0x50);
    local_address(offset);
    mov_rcx_rax();
    byte(0x58);
    copy_object(size);
}

/* RAX holds the address of a complex object; leave component value in RAX. */
void load_complex_part(long t, long part) {
    long c = complex_part(t);
    long off = part * width(c);
    if (off) {
        insn(0x0548);
        bytes(off, 4);
    }
    if (c != TY_EXT) load(width(c), c == TY_FLOAT);
}

void load_complex_slot(long t, long slot, long part) {
    frame_operand(0x8b48, 2, slot);
    load_complex_part(t, part);
}

/* Store the scalar component value in RAX into a frame complex object. */
void store_complex_part(long t, long part, long dest) {
    long c = complex_part(t);
    long off = dest + part * width(c);
    if (c == TY_EXT) copy_rax_to_frame(10, off);
    else store_at(width(c), 1, off);
}

void save_scalar(long t, long slot) {
    if (t == TY_EXT) copy_rax_to_frame(10, slot);
    else store_at(width(t), 1, slot);
}

void load_scalar(long t, long slot) {
    if (t == TY_EXT) local_address(slot);
    else frame_operand(0x8b48, 2, slot);
}

void scalar_slots_binary(long op, long t, long a, long b) {
    load_scalar(t, a);
    mov_rcx_rax();
    load_scalar(t, b);
    fp_binary(op, t, t);
}

/* Source address in RAX; produce a 0/1 truth value in RAX. */
void complex_truth_runtime(long t) {
    long c = complex_part(t);
    long ptr = reserve_frame(TY_LONG, 0);
    long tmp = reserve_frame(TY_LONG, 0);
    store_at(8, 1, ptr);
    load_complex_part(t, 0);
    fp_truth(c);
    store_at(8, 1, tmp);
    frame_operand(0x8b48, 2, ptr);
    load_complex_part(t, 1);
    fp_truth(c);
    mov_rcx_rax();
    frame_operand(0x8b48, 2, tmp);
    insn(0xc80948);
    boolean_value();
}

/* Convert a scalar or complex value in RAX into a complex value in RAX. */
void complex_convert_runtime(long from, long to_cx) {
    if (from == to_cx) return;
    from = plain(from);
    to_cx = plain(to_cx);
    long comp = complex_part(to_cx);
    if (complex_type(from)) {
        long dest = reserve_frame(to_cx, 0);
        long srcslot = reserve_frame(TY_LONG, 0);
        store_at(8, 1, srcslot);
        long fc = complex_part(from);
        long part = 0;
        while (part < 2) {
            frame_operand(0x8b48, 2, srcslot);
            load_complex_part(from, part);
            if (fc != comp) fp_convert(fc, comp);
            store_complex_part(to_cx, part, dest);
            part = part + 1;
        }
        local_address(dest);
        return;
    }
    if (!width(from) || aggregate(from) || from >= TY_POINTER ||
        from == TY_NULL || from == TY_VA || decimal_type(from))
        fail_frontend(DIAG_INVALID_COMPLEX_CONVERSION);
    long dest = reserve_frame(to_cx, 0);
    if (from != comp) fp_convert(from, comp);
    store_complex_part(to_cx, 0, dest);
    long off = dest + width(comp);
    insn(0xc031);
    if (comp == TY_FLOAT) store_at(4, 1, off);
    else if (comp == TY_DOUBLE) store_at(8, 1, off);
    else {
        store_at(8, 1, off);
        store_at(8, 1, off + 8);
    }
    local_address(dest);
}

/* Convert a complex value address in RAX to the scalar type TO. */
void real_from_complex_runtime(long from_cx, long to) {
    if (to == TY_BOOL) {
        complex_truth_runtime(from_cx);
        return;
    }
    long c = complex_part(from_cx);
    load_complex_part(from_cx, 0);
    if (c != to) fp_convert(c, to);
    normalize_type(to);
}

void complex_prepare_operands(long lhs, long rhs, long c, long *lslot_out, long *rslot_out) {
    byte(0x51); /* push rcx, lhs value */
    if (rhs != c) complex_convert_runtime(rhs, c);
    long rslot = reserve_frame(TY_LONG, 0);
    store_at(8, 1, rslot);
    byte(0x59); /* pop rcx, lhs value */
    mov_rax_rcx();
    if (lhs != c) complex_convert_runtime(lhs, c);
    long lslot = reserve_frame(TY_LONG, 0);
    store_at(8, 1, lslot);
    *lslot_out = lslot;
    *rslot_out = rslot;
}

/* Lower runtime complex arithmetic with lhs in RCX and rhs in RAX. */
void complex_binary(long op, long lhs, long rhs) {
    complex_validate_operand(lhs);
    complex_validate_operand(rhs);
    if (op != '+' && op != '-' && op != '*' && op != '/' && op != EQ && op != NE)
        fail_frontend(DIAG_INVALID_COMPLEX_OPERATOR);
    long t = complex_common_part(lhs, rhs);
    long c = complex_of(t);
    long lslot = 0;
    long rslot = 0;
    complex_prepare_operands(lhs, rhs, c, &lslot, &rslot);
    if (op == EQ || op == NE) {
        long slot = reserve_frame(TY_LONG, 0);
        load_complex_slot(c, lslot, 0);
        mov_rcx_rax();
        load_complex_slot(c, rslot, 0);
        fp_binary(op, t, t);
        store_at(8, 1, slot);
        load_complex_slot(c, lslot, 1);
        mov_rcx_rax();
        load_complex_slot(c, rslot, 1);
        fp_binary(op, t, t);
        mov_rcx_rax();
        frame_operand(0x8b48, 2, slot);
        if (op == EQ) insn(0xc82148);
        else insn(0xc80948);
        result = TY_INT;
        return;
    }
    if (op == '+' || op == '-') {
        long dest = reserve_frame(c, 0);
        long part = 0;
        while (part < 2) {
            load_complex_slot(c, lslot, part);
            mov_rcx_rax();
            load_complex_slot(c, rslot, part);
            fp_binary(op, t, t);
            store_complex_part(c, part, dest);
            part = part + 1;
        }
        local_address(dest);
        result = c;
        return;
    }
    long kind = op == '*' ? (t == TY_FLOAT ? 0 : t == TY_DOUBLE ? 1 : 2)
                          : (t == TY_FLOAT ? 3 : t == TY_DOUBLE ? 4 : 5);
    long dest = reserve_frame(c, 0);
    long pad = depth & 1;
    if (pad) change_stack(8);
    frame_operand(0x8b48, 2, lslot);
    insn(0xc78948);
    frame_operand(0x8b48, 2, rslot);
    insn(0xc68948);
    local_address(dest);
    insn(0xc28948);
    long call_site = jump(0xe8);
    relocation(10, kind, call_site);
    if (pad) change_stack(-8);
    local_address(dest);
    result = c;
}

/* Each decimal width has the same ordered block of arithmetic helpers. */
long dec_width_offset(long kind) {
    return kind * (DH_ADD64 - DH_ADD32);
}

long dec_arith_id(long op, long kind) {
    long base = op == '+' ? DH_ADD32 : op == '-' ? DH_SUB32 : op == '*' ? DH_MUL32 : DH_DIV32;
    return base + dec_width_offset(kind);
}

long dec_cmp_id(long op, long kind) {
    long base = op == EQ ? DH_EQ32 : op == NE ? DH_NE32 : op == '<' ? DH_LT32 :
                op == '>' ? DH_GT32 : op == LE ? DH_LE32 : DH_GE32;
    return base + dec_width_offset(kind);
}

long dec_truth_id(long kind) {
    return DH_TRUTH32 + dec_width_offset(kind);
}

long dec_inc_id(long kind, long dec) {
    return (dec ? DH_DEC32 : DH_INC32) + dec_width_offset(kind);
}

long dec_conv_id(long from_kind, long to_kind) {
    return DH_C32_64 + 2 * from_kind + to_kind - (to_kind > from_kind);
}

long dec_from_int_id(long kind, long uns) {
    return DH_I2D32 + 2 * kind + uns;
}

long dec_from_bin_id(long kind, long from) {
    return DH_F2D32 + 3 * kind + (from == TY_FLOAT ? 0 : from == TY_DOUBLE ? 1 : 2);
}

long dec_to_bin_id(long kind, long to) {
    return DH_32TOF + 5 * kind + (to == TY_FLOAT ? 0 : to == TY_DOUBLE ? 1 : 2);
}

long dec_to_int_id(long kind, long uns) {
    return DH_32TOI + 5 * kind + uns;
}

void mov_rdi_rax(void) {
    insn(0xc78948);
}

void mov_rsi_rax(void) {
    insn(0xc68948);
}

void dec_call(long id) {
    long pad = depth & 1;
    if (pad) change_stack(8);
    long site = jump(0xe8);
    relocation(10, 100 + id, site);
    if (pad) change_stack(-8);
}

/* Source value in RAX, target representation address in RAX. */
void decimal_convert_runtime(long from, long to) {
    from = plain(from);
    to = plain(to);
    if (from == to) return;
    if (decimal_type(to)) {
        long kind = decimal_kind(to);
        long dest = reserve_frame(to, 0);
        mov_rdi_rax();
        if (decimal_type(from)) {
            local_address(dest);
            mov_rsi_rax();
            dec_call(dec_conv_id(decimal_kind(from), kind));
        } else if (from == TY_FLOAT || from == TY_DOUBLE) {
            local_address(dest);
            mov_rsi_rax();
            dec_call(dec_from_bin_id(kind, from));
        } else if (from == TY_EXT) {
            local_address(dest);
            mov_rsi_rax();
            dec_call(dec_from_bin_id(kind, from));
        } else if (from < TY_POINTER && from != TY_NULL && from != TY_VA &&
                   width(from) && !aggregate(from)) {
            local_address(dest);
            mov_rsi_rax();
            dec_call(dec_from_int_id(kind, unsigned_type(from)));
        } else fail_frontend(DIAG_INVALID_DECIMAL_CONVERSION);
        local_address(dest);
        return;
    }
    long kind = decimal_kind(from);
    if (to == TY_BOOL) {
        mov_rdi_rax();
        dec_call(dec_truth_id(kind));
        return;
    }
    long temp = reserve_frame(TY_LONG, 0);
    mov_rdi_rax();
    local_address(temp);
    mov_rsi_rax();
    if (to == TY_FLOAT) {
        dec_call(dec_to_bin_id(kind, TY_FLOAT));
        local_address(temp);
        load(4, 1);
    } else if (to == TY_DOUBLE) {
        dec_call(dec_to_bin_id(kind, TY_DOUBLE));
        local_address(temp);
        load(8, 0);
    } else if (to == TY_EXT) {
        dec_call(dec_to_bin_id(kind, TY_EXT));
        local_address(temp);
    } else if (to < TY_POINTER && to != TY_NULL && to != TY_VA &&
               width(to) && !aggregate(to)) {
        dec_call(dec_to_int_id(kind, unsigned_type(to)));
        frame_operand(0x8b48, 2, temp);
        normalize_type(to);
    } else fail_frontend(DIAG_INVALID_DECIMAL_CONVERSION);
}

long decimal_cast_const(long from, long to, long n) {
    from = plain(from);
    to = plain(to);
    struct __atom_dec x;
    if (decimal_type(from)) {
        unsigned long hi;
        unsigned long lo;
        decimal_const_load(from, n, &hi, &lo);
        __atom_dec_decode(decimal_kind(from), hi, lo, &x);
    } else if (from == TY_FLOAT) {
        __atom_dec_from_ld(decimal_type(to) ? decimal_kind(to) : 0,
                           (long double)fp_value(TY_FLOAT, n), &x);
    } else if (from == TY_DOUBLE) {
        __atom_dec_from_ld(decimal_type(to) ? decimal_kind(to) : 0,
                           (long double)fp_value(TY_DOUBLE, n), &x);
    } else if (from == TY_EXT) {
        __atom_dec_from_ld(decimal_type(to) ? decimal_kind(to) : 0, ext_value(TY_EXT, n), &x);
    } else if (from < TY_POINTER && from != TY_NULL && from != TY_VA &&
               width(from) && !aggregate(from)) {
        if (unsigned_type(from)) __atom_dec_from_uint(decimal_type(to) ? decimal_kind(to) : 0, (unsigned long)n, &x);
        else __atom_dec_from_sint(decimal_type(to) ? decimal_kind(to) : 0, n, &x);
    } else fail_frontend(DIAG_INVALID_DECIMAL_CONVERSION);
    if (decimal_type(to)) {
        long kind = decimal_kind(to);
        __atom_dec_finish(kind, &x, 0);
        unsigned long hi;
        unsigned long lo;
        __atom_dec_encode(kind, &x, &hi, &lo);
        return decimal_const_store(hi, lo);
    }
    long kind = decimal_kind(from);
    if (to == TY_BOOL) return __atom_dec_truth(&x);
    if (to == TY_FLOAT) return fp_pack(TY_FLOAT, (double)__atom_dec_to_float(kind, &x));
    if (to == TY_DOUBLE) return fp_pack(TY_DOUBLE, __atom_dec_to_double(kind, &x));
    if (to == TY_EXT) return ext_pack(__atom_dec_to_ld(kind, &x));
    if (to < TY_POINTER && to != TY_NULL && to != TY_VA && width(to) && !aggregate(to)) {
        long v;
        if (unsigned_type(to)) v = (long)__atom_dec_to_uint(kind, &x);
        else v = __atom_dec_to_sint(kind, &x);
        return narrow_bits(to, v);
    }
    fail_frontend(DIAG_INVALID_DECIMAL_CONVERSION);
    return 0;
}

long decimal_const_truth(long t, long idx) {
    unsigned long hi;
    unsigned long lo;
    struct __atom_dec x;
    decimal_const_load(t, idx, &hi, &lo);
    __atom_dec_decode(decimal_kind(t), hi, lo, &x);
    return __atom_dec_truth(&x);
}

void decimal_validate(long a, long b) {
    a = plain(a);
    b = plain(b);
    if (!width(a) || !width(b) || aggregate(a) || aggregate(b) ||
        a >= TY_POINTER || b >= TY_POINTER || a == TY_NULL || b == TY_NULL ||
        a == TY_VA || b == TY_VA || complex_type(a) || complex_type(b))
        fail_frontend(DIAG_INVALID_DECIMAL_OPERAND);
    if ((decimal_type(a) && floating(b)) || (decimal_type(b) && floating(a)))
        fail_frontend(DIAG_CANNOT_MIX_DECIMAL_AND_BINARY_FLOATING_OPERANDS);
}

void decimal_const_operand(long type, long val, long kind, struct __atom_dec *x) {
    type = plain(type);
    if (decimal_type(type)) {
        unsigned long hi;
        unsigned long lo;
        decimal_const_load(type, val, &hi, &lo);
        __atom_dec_decode(decimal_kind(type), hi, lo, x);
        if (decimal_kind(type) != kind) __atom_dec_finish(kind, x, 0);
    } else if (floating(type)) {
        long double v;
        if (type == TY_FLOAT) v = (long double)fp_value(TY_FLOAT, val);
        else if (type == TY_DOUBLE) v = (long double)fp_value(TY_DOUBLE, val);
        else v = ext_value(TY_EXT, val);
        __atom_dec_from_ld(kind, v, x);
    } else if (unsigned_type(type)) {
        __atom_dec_from_uint(kind, (unsigned long)val, x);
    } else {
        __atom_dec_from_sint(kind, val, x);
    }
}

long decimal_fold_binary(long op, long at, long av, long bt, long bv, long *out_type) {
    decimal_validate(at, bt);
    if (!decimal_type(at) && !decimal_type(bt)) fail_frontend(DIAG_INVALID_DECIMAL_OPERAND);
    if (op != '+' && op != '-' && op != '*' && op != '/' &&
        op != EQ && op != NE && op != '<' && op != '>' && op != LE && op != GE)
        fail_frontend(DIAG_INVALID_DECIMAL_OPERATOR);
    long kind = 0;
    if (decimal_type(at) && decimal_kind(at) > kind) kind = decimal_kind(at);
    if (decimal_type(bt) && decimal_kind(bt) > kind) kind = decimal_kind(bt);
    struct __atom_dec x;
    struct __atom_dec y;
    struct __atom_dec r;
    decimal_const_operand(at, av, kind, &x);
    decimal_const_operand(bt, bv, kind, &y);
    if (op == '+' || op == '-' || op == '*' || op == '/') {
        if (op == '+') __atom_dec_add(kind, &x, &y, &r);
        else if (op == '-') __atom_dec_sub(kind, &x, &y, &r);
        else if (op == '*') __atom_dec_mul(kind, &x, &y, &r);
        else __atom_dec_div(kind, &x, &y, &r);
        unsigned long hi;
        unsigned long lo;
        __atom_dec_encode(kind, &r, &hi, &lo);
        *out_type = TY_DEC32 + kind;
        return decimal_const_store(hi, lo);
    }
    int c = __atom_dec_cmp(&x, &y);
    long truth = 0;
    if (op == EQ) truth = c == 0;
    else if (op == NE) truth = c != 0;
    else if (op == '<') truth = c == -1;
    else if (op == '>') truth = c == 1;
    else if (op == LE) truth = c == -1 || c == 0;
    else truth = c == 1 || c == 0;
    *out_type = TY_INT;
    return truth;
}

void decimal_truth_runtime(long t) {
    mov_rdi_rax();
    dec_call(dec_truth_id(decimal_kind(t)));
}

void decimal_prepare_side(long from, long kind, long raw_slot, long *ptr_slot) {
    from = plain(from);
    long target = TY_DEC32 + kind;
    long pslot = reserve_frame(TY_LONG, 0);
    *ptr_slot = pslot;
    if (decimal_type(from) && from == target) {
        frame_operand(0x8b48, 2, raw_slot);
        store_at(8, 1, pslot);
        return;
    }
    long id;
    if (decimal_type(from)) id = dec_conv_id(decimal_kind(from), kind);
    else if (floating(from)) id = dec_from_bin_id(kind, from);
    else id = dec_from_int_id(kind, unsigned_type(from));
    frame_operand(0x8b48, 2, raw_slot);
    mov_rdi_rax();
    long dest = reserve_frame(target, 0);
    local_address(dest);
    mov_rsi_rax();
    dec_call(id);
    local_address(dest);
    store_at(8, 1, pslot);
}

void decimal_binary(long op, long lhs, long rhs) {
    decimal_validate(lhs, rhs);
    if (!decimal_type(lhs) && !decimal_type(rhs)) fail_frontend(DIAG_INVALID_DECIMAL_OPERAND);
    if (op != '+' && op != '-' && op != '*' && op != '/' &&
        op != EQ && op != NE && op != '<' && op != '>' && op != LE && op != GE)
        fail_frontend(DIAG_INVALID_DECIMAL_OPERATOR);
    long kind = 0;
    if (decimal_type(lhs) && decimal_kind(lhs) > kind) kind = decimal_kind(lhs);
    if (decimal_type(rhs) && decimal_kind(rhs) > kind) kind = decimal_kind(rhs);
    long lraw = reserve_frame(TY_LONG, 0);
    long rraw = reserve_frame(TY_LONG, 0);
    store_at(8, 1, rraw);
    mov_rax_rcx();
    store_at(8, 1, lraw);
    long lptr = 0;
    long rptr = 0;
    decimal_prepare_side(lhs, kind, lraw, &lptr);
    decimal_prepare_side(rhs, kind, rraw, &rptr);
    frame_operand(0x8b48, 2, lptr);
    mov_rdi_rax();
    frame_operand(0x8b48, 2, rptr);
    mov_rsi_rax();
    if (op == '+' || op == '-' || op == '*' || op == '/') {
        long dest = reserve_frame(TY_DEC32 + kind, 0);
        local_address(dest);
        insn(0xc28948);
        dec_call(dec_arith_id(op, kind));
        local_address(dest);
        result = TY_DEC32 + kind;
    } else {
        dec_call(dec_cmp_id(op, kind));
        result = TY_INT;
    }
}

long null_source(long t) {
    return t < TY_POINTER || t == TY_POINTER + TY_VOID;
}

long null_constant(void) {
    return result == TY_NULL || (null_source(result) && !floating(result) &&
        !complex_type(result) && !decimal_type(result) &&
        width(result) && constant_end == pc && !constant_value);
}

/* Called only for compatible types. Retain a known bound even through
 * nested pointers and prefer a constant bound to a variable one. */
long composite_type(long a, long b) {
    if (a == b) return a;
    long x = a % TY_POINTER;
    long y = b % TY_POINTER;
    if (qualifiers(x)) return a - x + qualify(composite_type(plain(x), plain(y)), qualifiers(x));
    if (function_type(x)) {
        long ptr = a - x;
        x = x - TY_FUNCTION;
        y = y - TY_FUNCTION;
        int params[MAX_ARGS];
        long i = 0;
        while (i < signature_arity[x]) {
            params[i] = composite_type(signature_args[signature_base[x] + i], signature_args[signature_base[y] + i]);
            i = i + 1;
        }
        long ret_type = composite_type(signature_result[x], signature_result[y]);
        return ptr + intern_signature(ret_type, params, i, signature_variadic[x]);
    }
    if (!array_type(x) || !array_type(y)) return a;
    long n = bound[x - TY_ARRAY];
    if (!n || (n < 0 && bound[y - TY_ARRAY] > 0)) n = bound[y - TY_ARRAY];
    long item = composite_type(element[x - TY_ARRAY], element[y - TY_ARRAY]);
    return a - x + array_of(item, n);
}

/* Ordering and subtraction allow different immediate qualifiers only. */
long related_objects(long a, long b) {
    if (a < TY_POINTER || b < TY_POINTER) return 0;
    a = unqualified(a - TY_POINTER);
    return a != TY_VOID && !function_type(a) && compatible_type(a, unqualified(b - TY_POINTER));
}

long pointer_common(long a, long b) {
    if (a < TY_POINTER || b < TY_POINTER) return 0;
    long q = qualifiers(element_type(a - TY_POINTER)) | qualifiers(element_type(b - TY_POINTER));
    a = unqualified(a - TY_POINTER) + TY_POINTER;
    b = unqualified(b - TY_POINTER) + TY_POINTER;
    if (compatible_type(a, b)) return qualify(composite_type(a, b) - TY_POINTER, q) + TY_POINTER;
    if (function_type(a - TY_POINTER) || function_type(b - TY_POINTER))
        fail_frontend(DIAG_INCOMPATIBLE_FUNCTION_POINTER_CONVERSION);
    if (a == TY_VOID + TY_POINTER || b == TY_VOID + TY_POINTER) return qualify(TY_VOID, q) + TY_POINTER;
    fail_frontend(DIAG_INCOMPATIBLE_OBJECT_POINTER_CONVERSION);
    return 0;
}

void convert_value(long to, long explicit_cast) {
    rvalue();
    to = plain(to);
    if (complex_type(to) || complex_type(result)) {
        long from = plain(result);
        if (to == TY_VOID || !width(to) || !width(from) || aggregate(to) || aggregate(from) ||
            to >= TY_POINTER || from >= TY_POINTER || to == TY_NULL || from == TY_NULL ||
            to == TY_VA || from == TY_VA || decimal_type(to) || decimal_type(from))
            fail_frontend(DIAG_INVALID_COMPLEX_CONVERSION);
        if (constant_context && constant_end == pc && from != to) {
            long value = complex_cast_const(from, to, constant_value);
            erase_code(constant_start);
            immediate(value);
        } else if (from != to) {
            if (complex_type(to)) complex_convert_runtime(from, to);
            else real_from_complex_runtime(from, to);
        }
        result = to;
        return;
    }
    if (decimal_type(to) || decimal_type(result)) {
        long from = plain(result);
        if (to == TY_VOID || !width(to) || !width(from) || aggregate(to) || aggregate(from) ||
            to >= TY_POINTER || from >= TY_POINTER || to == TY_NULL || from == TY_NULL ||
            to == TY_VA || from == TY_VA || complex_type(to) || complex_type(from))
            fail_frontend(DIAG_INVALID_DECIMAL_CONVERSION);
        if (constant_context && constant_end == pc && from != to) {
            long value = decimal_cast_const(from, to, constant_value);
            erase_code(constant_start);
            immediate(value);
        } else if (from != to) {
            decimal_convert_runtime(from, to);
        }
        result = to;
        return;
    }
    assignable(to, result);
    if (!explicit_cast && to >= TY_POINTER && result >= TY_POINTER &&
        (qualifiers(element_type(result - TY_POINTER)) & ~qualifiers(element_type(to - TY_POINTER))))
        fail_frontend(DIAG_POINTER_CONVERSION_DISCARDS_QUALIFIERS);
    if (constant_context && constant_end == pc && to < TY_POINTER && result < TY_POINTER &&
        to != TY_NULL && result != TY_NULL && to != TY_VA && result != TY_VA &&
        width(to) && width(result) && !floating(to) && !floating(result) &&
        !complex_type(to) && !complex_type(result) && !decimal_type(to) && !decimal_type(result)) {
        long value;
        if (scalar_base(to) == TY_BOOL) value = constant_value != 0;
        else value = narrow_bits(to, constant_value);
        erase_code(constant_start);
        immediate(value);
        result = to;
        return;
    }
    if (floating(to) || floating(result)) {
        fp_convert(result, to);
        result = to;
        return;
    }
    if (to == TY_NULL) {
        if (result != TY_NULL && (explicit_cast || !null_constant())) fail_frontend(DIAG_EXPECTED_NULLPTR_T_VALUE);
        result = to;
        return;
    }
    if (!explicit_cast && to != TY_BOOL && (to >= TY_POINTER || result >= TY_POINTER) &&
        !(to >= TY_POINTER && null_constant()) && !pointer_common(to, result))
        fail_frontend(DIAG_INVALID_IMPLICIT_POINTER_CONVERSION);
    if (result == TY_NULL && !(to == TY_NULL || to == TY_BOOL || to >= TY_POINTER))
        fail_frontend(DIAG_NULLPTR_REQUIRES_A_POINTER_OR_BOOL_DESTINATION);
    if (to == TY_POINTER + TY_VOID && result >= TY_POINTER) constant_end = 0;
    if ((bitint(to) || bitint(result)) && constant_end == pc &&
        to < TY_POINTER && to != TY_BOOL && (optimize || constant_context)) {
        long value = narrow_bits(to, constant_value);
        erase_code(constant_start);
        immediate(value);
    } else if (scalar_base(to) == TY_BOOL && scalar_base(result) != TY_BOOL) {
        boolean_value();
    } else if (!optimize || bitint(to) || (bitint(result) && unsigned_type(to)) || width(to) < width(result) ||
               (width(to) == width(result) && unsigned_type(to) != unsigned_type(result))) {
        normalize_type(to);
    }
    result = to;
}

void convert(long to) {
    convert_value(to, 0);
}

long requested_alignment(void) {
    long best = 0;
    while (keyword("alignas") || keyword("_Alignas")) {
        expect('(');
        long n;
        if (typename()) {
            n = type_alignment();
            if (!n) fail_frontend(DIAG_INCOMPLETE_ALIGNMENT_TYPE);
        } else n = integer_constant();
        expect(')');
        if (n < 0 || n > 16 || (n & (n - 1))) fail_frontend(DIAG_UNSUPPORTED_ALIGNMENT);
        if (n > best) best = n;
    }
    return best;
}

/* Clang's max_align_t uses an explicitly aligned member declaration. */
long member_gnu_alignment(void) {
    if (!keyword("__attribute__")) return 0;
    expect('(');
    expect('(');
    if (!keyword("__aligned__") && !keyword("aligned"))
        fail_frontend(DIAG_UNSUPPORTED_GNU_MEMBER_ATTRIBUTE);
    expect('(');
    long n;
    if (keyword("__alignof__")) {
        expect('(');
        n = type_alignment();
        expect(')');
        if (!n) fail_frontend(DIAG_INCOMPLETE_ALIGNMENT_TYPE);
    } else n = integer_constant();
    expect(')');
    expect(')');
    expect(')');
    if (n <= 0 || n > 16 || (n & (n - 1))) fail_frontend(DIAG_UNSUPPORTED_ALIGNMENT);
    return n;
}

long object_alignment(long t, long requested, long array) {
    if (array && aggregate(plain(t)) && flexible[plain(t) - TY_AGGREGATE])
        fail_frontend(DIAG_ARRAY_OF_FLEXIBLE_STRUCTURES);
    long natural = alignment(t);
    if (!requested) return natural;
    if (requested < natural) fail_frontend(DIAG_ALIGNMENT_WEAKER_THAN_NATURAL_ALIGNMENT);
    return requested;
}

long reserve_frame(long t, long count);

long array_bound(long dynamic) {
    if (dynamic == 2 && token == '*' && peek_token() == ']') {
        next();
        next();
        parameter_star = 1;
        return SOURCE_CAPACITY + 1; /* -1 is a prototype-only bound, never a frame slot. */
    }
    long n;
    if (dynamic) {
        long mark[8];
        mark_output(mark);
        expression(1);
        rvalue();
        if (!width(result) || floating(result) || complex_type(result) || decimal_type(result) ||
            aggregate(result) || result >= TY_POINTER || result == TY_NULL)
            fail_frontend(DIAG_ARRAY_BOUND_REQUIRES_AN_INTEGER);
        if (constant_end != pc || constant_start != mark[0]) {
            long slot = reserve_frame(TY_LONG, 0);
            store_at(8, 1, slot);
            expect(']');
            /* Keep operator codes positive and disjoint from fixed bounds. */
            return SOURCE_CAPACITY - slot;
        }
        n = constant_value;
        discard_output(mark);
    } else n = integer_constant();
    if (n <= 0 || n > SOURCE_CAPACITY) fail_frontend(DIAG_EXPECTED_A_POSITIVE_ARRAY_BOUND);
    expect(']');
    return n;
}

long split_array(long t) {
    declarator_count = 0;
    if (!array_type(t)) return t;
    declarator_count = variable_array(t) ? -t : bound[t - TY_ARRAY];
    if (!declarator_count) declarator_count = -1;
    return element[t - TY_ARRAY];
}

long reserve_frame(long t, long count) {
    long size = width(t);
    long align = alignment(t);
    if (!size) fail_frontend(DIAG_LOCAL_OBJECT_REQUIRES_A_COMPLETE_TYPE);
    frame = (frame + align - 1) & -align;
    if (count) size = size * count;
    if (size > 1048576 - frame) fail_frontend(DIAG_STACK_FRAME_CAPACITY_EXCEEDED);
    frame = frame + size;
    return -frame;
}

long add_local(long p, long n, long t, long count) {
    if (n && local(p, n) > scope_start) fail_frontend(DIAG_DUPLICATE_LOCAL_DECLARATION);
    if (local_count >= 4095) fail_frontend(DIAG_LOCAL_SYMBOL_CAPACITY_EXCEEDED);
    long offset = 0;
    if (count >= 0) offset = reserve_frame(t, count);
    local_count = local_count + 1;
    long i = local_count;
    l_name[i] = p;
    l_len[i] = n;
    l_type[i] = t;
    l_array[i] = count;
    l_offset[i] = offset;
    l_const[i] = 0;
    l_global[i] = 0;
    l_register[i] = 0;
    l_attributes[i] = 0;
    return i;
}

long synthetic_length;

long append_internal_name(void) {
    long at = source_size;
    for (;;) {
        synthetic_count = synthetic_count + 1;
        char *prefix = "__atom_local_";
        long n = 0;
        while (prefix[n]) {
            if (at + n + 24 >= SOURCE_CAPACITY) fail_frontend(DIAG_SOURCE_CAPACITY_EXCEEDED);
            source[at + n] = prefix[n];
            n = n + 1;
        }
        long v = synthetic_count;
        char rev[24];
        long rn = 0;
        do {
            rev[rn] = (char)('0' + v % 10);
            v = v / 10;
            rn = rn + 1;
        } while (v);
        while (rn) {
            rn = rn - 1;
            source[at + n] = rev[rn];
            n = n + 1;
        }
        source[at + n] = 0;
        if (!global(at, n)) {
            source_size = at + n + 1;
            synthetic_length = n;
            return at;
        }
    }
}

long add_local_backing(long p, long n, long t, long count, long g, long is_register) {
    if (n && local(p, n) > scope_start) fail_frontend(DIAG_DUPLICATE_LOCAL_DECLARATION);
    if (local_count >= 4095) fail_frontend(DIAG_LOCAL_SYMBOL_CAPACITY_EXCEEDED);
    local_count = local_count + 1;
    long i = local_count;
    l_name[i] = p;
    l_len[i] = n;
    l_type[i] = t;
    l_array[i] = count;
    l_offset[i] = 0;
    l_const[i] = 0;
    l_global[i] = g;
    l_register[i] = (char)is_register;
    l_attributes[i] = 0;
    return i;
}

void bind_external(long p, long n, long t, long count) {
    long old = local(p, n);
    if (old && l_global[old] == declared_global)
        t = composite_type(l_type[old], t);
    else if (g_visible_unit[declared_global] == input_unit) {
        long visible = function_type(t) ? g_source_signature[declared_global] : g_source_type[declared_global];
        t = composite_type(visible, t);
    }
    if (count < 0) {
        if (old && l_global[old] == declared_global && l_array[old] > 0) count = l_array[old];
        else if (g_visible_unit[declared_global] == input_unit && g_declared_count[declared_global] > 0)
            count = g_declared_count[declared_global];
    }
    if (old > scope_start) {
        if (l_global[old] != declared_global || !compatible_type(l_type[old], t))
            fail_frontend(DIAG_CONFLICTING_BLOCK_SCOPE_EXTERN_DECLARATION);
        l_type[old] = t;
        if (count > 0) l_array[old] = count;
        return;
    }
    add_local_backing(p, n, t, count, declared_global, 0);
}

void expression(long min);

void descend(void) {
    nesting = nesting + 1;
    if (nesting > 512) fail_frontend(DIAG_SYNTAX_NESTING_EXCEEDS_512_LEVELS);
}

void ascend(void) {
    nesting = nesting - 1;
}

void relocation(long kind, long symbol, long site) {
    if (fix_count >= 16384) fail_frontend(DIAG_RELOCATION_CAPACITY_EXCEEDED);
    fix_kind[fix_count] = kind;
    fix_symbol[fix_count] = symbol;
    fix_site[fix_count] = site;
    fix_count = fix_count + 1;
}

extern long libc_mode;

/* Consume the relocation of an immediately preceding LEA of a data
 * symbol. Dynamic imports may require an extra GOT load. */
/* Native RIP displacement followed by one immediate byte. */
#define FIX_RIP_IMM8 28

long rip_object(void) {
    if (!optimize || libc_mode || !fix_count || pc < 7 ||
        code[pc-7] != 0x48 || (code[pc-6] & 255) != 0x8d || code[pc-5] != 5) return 0;
    long i = fix_count - 1;
    if (fix_site[i] + 4 != pc || fix_kind[i] != (object_mode ? 2 : 26)) return 0;
    long symbol = fix_symbol[i];
    if (symbol <= 0 || (g_kind[symbol] != GLOBAL_OBJECT && g_kind[symbol] != GLOBAL_ARRAY))
        return 0;
    fix_count = i;
    return symbol;
}

void rip_operand(long opcode, long count, long symbol) {
    bytes(opcode, count);
    byte(5);
    long site = pc;
    bytes(0, 4);
    relocation(object_mode ? 2 : 26, symbol, site);
}

void object_address(long symbol, long address) {
    if (!object_mode) {
        if (symbol > 0) {
            insn(0x058d48);
            long site = pc;
            bytes(0, 4);
            relocation(26, symbol, site);
            return;
        }
        if (optimize && address >= data_base && address < bss_base) {
            byte(0xb8);
            long site = pc;
            bytes(address, 4);
            relocation(5, address, site);
        } else {
            immediate(address);
        }
        return;
    }
    insn(0x058d48);
    long site = pc;
    bytes(0, 4);
    relocation(2, symbol, site);
}

void call(long symbol, long system_call, long signature);
void call_indirect(long signature);
void save_parameters(long g);
void finish_return(void);
void save_return_pointer(long offset);
long direct_return_size(long size);
long fp_class(long t);

void function_address(long g) {
    if (object_mode) insn(0x058b48);
    else insn(0x058d48);
    long site = pc;
    bytes(0, 4);
    if (object_mode) relocation(9, g, site);
    else relocation(2, g, site);
}

/* Retain only the selected expression. A leading default is provisional. */
void generic_selection(void) {
    long base[8];
    long seen[128];
    long count = 0;
    long matched = 0;
    long fallback = 0;
    expect('(');
    mark_output(base);
    expression(1);
    rvalue();
    long control = result;
    discard_output(base);
    expect(',');
    do {
        long take;
        if (keyword("default")) {
            if (fallback) fail_frontend(DIAG_DUPLICATE_GENERIC_DEFAULT);
            fallback = 1;
            take = !matched;
        } else {
            long t = type();
            if (variable_array(plain(t) % TY_POINTER)) fail_frontend(DIAG_VARIABLY_MODIFIED_GENERIC_TYPE);
            if (!width(t)) fail_frontend(DIAG_INCOMPLETE_GENERIC_TYPE);
            long i = 0;
            while (i < count) {
                if (compatible_type(t, seen[i])) fail_frontend(DIAG_DUPLICATE_GENERIC_TYPE);
                i = i + 1;
            }
            if (count == 128) fail_frontend(DIAG_TOO_MANY_GENERIC_ASSOCIATIONS);
            seen[count] = t;
            count = count + 1;
            take = compatible_type(control, t);
            if (take) {
                if (matched) fail_frontend(DIAG_AMBIGUOUS_GENERIC_SELECTION);
                matched = 1;
                discard_output(base);
            }
        }
        expect(':');
        if (take) expression(1);
        else {
            long mark[8];
            mark_output(mark);
            long t = result;
            long lv = lvalue;
            long size = array_size;
            long addr = const_address;
            long fix = const_fix;
            long value = const_value;
            long begin = constant_start;
            long end = constant_end;
            long imm = constant_value;
            expression(1);
            discard_output(mark);
            result = t;
            lvalue = lv;
            array_size = size;
            const_address = addr;
            const_fix = fix;
            const_value = value;
            constant_start = begin;
            constant_end = end;
            constant_value = imm;
        }
    } while (accept(','));
    expect(')');
    if (!matched && !fallback) fail_frontend(DIAG_NO_MATCHING_GENERIC_TYPE);
}

long string_encoding;
long string_elem_bytes;
long string_type;

void string_append_byte(long v) {
    long at = allocate(1, 1, 1);
    data[at - data_base] = (char)(v & 255);
}

long string_data(void) {
    if (token != STR) fail_frontend(DIAG_EXPECTED_A_STRING_LITERAL);
    long token_start[256];
    long token_length[256];
    long token_encoding[256];
    long count = 0;
    while (token == STR) {
        if (count >= 256) fail_frontend(DIAG_TOO_MANY_ADJACENT_STRING_LITERALS);
        token_start[count] = start;
        token_length[count] = length;
        token_encoding[count] = literal_encoding;
        count = count + 1;
        next();
    }
    long target = 0;
    long k = 0;
    while (k < count) {
        long enc = token_encoding[k];
        if (enc) {
            if (!target) target = enc;
            else if (target != enc) fail_frontend(DIAG_INCOMPATIBLE_STRING_LITERAL_PREFIXES);
        }
        k = k + 1;
    }
    string_encoding = target;
    if (target == 0 || target == 1) {
        string_type = target == 0 ? TY_CHAR : TY_UCHAR;
        string_elem_bytes = 1;
    } else if (target == 2) {
        string_type = TY_USHORT;
        string_elem_bytes = 2;
    } else if (target == 3) {
        string_type = TY_UINT;
        string_elem_bytes = 4;
    } else {
        string_type = TY_INT;
        string_elem_bytes = 4;
    }
    allocate(0, string_elem_bytes, 1);
    long offset = dc;
    k = 0;
    while (k < count) {
        long enc = token_encoding[k];
        long prefix = enc == 0 ? 0 : enc == 1 ? 2 : 1;
        long p = token_start[k] + prefix + 1;
        long pe = token_start[k] + token_length[k] - 1;
        while (p < pe) {
            long cpflag = 0;
            long v = literal_element(&p, pe, &cpflag);
            if (target == 0 || target == 1) {
                if (cpflag) {
                    unsigned char buf[4];
                    long n = encode_utf8(v, buf);
                    long i = 0;
                    while (i < n) {
                        string_append_byte(buf[i]);
                        i = i + 1;
                    }
                } else {
                    if (v > 255) fail_frontend(DIAG_ESCAPE_EXCEEDS_BYTE_RANGE);
                    string_append_byte(v);
                }
            } else if (target == 2) {
                if (cpflag && v > 0xFFFF) {
                    unsigned long u = (unsigned long)v - 0x10000;
                    long w = 0xD800 + (long)(u >> 10);
                    string_append_byte(w & 255);
                    string_append_byte((w >> 8) & 255);
                    w = 0xDC00 + (long)(u & 0x3FF);
                    string_append_byte(w & 255);
                    string_append_byte((w >> 8) & 255);
                } else if (!cpflag && v > 0xFFFF) {
                    fail_frontend(DIAG_ESCAPE_EXCEEDS_CHARACTER_RANGE);
                } else {
                    string_append_byte(v & 255);
                    string_append_byte((v >> 8) & 255);
                }
            } else {
                if (!cpflag && (unsigned long)v > 0xFFFFFFFFul)
                    fail_frontend(DIAG_ESCAPE_EXCEEDS_CHARACTER_RANGE);
                unsigned long u = (unsigned long)v;
                string_append_byte((long)(u & 255));
                string_append_byte((long)((u >> 8) & 255));
                string_append_byte((long)((u >> 16) & 255));
                string_append_byte((long)((u >> 24) & 255));
            }
        }
        k = k + 1;
    }
    long z = 0;
    while (z < string_elem_bytes) {
        string_append_byte(0);
        z = z + 1;
    }
    return offset;
}

long string_array_possible(long t) {
    t = plain(t);
    return t == TY_CHAR || t == TY_UCHAR || t == TY_USHORT || t == TY_UINT || t == TY_INT;
}

long string_array_compatible(long t) {
    t = plain(t);
    if (string_type == TY_CHAR || string_type == TY_UCHAR)
        return t == TY_CHAR || t == TY_UCHAR;
    return t == string_type;
}

void offset_expression(void);
void va_builtin(long op);

void builtin_complex(void) {
    expect('(');
    expression(1);
    rvalue();
    long t1 = result;
    long v1 = constant_value;
    long s1 = constant_start;
    long c1 = constant_end == pc;
    push();
    expect(',');
    long mark2 = pc;
    expression(1);
    rvalue();
    long t2 = result;
    long v2 = constant_value;
    long c2 = constant_end == pc && constant_start == mark2;
    if (!floating(t1) || !floating(t2))
        fail_frontend(DIAG_BUILTIN_COMPLEX_REQUIRES_REAL_FLOATING_OPERANDS);
    long t = t1 == TY_EXT || t2 == TY_EXT ? TY_EXT :
             t1 == TY_DOUBLE || t2 == TY_DOUBLE ? TY_DOUBLE : TY_FLOAT;
    long c = complex_of(t);
    if (constant_context && c1 && c2) {
        long double x = ext_value(t1, v1);
        long double y = ext_value(t2, v2);
        long value = complex_pack(c, x, y);
        depth = depth - 1;
        erase_code(s1);
        immediate(value);
        expect(')');
        result = c;
        return;
    }
    pop(0x59);
    long second = reserve_frame(TY_LONG, 0);
    store_at(8, 1, second);
    mov_rax_rcx();
    if (t1 != t) fp_convert(t1, t);
    long dest = reserve_frame(c, 0);
    store_complex_part(c, 0, dest);
    frame_operand(0x8b48, 2, second);
    if (t2 != t) fp_convert(t2, t);
    store_complex_part(c, 1, dest);
    local_address(dest);
    expect(')');
    result = c;
}

void cx_part_builtin(long part) {
    expect('(');
    expression(1);
    rvalue();
    long t = plain(result);
    if (!complex_type(t)) fail_frontend(DIAG_EXPECTED_COMPLEX_OPERAND);
    long out = complex_part(t);
    if (constant_context && constant_end == pc) {
        long double v = part ? complex_imag(t, constant_value) : complex_real(t, constant_value);
        long value;
        if (out == TY_FLOAT) value = fp_pack(TY_FLOAT, (float)v);
        else if (out == TY_DOUBLE) value = fp_pack(TY_DOUBLE, (double)v);
        else value = ext_pack(v);
        erase_code(constant_start);
        immediate(value);
        expect(')');
        result = out;
        lvalue = 0;
        return;
    }
    load_complex_part(t, part);
    expect(')');
    result = out;
    lvalue = 0;
}

void cx_conj_builtin(void) {
    expect('(');
    expression(1);
    rvalue();
    long t = plain(result);
    if (!complex_type(t)) fail_frontend(DIAG_EXPECTED_COMPLEX_OPERAND);
    if (constant_context && constant_end == pc) {
        long value = complex_pack(t, complex_real(t, constant_value), -complex_imag(t, constant_value));
        erase_code(constant_start);
        immediate(value);
        expect(')');
        result = t;
        lvalue = 0;
        return;
    }
    long src = reserve_frame(TY_LONG, 0);
    store_at(8, 1, src);
    long dest = reserve_frame(t, 0);
    long c = complex_part(t);
    frame_operand(0x8b48, 2, src);
    load_complex_part(t, 0);
    store_complex_part(t, 0, dest);
    frame_operand(0x8b48, 2, src);
    load_complex_part(t, 1);
    if (c == TY_FLOAT) {
        insn(0xf8ba0f);
        byte(31);
    } else if (c == TY_DOUBLE) {
        byte(0x48);
        insn(0xf8ba0f);
        byte(63);
    } else {
        ext_load(TY_EXT, 0);
        insn(0xe0d9);
        ext_spill();
    }
    store_complex_part(t, 1, dest);
    local_address(dest);
    expect(')');
    result = t;
    lvalue = 0;
    array_size = 0;
}

long atomic_target_type(long ptr) {
    if (ptr < TY_POINTER) fail_frontend(DIAG_ATOMIC_OPERATION_REQUIRES_A_POINTER);
    long t = plain(ptr - TY_POINTER);
    long w = width(t);
    if (!w || array_type(t) ||
        function_type(t) || t == TY_NULL || t == TY_VA)
        fail_frontend(DIAG_UNSUPPORTED_ATOMIC_OPERAND_TYPE);
    return t;
}

void lower_binary(long op, long lhs, long rhs);

/* Indirect expression values need a private copy of a single atomic load. */
void atomic_snapshot(long t) {
    if (atomic_indirect(t)) {
        long slot = reserve_frame(t, 0);
        store_at(width(t), 1, slot);
        local_address(slot);
    }
}

void atomic_operand(long t) {
    if (aggregate(t)) {
        rvalue();
        if (!compatible_type(t, result)) fail_frontend(DIAG_INCOMPATIBLE_AGGREGATE_ASSIGNMENT);
    } else convert(t);
    if (atomic_indirect(t)) load(width(t), 1);
}

void atomic_prefix(long w) {
    if (w == 8) byte(0x48);
    if (w == 2) byte(0x66);
}

/* Compare RAX with [RCX], replacing it with RSI on success. */
void atomic_cas(long w) {
    byte(0xf0);
    atomic_prefix(w);
    if (w == 1) byte(0x40);
    bytes(w == 1 ? 0x31b00f : 0x31b10f, 3);
}

void atomic_exchange_value(long w, long keep) {
    if (keep) insn(0xc28948);
    atomic_prefix(w);
    bytes(w == 1 ? 0x0186 : 0x0187, 2);
    if (keep) insn(0xd08948);
}

void atomic_floating_update(long t, long op, long post);

/* The address is on the stack and the RHS in RAX. Retry only the
 * arithmetic, never the evaluation of either source operand. */
void atomic_update(long t, long op, long post) {
    long rhs = result;
    if (t < TY_POINTER && (floating(t) || complex_type(t) || decimal_type(t) ||
                          floating(rhs) || complex_type(rhs) || decimal_type(rhs))) {
        atomic_floating_update(t, op, post);
        return;
    }
    if (atomic_indirect(t) || !width(rhs)) fail_frontend(DIAG_INVALID_ATOMIC_ARITHMETIC);
    long w = width(t);
    if (t >= TY_POINTER && (rhs >= TY_POINTER || floating(rhs) || (op != '+' && op != '-')))
        fail_frontend(DIAG_INVALID_ATOMIC_POINTER_ARITHMETIC);
    push();
    long loop = pc;
    insn(0x0824448b48);
    load_type(t);
    push();
    mov_rcx_rax();
    insn(0x0824448b48);
    lower_binary(op, t, rhs);
    convert(t);
    insn(0xc68948);
    pop(0x58);
    insn(0x08244c8b48);
    atomic_cas(w);
    patch(jump(0x850f), loop);
    pop(0x59);
    pop(0x59);
    if (!post) insn(0xf08948);
    result = t;
    lvalue = array_size = 0;
}

/* Masks describe bits participating in a value representation. */
int atomic_mask_types[4096];
long atomic_mask_addresses[4096];
long atomic_mask_count;

void atomic_mask_bits(long at, long bit, long count) {
    long i = 0;
    while (i < count) {
        long byte_at = at + (bit + i) / 8;
        data[byte_at] = (unsigned char)data[byte_at] | (1 << ((bit + i) % 8));
        i = i + 1;
    }
}

void atomic_mask_type(long t, long at) {
    t = plain(t);
    if (array_type(t)) {
        long item = element[t - TY_ARRAY];
        long i = 0;
        while (i < bound[t - TY_ARRAY]) {
            atomic_mask_type(item, at + i * width(item));
            i = i + 1;
        }
    } else if (aggregate(t)) {
        long m = aggregate_first[t - TY_AGGREGATE];
        while (m) {
            if (member_bits[m] && member_len[m]) atomic_mask_bits(at + member_offset[m], member_shift[m], member_bits[m]);
            else if (member_len[m] || aggregate(plain(member_type[m]))) {
                long count = member_array[m] ? member_array[m] : 1;
                long i = 0;
                while (i < count) {
                    atomic_mask_type(member_type[m], at + member_offset[m] + i * width(member_type[m]));
                    i = i + 1;
                }
            }
            m = member_next[m];
        }
    } else if (complex_type(t)) {
        long real = complex_part(t);
        atomic_mask_type(real, at);
        atomic_mask_type(real, at + width(real));
    } else {
        long bits = t == TY_EXT ? 80 : bitint(t) ? precision(t) : width(t) * 8;
        atomic_mask_bits(at, 0, bits);
    }
}

long atomic_value_mask(long t) {
    long i = 0;
    while (i < atomic_mask_count) {
        if (atomic_mask_types[i] == t) return atomic_mask_addresses[i];
        i = i + 1;
    }
    if (atomic_mask_count == 4096) fail_frontend(DIAG_ATOMIC_REPRESENTATION_MASK_CAPACITY_EXCEEDED);
    long size = width(t);
    long address = allocate(size, 1, 1);
    long offset = address - data_base;
    i = 0;
    while (i < size) {
        data[offset + i] = 0;
        i = i + 1;
    }
    atomic_mask_type(t, offset);
    long padding = 0;
    i = 0;
    while (i < size) {
        if ((unsigned char)data[offset + i] != 255) padding = 1;
        i = i + 1;
    }
    if (!padding) {
        dc = offset;
        address = 0;
    }
    atomic_mask_types[atomic_mask_count] = t;
    atomic_mask_addresses[atomic_mask_count] = address;
    atomic_mask_count = atomic_mask_count + 1;
    return address;
}

long atomic_needs_runtime(long t) {
    long n = width(t);
    return n > 8 || (n & (n - 1));
}

long atomic_generic_helpers[4];

char *atomic_generic_name(long op) {
    if (!op) return "__atomic_load";
    if (op == 1) return "__atomic_store";
    if (op == 2) return "__atomic_exchange";
    return "__atomic_compare_exchange";
}

long atomic_generic_symbol(long op) {
    long id = op == 8 ? 3 : op;
    if (atomic_generic_helpers[id]) return atomic_generic_helpers[id];
    char *name = atomic_generic_name(op);
    long at = source_size;
    long n = slen(name);
    if (n + 1 >= SOURCE_CAPACITY - at) fail_frontend(DIAG_SOURCE_CAPACITY_EXCEEDED);
    long i = 0;
    while (i < n) {
        source[source_size] = name[i];
        source_size = source_size + 1;
        i = i + 1;
    }
    source[source_size] = 0;
    source_size = source_size + 1;
    int params[6];
    params[0] = TY_ULONG;
    params[1] = TY_VOID + TY_POINTER;
    params[2] = TY_VOID + TY_POINTER;
    long count = op == 8 ? 6 : op == 2 ? 5 : 4;
    params[3] = count > 4 ? TY_VOID + TY_POINTER : TY_INT;
    params[4] = TY_INT;
    params[5] = TY_INT;
    long ret = op == 8 ? TY_BOOL : TY_VOID;
    long signature = intern_signature(ret, params, count, 0);
    long g = new_global(at, n, ret);
    g_kind[g] = GLOBAL_FUNCTION;
    g_signature[g] = signature;
    g_visible_unit[g] = 0;
    atomic_generic_helpers[id] = g;
    return g;
}

/* Generic libatomic ABI. All supported orderings use the stronger SC path. */
void atomic_generic_call(long op, long t, long ptr, long value, long expected, long out) {
    frame_operand(0x8b48, 2, ptr);
    insn(0xc68948);
    if (op == 8) {
        frame_operand(0x8b48, 2, expected);
        insn(0xc28948);
        local_address(value);
        insn(0xc18948);
    } else {
        local_address(op ? value : out);
        insn(0xc28948);
        if (op == 2) {
            local_address(out);
            insn(0xc18948);
        }
    }
    byte(0xbf);
    bytes(width(t), 4);
    if (op == 2 || op == 8) {
        insn(0xb841);
        bytes(5, 4);
        if (op == 8) {
            insn(0xb941);
            bytes(5, 4);
        }
    } else {
        byte(0xb9);
        bytes(5, 4);
    }
    long pad = depth & 1;
    if (pad) change_stack(8);
    relocation(4, atomic_generic_symbol(op), jump(0xe8));
    if (pad) change_stack(-8);
    if (op == 8) insn(0xc0b60f);
}

void atomic_generic_load(long t) {
    long ptr = reserve_frame(TY_LONG, 0);
    store_at(8, 1, ptr);
    long out = reserve_frame(t, 0);
    atomic_generic_call(0, t, ptr, 0, 0, out);
    local_address(out);
}

/* Preserve the by-value argument before entering the runtime operation. */
long atomic_generic_value(long t) {
    if (aggregate(t)) {
        rvalue();
        if (!compatible_type(t, result)) fail_frontend(DIAG_INCOMPATIBLE_AGGREGATE_ASSIGNMENT);
    } else convert(t);
    long value = reserve_frame(t, 0);
    copy_rax_to_frame(width(t), value);
    return value;
}

void read_exceptions(long slot);
void write_exceptions(long op);

/* Hold the floating environment across the CAS loop. Failed attempts must
 * not leak exceptions, while the successful attempt updates the caller's
 * environment after its original exception masks have been restored. */
void atomic_floating_update(long t, long op, long post) {
    long rhs = result;
    if (!width(rhs) || rhs >= TY_POINTER || aggregate(rhs) || rhs == TY_NULL || rhs == TY_VA)
        fail_frontend(DIAG_INVALID_ATOMIC_ARITHMETIC);
    long indirect = atomic_indirect(t);
    long runtime = atomic_needs_runtime(t);
    long right = reserve_frame(atomic_indirect(rhs) ? rhs : TY_LONG, 0);
    if (atomic_indirect(rhs)) copy_rax_to_frame(width(rhs), right);
    else store_at(8, 1, right);
    pop(0x58);
    long ptr = reserve_frame(TY_LONG, 0);
    store_at(8, 1, ptr);
    long old = reserve_frame(t, 0);
    long value = reserve_frame(t, 0);
    long expected = reserve_frame(TY_LONG, 0);
    local_address(old);
    store_at(8, 1, expected);
    if (runtime) atomic_generic_call(0, t, ptr, 0, 0, old);
    else {
        frame_operand(0x8b48, 2, ptr);
        load(width(t), 1);
        store_at(width(t), 1, old);
    }
    long env = reserve_frame(TY_LONG, 4);
    long held = reserve_frame(TY_INT, 0);
    long flags = reserve_frame(TY_INT, 0);
    local_address(env);
    insn(0x30d9); /* fnstenv [rax] also masks x87 exceptions */
    insn(0x1c58ae0f); /* stmxcsr [rax+28] */
    insn(0xe2db); /* fnclex */
    frame_operand(0x8b, 1, env + 28);
    byte(0x25);
    bytes(-64, 4);
    byte(0x0d);
    bytes(0x1f80, 4);
    store_at(4, 1, held);
    insn(0x95ae0f); /* ldmxcsr [rbp+held] */
    bytes(held, 4);
    long loop = pc;
    local_address(old);
    if (!indirect) load_type(t);
    push();
    if (atomic_indirect(rhs)) local_address(right);
    else frame_operand(0x8b48, 2, right);
    pop(0x59);
    lower_binary(op, t, rhs);
    convert(t);
    if (indirect) copy_rax_to_frame(width(t), value);
    else store_at(width(t), 1, value);
    if (runtime) {
        atomic_generic_call(8, t, ptr, value, expected, 0);
        insn(0xc085);
    } else {
        if (indirect) load(width(t), 1);
        insn(0xc68948);
        local_address(old);
        load(width(t), 1);
        push();
        frame_operand(0x8b48, 2, ptr);
        mov_rcx_rax();
        pop(0x58);
        atomic_cas(width(t));
    }
    long done = jump(runtime ? 0x850f : 0x840f);
    if (!runtime) store_at(width(t), 1, old);
    insn(0xe2db);
    insn(0x95ae0f);
    bytes(held, 4);
    patch(jump(0xe9), loop);
    patch(done, pc);
    read_exceptions(flags);
    insn(0xc189);
    local_address(env);
    insn(0x20d9); /* fldenv [rax] */
    insn(0x1c50ae0f); /* ldmxcsr [rax+28] */
    write_exceptions(2);
    local_address(post ? old : value);
    if (!indirect) load_type(t);
    result = t;
    lvalue = array_size = 0;
}

/* Compare values first, then use an exact representation CAS. If another
 * thread only changes padding, retry against the newly observed bytes. */
void atomic_value_cas(long t, long ptr, long value, long expected, long mask) {
    long observed = reserve_frame(t, 0);
    long observed_ptr = reserve_frame(TY_LONG, 0);
    local_address(observed);
    store_at(8, 1, observed_ptr);
    atomic_generic_call(0, t, ptr, 0, 0, observed);
    long compare = pc;
    object_address(data_base - mask - 1, mask);
    insn(0xc08949); /* r8 = mask */
    local_address(observed);
    insn(0xc28948);
    frame_operand(0x8b48, 2, expected);
    insn(0xc78948);
    insn(0xf631);
    long loop = pc;
    insn(0x32048a); /* al = observed[rsi] */
    insn(0x370432); /* al ^= expected[rsi] */
    insn(0x30048441); /* test al, mask[rsi] */
    long mismatch = jump(0x850f);
    insn(0xc6ff48);
    insn(0xfe8148);
    bytes(width(t), 4);
    patch(jump(0x820f), loop);
    atomic_generic_call(8, t, ptr, value, observed_ptr, 0);
    insn(0xc085);
    long success = jump(0x850f);
    patch(jump(0xe9), compare);
    patch(mismatch, pc);
    local_address(observed);
    push();
    frame_operand(0x8b48, 2, expected);
    mov_rcx_rax();
    pop(0x58);
    copy_object(width(t));
    immediate(0);
    long end = jump(0xe9);
    patch(success, pc);
    immediate(1);
    patch(end, pc);
}

long atomic_order_was_constant;

long validate_memory_order(long v, long kind) {
    if (v < 0 || v > 5) fail_frontend(DIAG_INVALID_MEMORY_ORDER);
    if (kind == 0 && (v == 3 || v == 4))
        fail_frontend(DIAG_INVALID_MEMORY_ORDER_FOR_ATOMIC_LOAD);
    if (kind == 1 && (v == 1 || v == 2 || v == 4))
        fail_frontend(DIAG_INVALID_MEMORY_ORDER_FOR_ATOMIC_STORE);
    if (kind == 3 && (v == 3 || v == 4))
        fail_frontend(DIAG_INVALID_MEMORY_ORDER_FOR_COMPARE_EXCHANGE_FAILURE);
    return v;
}

long atomic_memory_order_expr(long kind) {
    long mark[8];
    mark_output(mark);
    expression(1);
    rvalue();
    if (!width(result) || result >= TY_POINTER || aggregate(result) ||
        floating(result) || complex_type(result) || decimal_type(result) ||
        result == TY_NULL || result == TY_VA)
        fail_frontend(DIAG_INVALID_MEMORY_ORDER);
    atomic_order_was_constant = 1;
    if (constant_end == pc && constant_start == mark[0]) {
        long v = validate_memory_order(constant_value, kind);
        discard_output(mark);
        return v;
    }
    atomic_order_was_constant = 0;
    return 5;
}

void atomic_order_check_builtin(void) {
    expect('(');
    long order = atomic_memory_order_expr(2);
    long was_constant = atomic_order_was_constant;
    expect(',');
    long kind = integer_constant();
    expect(')');
    if (was_constant) validate_memory_order(order, kind);
    immediate(1);
    result = TY_INT;
    lvalue = 0;
    register_lvalue = 0;
    array_size = 0;
}

void atomic_generic_builtin(long op, long t) {
    if (op >= 3 && op <= 7) fail_frontend(DIAG_INVALID_ATOMIC_ARITHMETIC);
    long ptr = reserve_frame(TY_LONG, 0);
    store_at(8, 1, ptr);
    if (!op) {
        expect(')');
        long out = reserve_frame(t, 0);
        atomic_generic_call(0, t, ptr, 0, 0, out);
        local_address(out);
        result = t;
    } else {
        expect(',');
        expression(1);
        long expected = 0;
        if (op == 8) {
            rvalue();
            if (result < TY_POINTER || !compatible_type(plain(result - TY_POINTER), t))
                fail_frontend(DIAG_INCOMPATIBLE_ATOMIC_EXPECTED_POINTER);
            if (qualifiers(result - TY_POINTER) & 1) fail_frontend(DIAG_MODIFICATION_OF_CONST_OBJECT);
            expected = reserve_frame(TY_LONG, 0);
            store_at(8, 1, expected);
            expect(',');
            expression(1);
        }
        long value = atomic_generic_value(t);
        expect(')');
        long out = op == 2 ? reserve_frame(t, 0) : 0;
        long mask = op == 8 ? atomic_value_mask(t) : 0;
        if (mask) atomic_value_cas(t, ptr, value, expected, mask);
        else atomic_generic_call(op, t, ptr, value, expected, out);
        if (op == 2) local_address(out);
        result = op == 8 ? TY_BOOL : op == 1 ? TY_VOID : t;
    }
    lvalue = array_size = 0;
}

void atomic_builtin(long op) {
    expect('(');
    if (op == 9) {
        expect(')');
        insn(0xf0ae0f);
        result = TY_VOID;
        lvalue = array_size = 0;
        return;
    }
    expression(1);
    rvalue();
    if (op == 10) {
        if (result < TY_POINTER) fail_frontend(DIAG_ATOMIC_OPERATION_REQUIRES_A_POINTER);
        long size = width(result - TY_POINTER);
        expect(')');
        immediate(size > 0 && size <= 8 && !(size & (size - 1)));
        result = TY_BOOL;
        return;
    }
    long t = atomic_target_type(result);
    if (op && (qualifiers(result - TY_POINTER) & 1)) fail_frontend(DIAG_MODIFICATION_OF_CONST_OBJECT);
    long w = width(t);
    if (atomic_needs_runtime(t)) { atomic_generic_builtin(op, t); return; }
    if (!op) {
        expect(')');
        if (atomic_indirect(t)) {
            load(w, 1);
            atomic_snapshot(t);
        } else load_type(t);
        result = t;
        return;
    }
    if (op >= 3 && op <= 7 && atomic_indirect(t)) fail_frontend(DIAG_INVALID_ATOMIC_ARITHMETIC);
    push();
    expect(',');
    expression(1);
    if (op == 8) {
        rvalue();
        if (result < TY_POINTER) fail_frontend(DIAG_ATOMIC_COMPARE_EXCHANGE_REQUIRES_A_POINTER);
        if (result - TY_POINTER != t) fail_frontend(DIAG_INCOMPATIBLE_ATOMIC_EXPECTED_POINTER);
        push();
        expect(',');
        expression(1);
        atomic_operand(t);
        insn(0xc68948);
        pop(0x5f);
        pop(0x59);
        insn(0xf88948);
        load(w, 1);
        long mask = atomic_value_mask(t);
        if (mask) {
            long again = pc;
            atomic_cas(w);
            long success = jump(0x840f);
            push();
            insn(0xf88948);
            load(w, 1);
            insn(0xc28948);
            pop(0x58);
            insn(0xc23148);
            unsigned long bits = 0;
            long i = 0;
            while (i < w) {
                bits = bits | ((unsigned long)(unsigned char)data[mask - data_base + i] << (i * 8));
                i = i + 1;
            }
            insn(0xb849);
            bytes(bits, 8);
            insn(0xc2214c);
            insn(0xd28548);
            patch(jump(0x840f), again);
            insn(0xf98948);
            store(w);
            immediate(0);
            long end = jump(0xe9);
            patch(success, pc);
            immediate(1);
            patch(end, pc);
        } else {
            atomic_cas(w);
            insn(0xc2940f);
            long success = jump(0x840f);
            insn(0xf98948);
            store(w);
            patch(success, pc);
            insn(0xc2b60f);
        }
        result = TY_BOOL;
    } else if (op <= 2) {
        atomic_operand(t);
        pop(0x59);
        atomic_exchange_value(w, 0);
        if (op == 2) {
            if (atomic_indirect(t)) atomic_snapshot(t);
            else normalize_type(t);
        }
        result = op == 1 ? TY_VOID : t;
    } else if (op <= 4) {
        if (floating(t)) fail_frontend(DIAG_ATOMIC_FETCH_ADD_REQUIRES_AN_INTEGER_OR_POINTER);
        if (t >= TY_POINTER) {
            rvalue();
            if (!width(result) || result >= TY_POINTER || floating(result) ||
                complex_type(result) || decimal_type(result) || aggregate(result) ||
                result == TY_NULL || result == TY_VA)
                fail_frontend(DIAG_ATOMIC_POINTER_ARITHMETIC_REQUIRES_AN_INTEGER);
            convert(TY_LONG);
        } else convert(t);
        pop(0x59);
        if (op == 4) insn(0xd8f748);
        byte(0xf0);
        atomic_prefix(w);
        bytes(w == 1 ? 0x01c00f : 0x01c10f, 3);
        normalize_type(t);
        result = t;
    } else {
        if (floating(t) || t >= TY_POINTER) fail_frontend(DIAG_ATOMIC_BITWISE_OPERATION_REQUIRES_AN_INTEGER);
        convert(t);
        atomic_update(t, op == 5 ? '&' : op == 6 ? '|' : '^', 1);
    }
    expect(')');
    lvalue = array_size = 0;
}

/* Use both floating units so scalar SSE and extended x87 agree. */
void fenv_round(long set) {
    long invalid = 0;
    if (set) {
        expression(1);
        convert(TY_INT);
        insn(0xc189);
        byte(0x25);
        insn(0xfffff3ff);
        insn(0xc085);
        invalid = jump(0x850f);
    }
    expect(')');
    long slot = reserve_frame(TY_LONG, 0);
    insn(0xbdd9); /* fnstcw [rbp+disp32] */
    bytes(slot, 4);
    frame_operand(0xb70f, 2, slot);
    if (set) {
        byte(0x25);
        bytes(0xf3ff, 4);
        insn(0xc809);
        store_at(2, 1, slot);
        insn(0xadd9); /* fldcw */
        bytes(slot, 4);
        insn(0x9dae0f); /* stmxcsr */
        bytes(slot + 4, 4);
        frame_operand(0x8b, 1, slot + 4);
        byte(0x25);
        insn(0xffff9fff);
        insn(0x03e1c1);
        insn(0xc809);
        store_at(4, 1, slot + 4);
        insn(0x95ae0f); /* ldmxcsr */
        bytes(slot + 4, 4);
        immediate(0);
        long done = jump(0xe9);
        patch(invalid, pc);
        immediate(1);
        patch(done, pc);
    } else {
        byte(0x25);
        bytes(0xc00, 4);
    }
    result = TY_INT;
    lvalue = array_size = 0;
}

/* The standard flags occupy the same low bits in x87 SW and MXCSR. */
void read_exceptions(long slot) {
    insn(0xe0df); /* fnstsw ax */
    insn(0x9dae0f);
    bytes(slot, 4);
    frame_operand(0x0b, 1, slot);
    insn(0x3de083);
}

/* ECX selects the flags. Keep non-raising writes in MXCSR so that
 * restoring the x87 environment cannot introduce a pending trap. */
void write_exceptions(long op) {
    change_stack(32);
    insn(0x2434d9); /* fnstenv [rsp] */
    insn(0x1c245cae0f);
    if (op == 2) insn(0x04244c0966); /* or [rsp+4],cx */
    else if (op == 6) insn(0x1c244c09);
    else {
        if (op == 4) {
            insn(0x02b70f); /* movzx eax,word [rdx] */
            insn(0xc821);
        }
        insn(0xd1f7);
        insn(0x04244c2166);
        insn(0x1c244c21);
        if (op == 4) insn(0x1c244409);
    }
    insn(0x2424d9); /* fldenv [rsp] */
    insn(0x1c2454ae0f);
    change_stack(-32);
    if (op == 2) byte(0x9b);
}

void fenv_flags(long op) {
    long flag = op >= 3 && op <= 5;
    if (flag) {
        expression(1);
        rvalue();
        if (result < TY_POINTER || plain(result - TY_POINTER) != TY_USHORT)
            fail_frontend(DIAG_EXPECTED_A_POINTER_TO_FEXCEPT_T);
        if (op == 3 && (qualifiers(result - TY_POINTER) & 1))
            fail_frontend(DIAG_FLOATING_EXCEPTION_DESTINATION_IS_CONST);
        push();
        expect(',');
    }
    expression(1);
    convert(TY_INT);
    expect(')');
    if (flag) pop(0x5a);
    insn(0x3de083);
    insn(0xc189);
    if (op == 0 || op == 3 || op == 5) {
        if (op == 5) insn(0x02b70f);
        else read_exceptions(reserve_frame(TY_INT, 0));
        insn(0xc821);
        if (op == 3) insn(0x028966);
    } else write_exceptions(op);
    if (op != 0 && op != 5) immediate(0);
    result = TY_INT;
    lvalue = array_size = 0;
}

void fenv_builtin(void) {
    expect('(');
    long op = number;
    if (token != NUM || op < 0 || op > 14) fail_frontend(DIAG_INVALID_FLOATING_ENVIRONMENT_OPERATION);
    next();
    if (op != 13) expect(',');
    if (op >= 13) {
        fenv_round(op == 14);
        return;
    }
    if (op < 7) {
        fenv_flags(op);
        return;
    }
    op = op - 7;
    expression(1);
    rvalue();
    long t = plain(result - TY_POINTER);
    long i = t - TY_AGGREGATE;
    if (!aggregate(t) || width(t) != (op >= 4 ? 8 : 32) ||
        !named(aggregate_name[i], aggregate_name_len[i], op >= 4 ? "__atom_mode" : "__atom_environment"))
        fail(op >= 4 ? "expected a pointer to femode_t" : "expected a pointer to fenv_t");
    if (!(op & 1) && (qualifiers(result - TY_POINTER) & 1))
        fail_frontend(DIAG_FLOATING_ENVIRONMENT_DESTINATION_IS_CONST);
    expect(')');
    long slot = reserve_frame(TY_LONG, 0);
    if (op == 4) {
        insn(0x38d9); /* fnstcw [rax] */
        insn(0x0458ae0f);
    } else if (op == 5) {
        insn(0xfff88348);
        long defaults = jump(0x840f);
        insn(0x28d9); /* fldcw [rax] */
        insn(0x04408b);
        long merge = jump(0xe9);
        patch(defaults, pc);
        immediate(0x37f);
        store_at(2, 1, slot);
        insn(0xadd9);
        bytes(slot, 4);
        immediate(0x1f80);
        patch(merge, pc);
        insn(0xc0e083);
        insn(0x9dae0f);
        bytes(slot, 4);
        insn(0xa583);
        bytes(slot, 4);
        byte(63);
        frame_operand(0x09, 1, slot);
        insn(0x95ae0f);
        bytes(slot, 4);
    } else if (op & 1) {
        if (op == 3) {
            push();
            read_exceptions(slot);
            insn(0xc189);
            pop(0x58);
        }
        insn(0xfff88348);
        long defaults = jump(0x840f);
        insn(0x20d9); /* fldenv [rax] */
        insn(0x1c50ae0f); /* ldmxcsr [rax+28] */
        long done = jump(0xe9);
        patch(defaults, pc);
        insn(0xe3db); /* fninit */
        immediate(0x1f80);
        store_at(4, 1, slot);
        insn(0x95ae0f);
        bytes(slot, 4);
        patch(done, pc);
        if (op == 3) write_exceptions(2);
    } else {
        insn(0x30d9); /* fnstenv [rax], masks x87 exceptions */
        insn(0x1c58ae0f); /* stmxcsr [rax+28] */
        if (!op) insn(0x20d9); /* restore original masks */
        else {
            insn(0xe2db); /* fnclex */
            insn(0x1c488b);
            insn(0xe181);
            insn(0xffffffc0);
            insn(0xc981);
            bytes(0x1f80, 4);
            insn(0xc889);
            store_at(4, 1, slot);
            insn(0x95ae0f);
            bytes(slot, 4);
        }
    }
    immediate(0);
    result = TY_INT;
    lvalue = array_size = 0;
}

void global_address(long g) {
    if (g_tls[g] || g_tls_decl[g]) {
        byte(0x64);
        byte(0x48);
        insn(0x25048b);
        bytes(0, 4);
        insn(0x0548);
        long site = pc;
        bytes(0, 4);
        relocation(23, g, site);
    } else object_address(g, g_address[g]);
}

unsigned long data_word(long at, long n) {
    unsigned long v = 0;
    while (n) {
        n = n - 1;
        v = (v << 8) | (data[at - data_base + n] & 255);
    }
    return v;
}

long object_value(long t, long at) {
    if (aggregate(t)) return at;
    if (complex_type(t)) {
        long c = complex_part(t);
        long re = object_value(c, at);
        long im = object_value(c, at + width(c));
        return complex_pack(t, ext_value(c, re), ext_value(c, im));
    }
    long n = width(t);
    long v = data_word(at, n > 8 ? 8 : n);
    if (decimal_type(t)) return decimal_const_store(n > 8 ? data_word(at + 8, 8) : 0, v);
    if (t == TY_EXT) {
        long e = ext_slot();
        extended[e].words[0] = v;
        extended[e].words[1] = data_word(at + 8, 2);
        return e;
    }
    if (floating(t) || t >= TY_POINTER || t == TY_NULL) return v;
    if (n > 8 || !n) fail_frontend(DIAG_UNSUPPORTED_CONSTEXPR_MEMBER_TYPE);
    return narrow_bits(t, v);
}

void constant_object(long at) {
    const_value = object_value(plain(result), at);
    lvalue = 2;
}

long auto_name;
long auto_length;

long function_name_symbol;

long expression_global(long p, long n) {
    if (!active_function || !named(p, n, "__func__")) return global(p, n);
    if (!function_name_symbol) {
        long name = append_internal_name();
        long g = new_global(name, synthetic_length, qualify(TY_CHAR, 1));
        g_kind[g] = GLOBAL_ARRAY;
        g_static[g] = 1;
        g_visible_unit[g] = 0;
        g_size[g] = g_len[active_function] + 1;
        function_name_symbol = g;
    }
    return function_name_symbol;
}

long checked_integer_type(long t) {
    t = plain(t);
    return t == TY_CHAR || t == TY_INT || t == TY_LONG ||
        (t >= TY_UCHAR && t <= TY_ULLONG);
}

long checked_operand(void) {
    expression(2);
    rvalue();
    if (!checked_integer_type(result)) fail_frontend(DIAG_CHECKED_ARITHMETIC_REQUIRES_INTEGER_OPERANDS);
    normalize_type(result);
    push();
    expect(',');
    return unsigned_type(result);
}

void checked_arithmetic(long op) {
    expect('(');
    long left_unsigned = checked_operand();
    long right_unsigned = checked_operand();
    expression(2);
    rvalue();
    if (result < TY_POINTER) fail_frontend(DIAG_CHECKED_ARITHMETIC_REQUIRES_A_RESULT_POINTER);
    long t = result - TY_POINTER;
    if (!checked_integer_type(t) || (qualifiers(t) & 9))
        fail_frontend(DIAG_CHECKED_ARITHMETIC_REQUIRES_A_MODIFIABLE_INTEGER_RESULT);
    expect(')');

    /* Keep the destination in rdi and compute the exact result in rdx:rax. */
    insn(0xc78948); /* mov rdi, rax */
    pop(0x59);
    pop(0x58);
    if (left_unsigned) insn(0xd231); /* xor edx, edx */
    else insn(0x9948); /* cqo */
    if (right_unsigned) insn(0xc03145); /* xor r8d, r8d */
    else {
        insn(0xc88949); /* mov r8, rcx */
        insn(0x3ff8c149); /* sar r8, 63 */
    }
    if (op == '*') {
        /* Correct unsigned MUL's high word for sign-extended operands. */
        insn(0xc02149); /* and r8, rax */
        insn(0xca2148); /* and rdx, rcx */
        insn(0xd00149); /* add r8, rdx */
        insn(0xe1f748); /* mul rcx */
        insn(0xc2294c); /* sub rdx, r8 */
    } else if (op == '+') {
        insn(0xc80148); /* add rax, rcx */
        insn(0xc2114c); /* adc rdx, r8 */
    } else {
        insn(0xc82948); /* sub rax, rcx */
        insn(0xc2194c); /* sbb rdx, r8 */
    }
    insn(0xc08949); /* mov r8, rax */
    normalize_type(t);
    insn(0xf98948); /* mov rcx, rdi */
    store(width(t));
    if (!unsigned_type(t)) {
        insn(0xc18948); /* mov rcx, rax */
        insn(0x3ff9c148); /* sar rcx, 63 */
        insn(0xca3148); /* xor rdx, rcx */
    }
    insn(0xc0314c); /* xor rax, r8 */
    insn(0xd00948); /* or rax, rdx */
    condition(0x95);
    result = TY_BOOL;
    lvalue = array_size = 0;
}

void primary(void) {
    if (auto_length && token == ID && same(start, length, auto_name, auto_length))
        fail_frontend(DIAG_AUTO_OBJECT_REFERENCED_IN_ITS_INITIALIZER);
    lvalue = 0;
    register_lvalue = 0;
    array_size = 0;
    long builtin = builtin_expression_id();
    if (builtin) {
        next();
        if (builtin <= 4) va_builtin(builtin - 1);
        else if (builtin == 5) offset_expression();
        else if (builtin == 6) builtin_complex();
        else if (builtin <= PUBLIC_BUILTIN_COUNT) checked_arithmetic("+-*"[builtin - 7]);
        else if (builtin <= BUILTIN_ATOMIC_LAST) atomic_builtin(builtin - PUBLIC_BUILTIN_COUNT - 1);
        else if (builtin == BUILTIN_FENV) fenv_builtin();
        else if (builtin == BUILTIN_ATOMIC_ORDER) atomic_order_check_builtin();
        else if (builtin <= BUILTIN_COMPLEX_IMAG) cx_part_builtin(builtin - BUILTIN_COMPLEX_REAL);
        else cx_conj_builtin();
    } else if (keyword("_Generic")) generic_selection();
    else if (keyword("nullptr")) {
        immediate(0);
        result = TY_NULL;
    } else if (word("true") || word("false")) {
        immediate(word("true"));
        next();
        result = TY_BOOL;
    } else if (token == NUM) {
        result = literal_type;
        if (decimal_type(result)) {
            long ct = result;
            if (constant_context) {
                immediate(decimal_const_store((unsigned long)decimal_hi, (unsigned long)decimal_lo));
            } else {
                long address = allocate(width(ct), alignment(ct), 1);
                if (ct == TY_DEC32) put(data, address - data_base, decimal_lo, 4);
                else if (ct == TY_DEC64) put(data, address - data_base, decimal_lo, 8);
                else {
                    put(data, address - data_base, decimal_lo, 8);
                    put(data, address - data_base + 8, decimal_hi, 8);
                }
                object_address(data_base - address - 1, address);
            }
        } else if (complex_type(result)) {
            long ct = result;
            long comp = complex_part(ct);
            if (constant_context) {
                long double imag;
                if (comp == TY_EXT) {
                    long e = ext_slot();
                    extended[e].words[0] = number;
                    extended[e].words[1] = ext_sign_exp;
                    imag = extended[e].value;
                } else imag = fp_value(comp, number);
                immediate(complex_pack(ct, 0.0L, imag));
            } else {
                long address = allocate(width(ct), alignment(ct), 1);
                long k = 0;
                while (k < width(ct)) {
                    data[address - data_base + k] = 0;
                    k = k + 1;
                }
                if (comp == TY_EXT) {
                    put(data, address - data_base + 16, number, 8);
                    put(data, address - data_base + 24, ext_sign_exp, 2);
                } else if (comp == TY_FLOAT) {
                    put(data, address - data_base + 4, number, 4);
                } else {
                    put(data, address - data_base + 8, number, 8);
                }
                object_address(data_base - address - 1, address);
            }
        } else if (result == TY_EXT && !constant_context) {
            long address = allocate(16, 16, 1);
            put(data, address - data_base, number, 8);
            put(data, address - data_base + 8, ext_sign_exp, 2);
            object_address(data_base - address - 1, address);
        } else {
            if (result == TY_EXT) {
                long i = ext_slot();
                extended[i].words[0] = number;
                extended[i].words[1] = ext_sign_exp;
                number = i;
            }
            immediate(number);
        }
        next();
    } else if (token == STR) {
        long offset = string_data();
        array_size = dc - offset;
        long address = data_base + merge_literal(offset);
        object_address(data_base - address - 1, address);
        result = string_type + TY_POINTER;
    } else if (token == ID) {
        long p = start;
        long n = length;
        long l = local(p, n);
        long g = 0;
        long local_backing = l && l_global[l] ? l : 0;
        if (l && l_global[l]) {
            g = l_global[l];
            l = 0;
        } else if (!l) g = expression_global(p, n);
        if (!l && !local_backing && g && g != function_name_symbol && g_static[g] && active_function)
            g_inline_violation[active_function] = 1;
        if (!l && auto_pos >= 0 && (g_attributes[g] & 4)) diagnostic("warning: deprecated declaration");
        long syscall_name = named(p, n, "syscall");
        next();
        if (!l && (syscall_name || (g && g_kind[g] == GLOBAL_FUNCTION)) && accept('(')) {
            long discarded = discarded_call == p && (g_attributes[g] & 8);
            call(g, syscall_name, local_backing ? l_type[local_backing] : g_source_signature[g]);
            if (discarded && token == ';') diagnostic("warning: discarded nodiscard result");
        } else if (!l && g && g_kind[g] == GLOBAL_FUNCTION) {
            function_address(g);
            result = local_backing ? l_type[local_backing] : g_source_signature[g];
        } else if (l && l_array[l] == -2) {
            result = l_type[l];
            immediate(l_value[l]);
        } else if (!l && g && g_kind[g] == GLOBAL_ENUMERATOR) {
            result = g_type[g];
            immediate(g_value[g]);
        } else if (l && l_array[l] != -1) {
            const_address = pc;
            const_fix = fix_count;
            local_address(l_offset[l]);
            result = l_type[l];
            register_lvalue = l_register[l] ? 1 : 0;
            lvalue = !l_array[l];
            if (l_const[l] && (constant_context || !aggregate(plain(result)))) {
                lvalue = 2;
                const_value = l_value[l];
            }
            if (!lvalue) {
                if (l_array[l] < -2) {
                    load(8, 0);
                    array_size = l_array[l] == -3 ? -1 : l_array[l] - 1048576;
                } else array_size = l_array[l] * width(result);
                result = result + TY_POINTER;
            }
        } else if (!l && g && (g_kind[g] == GLOBAL_OBJECT || g_kind[g] == GLOBAL_ARRAY)) {
            const_address = pc;
            const_fix = fix_count;
            global_address(g);
            result = local_backing ? l_type[local_backing] : g_source_type[g];
            lvalue = g_kind[g] == GLOBAL_OBJECT;
            if (g_const[g] && (constant_context || !aggregate(plain(result)))) {
                lvalue = 2;
                const_value = g_value[g];
            }
            if (!lvalue) {
                long count = local_backing ? l_array[local_backing] : g_declared_count[g];
                array_size = count > 0 ? count * width(result) : -1048576;
                result = result + TY_POINTER;
            }
        } else {
            fail_frontend(DIAG_UNDECLARED_OBJECT_OR_UNSUPPORTED_FUNCTION_VALUE);
        }
    } else {
        fail_frontend(DIAG_EXPECTED_AN_EXPRESSION);
    }
}

void increment(long op, long post) {
    if (qualifiers(result) & 1) fail_frontend(DIAG_MODIFICATION_OF_CONST_OBJECT);
    long atomic = qualifiers(result) & 8;
    result = plain(result);
    long field = lvalue > 2 ? lvalue - 2 : 0;
    if ((!field && lvalue != 1) || result == TY_NULL || aggregate(result))
        fail_frontend(DIAG_INCREMENT_REQUIRES_A_MODIFIABLE_ARITHMETIC_LVALUE);
    if (atomic) {
        long t = atomic_target_type(result + TY_POINTER);
        push();
        immediate(1);
        result = TY_INT;
        lvalue = 0;
        atomic_update(t, op == INC ? '+' : '-', post);
        return;
    }
    if (complex_type(result)) {
        long t = result;
        long obj = reserve_frame(TY_LONG, 0);
        store_at(8, 1, obj);
        long old = 0;
        if (post) {
            old = reserve_frame(t, 0);
            copy_rax_to_frame(width(t), old);
        }
        frame_operand(0x8b48, 2, obj);
        mov_rcx_rax();
        immediate(1);
        complex_binary(op == INC ? '+' : '-', t, TY_INT);
        byte(0x50);
        frame_operand(0x8b48, 2, obj);
        mov_rcx_rax();
        byte(0x58);
        copy_object(width(t));
        if (post) local_address(old);
        lvalue = 0;
        array_size = 0;
        return;
    }
    if (decimal_type(result)) {
        long t = result;
        long obj = reserve_frame(TY_LONG, 0);
        store_at(8, 1, obj);
        long old = 0;
        if (post) {
            old = reserve_frame(t, 0);
            copy_rax_to_frame(width(t), old);
        }
        frame_operand(0x8b48, 2, obj);
        mov_rdi_rax();
        mov_rsi_rax();
        dec_call(dec_inc_id(decimal_kind(t), op == DEC));
        if (post) local_address(old);
        else frame_operand(0x8b48, 2, obj);
        result = t;
        lvalue = 0;
        array_size = 0;
        return;
    }
    if (floating(result)) {
        long t = result;
        insn(0xc18948);
        if (t == TY_EXT) {
            ext_load(t, 0);
            if (post) {
                insn(0xc0d9);
                ext_spill();
            }
            insn(0xe8d9);
            bytes(op == INC ? 0xc1de : 0xe9de, 2);
            insn(0x39db);
            lvalue = 0;
            return;
        }
        load_type(t);
        if (post) insn(0xc28948);
        fp_bits(t, 0, 0xc0);
        immediate(1);
        fp_input(TY_INT, t, 1, 0);
        byte(fp_prefix(t));
        bytes(op == INC ? 0xc1580f : 0xc15c0f, 3);
        fp_bits(t, 1, 0xc0);
        store(width(t));
        if (post) insn(0xd08948);
        lvalue = 0;
        return;
    }
    long amount = 1;
    if (result >= TY_POINTER) amount = stride(result - TY_POINTER);
    long dynamic = amount < 0;
    if (!amount) fail_frontend(DIAG_ARITHMETIC_ON_VOID_POINTER);
    if (op == DEC) amount = -amount;
    insn(0xc18948);
    if (field) read_field(field);
    else load_type(result);
    if (post) insn(0xc28948);
    if (dynamic) {
        bytes(0xbe, 1); /* esi = 1 */
        bytes(1, 4);
        scale_index(6, stride(result - TY_POINTER));
        bytes(op == INC ? 0xf00148 : 0xf02948, 3);
    } else if (amount >= -128 && amount <= 127) {
        insn(0xc08348);
        byte(amount);
    } else {
        insn(0x0548);
        bytes(amount, 4);
    }
    if (scalar_base(result) == TY_BOOL) {
        boolean_value();
    } else normalize_type(result);
    if (field) write_field(field);
    else store(width(result));
    if (post) insn(0xd08948);
    lvalue = 0;
}

/* Keep unnamed containers in the layout for braced initializers. */
long lookup_member(long t, long p, long n) {
    long m = aggregate_first[t - TY_AGGREGATE];
    while (m) {
        if (!member_len[m]) {
            long inner = lookup_member(plain(member_type[m]), p, n);
            if (inner) return inner;
        } else if (same(p, n, member_name[m], member_len[m])) return m;
        m = member_next[m];
    }
    return 0;
}

void check_member(long t, long m) {
    if (member_len[m]) {
        if (lookup_member(t, member_name[m], member_len[m])) fail_frontend(DIAG_DUPLICATE_MEMBER_NAME);
    } else {
        long child = aggregate_first[plain(member_type[m]) - TY_AGGREGATE];
        while (child) {
            check_member(t, child);
            child = member_next[child];
        }
    }
}

long field_offset(long t, long m) {
    long offset = member_offset[m];
    while (member_owner[m] != t) {
        m = anonymous_parent[member_owner[m] - TY_AGGREGATE];
        offset = offset + member_offset[m];
    }
    return offset;
}

void offset_expression(void) {
    expect('(');
    long t = type();
    expect(',');
    long offset = 0;
    do {
        t = plain(t);
        if (!aggregate(t) || token != ID) fail_frontend(DIAG_EXPECTED_OFFSETOF_MEMBER);
        long m = lookup_member(t, start, length);
        if (!m) fail_frontend(DIAG_UNKNOWN_MEMBER);
        next();
        if (member_bits[m]) fail_frontend(DIAG_OFFSETOF_APPLIED_TO_BIT_FIELD);
        offset = offset + field_offset(t, m);
        t = member_type[m];
        long indexed = member_array[m];
        while (accept('[')) {
            if (!indexed) fail_frontend(DIAG_OFFSETOF_INDEX_REQUIRES_AN_ARRAY);
            long i = integer_constant();
            if (i < 0 || i > 1048576) fail_frontend(DIAG_INVALID_OFFSETOF_INDEX);
            offset = offset + width(t) * i;
            expect(']');
            indexed = array_type(t);
            if (indexed) t = element[t - TY_ARRAY];
        }
        if (indexed && token == '.') fail_frontend(DIAG_EXPECTED_ARRAY_INDEX);
    } while (accept('.'));
    expect(')');
    immediate(offset);
    result = TY_ULONG;
}

long next_field(long t, long m) {
    while (1) {
        long owner = member_owner[m];
        if (!aggregate_union[owner - TY_AGGREGATE] && member_next[m]) return member_next[m];
        if (owner == t) return 0;
        m = anonymous_parent[owner - TY_AGGREGATE];
    }
}

void select_union(long at, long m) {
    if (union_count == 16384) fail_frontend(DIAG_CONSTEXPR_UNION_CAPACITY_EXCEEDED);
    union_at[union_count] = at;
    union_field[union_count] = m;
    union_count = union_count + 1;
}

/* Walk through anonymous parents too. An empty initializer selects the
 * first named member. On a read, retain an ordinary lvalue for sizeof. */
long union_path(long base, long m, long at, long write) {
    for (;;) {
        long owner = member_owner[m];
        at = at - member_offset[m];
        if (aggregate_union[owner - TY_AGGREGATE]) {
            if (write) select_union(at, m);
            else {
                long i = union_count;
                while (i && (union_at[i-1] != at || member_owner[union_field[i-1]] != owner))
                    i = i - 1;
                long active = i ? union_field[i-1] : aggregate_first[owner - TY_AGGREGATE];
                if (m != active) return 0;
            }
        }
        if (owner == base) return 1;
        m = anonymous_parent[owner - TY_AGGREGATE];
    }
}

void member_access(long arrow) {
    long base = result;
    long addressable = lvalue;
    if (arrow) {
        rvalue();
        base = result - TY_POINTER;
        addressable = 1;
    }
    long q = qualifiers(base);
    if (q & 8) fail_frontend(DIAG_MEMBER_ACCESS_ON_ATOMIC_AGGREGATE);
    base = plain(base);
    if (!aggregate(base) || !width(base)) fail_frontend(DIAG_MEMBER_ACCESS_REQUIRES_A_COMPLETE_STRUCT_OR_UNION);
    if (token != ID) fail_frontend(DIAG_EXPECTED_A_MEMBER_NAME);
    long m = lookup_member(base, start, length);
    if (!m) fail_frontend(DIAG_UNKNOWN_MEMBER);
    next();
    long offset = field_offset(base, m);
    if (offset) {
        if (optimize && address_end == pc) {
            long frame_offset = address_offset + offset;
            erase_code(address_start);
            local_address(frame_offset);
        } else if (offset <= 127 && optimize) {
            insn(0xc08348);
            byte(offset);
        } else {
            insn(0x0548);
            bytes(offset, 4);
        }
    }
    long owner = member_owner[m];
    while (owner != base) {
        long parent = anonymous_parent[owner - TY_AGGREGATE];
        q = q | qualifiers(member_type[parent]);
        owner = member_owner[parent];
    }
    result = qualify(member_type[m], q);
    array_size = 0;
    if (addressable == 2 && !union_path(base, m, const_value + offset, 0)) addressable = 1;
    lvalue = addressable;
    if (addressable == 2 && !member_array[m]) {
        constant_object(const_value + offset);
        if (member_bits[m]) {
            long shift = 64 - member_bits[m];
            unsigned long v = (unsigned long)const_value << (shift - member_shift[m]);
            if (unsigned_type(plain(result))) const_value = v >> shift;
            else const_value = (long)v >> shift;
            result = field_promotion(m, plain(result));
        }
        return;
    }
    if (member_bits[m]) {
        lvalue = m + 2;
        if (!addressable) rvalue();
    } else if (member_array[m]) {
        array_size = width(result) * member_array[m];
        result = result + TY_POINTER;
        lvalue = 0;
    } else if (!lvalue && !aggregate(result)) {
        load_type(result);
    }
}

void indirect(long t) {
    result = t;
    lvalue = !function_type(t);
    if (array_type(t)) {
        array_size = variable_array(t) ? -1048576 - t : width(t);
        if (!array_size) array_size = -1048576;
        result = element[t - TY_ARRAY] + TY_POINTER;
        lvalue = 0;
    }
}

void postfix(void) {
    while (token == '(' || token == '[' || token == '.' || token == ARROW) {
        if (accept('(')) {
            rvalue();
            if (!function_type(result - TY_POINTER)) fail_frontend(DIAG_CALL_REQUIRES_A_FUNCTION_POINTER);
            call_indirect(result - TY_POINTER - TY_FUNCTION);
            continue;
        }
        if (token != '[') {
            long arrow = token == ARROW;
            next();
            member_access(arrow);
            continue;
        }
        next();
        rvalue();
        long left = result;
        long frame_base = optimize && left >= TY_POINTER && address_end == pc;
        long offset = address_offset;
        long symbol = !frame_base && left >= TY_POINTER && !object_mode &&
                      last_join <= pc - 7 ? rip_object() : 0;
        if (frame_base) erase_code(address_start);
        else if (symbol) erase_code(pc - 7);
        else push();
        long index_start = pc;
        expression_list();
        rvalue();
        expect(']');
        long reverse = left < TY_POINTER;
        long t = (reverse ? result : left) - TY_POINTER;
        long index = reverse ? left : result;
        if (t < 0 || !stride(t)) fail_frontend(DIAG_SUBSCRIPT_REQUIRES_A_POINTER_TO_A_COMPLETE_OBJECT);
        if (!width(index) || floating(index) || complex_type(index) || decimal_type(index) ||
            index >= TY_POINTER || aggregate(index) || index == TY_NULL)
            fail_frontend(DIAG_SUBSCRIPT_REQUIRES_INTEGER_INDEX);
        long size = stride(t);
        if (frame_base && size > 0 && size <= 2147483647 &&
            constant_end == pc && constant_start == index_start &&
            constant_value >= -1048576 && constant_value <= 1048576 &&
            constant_value * size + offset == (int)(constant_value * size + offset)) {
            long displacement = constant_value * size + offset;
            erase_code(index_start);
            local_address(displacement);
        } else if (frame_base || symbol) {
            indexed_home(size, symbol, frame_base ? offset : 0);
        } else {
            pop(0x59);
            if (reverse) insn(0x9148);
            index_object(size);
        }
        indirect(t);
    }
    while (token == INC || token == DEC) {
        long op = token;
        next();
        increment(op, 1);
    }
}

void unary(void);

long infer_array(long t, long align, long l, long g);

#define CL_CONST 8
#define CL_TLS 16

long literal_storage(void) {
    long flags = 0;
    for (;;) {
        long bit;
        if (keyword("static")) bit = ST_STATIC;
        else if (keyword("register")) bit = ST_REGISTER;
        else if (keyword("thread_local") || keyword("_Thread_local")) bit = CL_TLS;
        else if (keyword("constexpr")) bit = CL_CONST;
        else break;
        if (flags & bit) fail_frontend(DIAG_DUPLICATE_COMPOUND_LITERAL_STORAGE_CLASS);
        flags = flags | bit;
    }
    if ((flags & ST_REGISTER) && (!active_function || (flags & (ST_STATIC | CL_TLS))))
        fail_frontend(DIAG_INVALID_REGISTER_COMPOUND_LITERAL);
    if ((flags & CL_TLS) && ((flags & CL_CONST) || (active_function && !(flags & ST_STATIC))))
        fail_frontend(DIAG_INVALID_THREAD_LOCAL_COMPOUND_LITERAL);
    return flags;
}

void init_destination(long at);
void register_tls(long g, long bytes, long align);
long constexpr_value(long t);
long literal_count_bound;
long constexpr_init;

long literal_data(long t, long count, long flags, long align) {
    if (count < -1) fail_frontend(DIAG_VARIABLE_LENGTH_COMPOUND_LITERAL);
    if ((flags & CL_CONST) && (object_quals(t) & 14)) fail_frontend(DIAG_INVALID_CONSTEXPR_DECLARATION);
    long saved = constexpr_init;
    constexpr_init = flags & CL_CONST;
    long at;
    if (count == -1) {
        long old = infer_no_equals;
        infer_no_equals = 1;
        count = infer_array(t, align, 0, 0);
        infer_no_equals = old;
        at = g_address[0];
        g_kind[0] = g_address[0] = g_size[0] = 0;
    } else {
        long size = width(t);
        if (count) size = size * count;
        if (!size) fail_frontend(DIAG_COMPOUND_LITERAL_REQUIRES_A_COMPLETE_TYPE);
        at = allocate(size, align, 1);
        initializer(t, count, at);
    }
    constexpr_init = saved;
    literal_count_bound = count;
    return at;
}

void compound_literal(long t, long count, long flags) {
    if (count < -1) fail_frontend(DIAG_VARIABLE_LENGTH_COMPOUND_LITERAL);
    long at;
    long automatic = active_function && !(flags & (ST_STATIC | CL_TLS));
    long constant = flags & CL_CONST;
    if (!automatic || constant) {
        at = literal_data(t, count, flags, alignment(t));
        count = literal_count_bound;
        if (constant) t = qualify(t, 1);
        const_address = pc;
        const_fix = fix_count;
        if (flags & CL_TLS) {
            long pos = append_internal_name();
            long g = new_global(pos, synthetic_length, t);
            g_kind[g] = count ? GLOBAL_ARRAY : GLOBAL_OBJECT;
            g_address[g] = at;
            g_static[g] = g_allocated[g] = g_initialized[g] = 1;
            g_size[g] = width(t) * (count ? count : 1);
            register_tls(g, g_size[g], alignment(t));
            global_address(g);
        } else object_address(data_base - at - 1, at);
        if (automatic && !constant_context) {
            long dest = reserve_frame(t, count);
            init_destination(dest);
            copy_object(width(t) * (count ? count : 1));
            local_address(dest);
        }
    } else {
        if (count == -1) {
            count = infer_array(t, alignment(t), -1, 0);
            at = -frame;
        } else {
            at = reserve_frame(t, count);
            initializer(t, count, at);
        }
        local_address(at);
    }
    register_lvalue = flags & ST_REGISTER;
    result = t;
    lvalue = 1;
    array_size = 0;
    if (count) {
        array_size = count * width(t);
        result = result + TY_POINTER;
        lvalue = 0;
    } else if (constant && constant_context) constant_object(at);
    postfix();
}

void unary_inner(void) {
    if (keyword("alignof") || keyword("_Alignof")) {
        expect('(');
        long align = type_alignment();
        if (!align) fail_frontend(DIAG_ALIGNOF_REQUIRES_A_COMPLETE_OBJECT_TYPE);
        expect(')');
        immediate(align);
        result = TY_ULONG;
        lvalue = 0;
        array_size = 0;
        return;
    }
    if (keyword("sizeof")) {
        long mark[8];
        mark_output(mark);
        long size = 0;
        if (accept('(')) {
            long storage = literal_storage();
            if (storage || typename()) {
                long t = type();
                t = split_array(t);
                long count = declarator_count;
                expect(')');
                if (storage && token != '{') fail_frontend(DIAG_EXPECTED_COMPOUND_LITERAL_INITIALIZER);
                if (count == -1 && token != '{') fail_frontend(DIAG_SIZEOF_REQUIRES_A_COMPLETE_OBJECT_TYPE);
                if (count < -1) {
                    if (token == '{') fail_frontend(DIAG_VARIABLE_LENGTH_COMPOUND_LITERAL);
                    runtime_size(count);
                    result = TY_ULONG;
                    lvalue = array_size = 0;
                    return;
                }
                if (token == '{') {
                    long old_frame = frame;
                    compound_literal(t, count, storage);
                    frame = old_frame;
                } else {
                    size = width(t);
                    if (count) size = size * count;
                    if (!size) fail_frontend(DIAG_SIZEOF_REQUIRES_A_COMPLETE_OBJECT_TYPE);
                }
            } else {
                expression_list();
                expect(')');
                postfix();
            }
        } else {
            unary();
        }
        if (!size) {
            if (lvalue > 2) fail_frontend(DIAG_SIZEOF_APPLIED_TO_BIT_FIELD);
            size = array_size;
            if (size == -1048576) fail_frontend(DIAG_SIZEOF_REQUIRES_A_COMPLETE_OBJECT_TYPE);
            if (size < 0 && size >= -1048576) fail_frontend(DIAG_SIZEOF_OF_FLEXIBLE_ARRAY);
            if (!size) size = width(result);
            if (!size) fail_frontend(DIAG_SIZEOF_REQUIRES_A_COMPLETE_OBJECT_TYPE);
        }
        if (size < -1048576) runtime_size(size + 1048576);
        else {
            discard_output(mark);
            immediate(size);
        }
        result = TY_ULONG;
        lvalue = 0;
        array_size = 0;
        return;
    }
    if (token == INC || token == DEC) {
        long op = token;
        next();
        unary();
        increment(op, 0);
        return;
    }
    if (accept('&')) {
        unary();
        if (register_lvalue) fail_frontend(DIAG_CANNOT_TAKE_ADDRESS_OF_REGISTER_OBJECT);
        if (lvalue > 2) fail_frontend(DIAG_CANNOT_TAKE_ADDRESS_OF_BIT_FIELD);
        if (array_size) {
            result = expression_type();
            array_size = 0;
        } else if (!lvalue && !function_type(result)) fail_frontend(DIAG_ADDRESS_REQUIRES_AN_LVALUE);
        result = result + TY_POINTER;
        lvalue = 0;
        return;
    }
    if (accept('*')) {
        unary();
        rvalue();
        if (result < TY_POINTER || (!stride(result - TY_POINTER) && !function_type(result - TY_POINTER) && !array_type(result - TY_POINTER)))
            fail_frontend(DIAG_INVALID_POINTER_DEREFERENCE);
        indirect(result - TY_POINTER);
        return;
    }
    long op = token;
    if (op == '+' || op == '-' || op == '!' || op == '~') {
        next();
        unary();
        rvalue();
        if (!width(result) || aggregate(result) || ((result >= TY_POINTER || result == TY_NULL) && op != '!'))
            fail_frontend(DIAG_INVALID_UNARY_OPERAND);
        if (decimal_type(result)) {
            long t = result;
            long k = decimal_kind(t);
            if (constant_context && constant_end == pc) {
                unsigned long hi;
                unsigned long lo;
                struct __atom_dec x;
                decimal_const_load(t, constant_value, &hi, &lo);
                __atom_dec_decode(k, hi, lo, &x);
                if (op == '!') {
                    long truth = !__atom_dec_truth(&x);
                    erase_code(constant_start);
                    immediate(truth);
                    result = TY_INT;
                    return;
                }
                if (op == '+') return;
                if (op == '~') fail_frontend(DIAG_INVALID_FLOATING_OPERATOR);
                __atom_dec_neg(&x);
                __atom_dec_encode(k, &x, &hi, &lo);
                long idx = decimal_const_store(hi, lo);
                erase_code(constant_start);
                immediate(idx);
                result = t;
                return;
            }
            if (op == '!') {
                decimal_truth_runtime(t);
                insn(0xc08548);
                condition(0x94);
                result = TY_INT;
                return;
            }
            if (op == '+') return;
            if (op == '~') fail_frontend(DIAG_INVALID_FLOATING_OPERATOR);
            long dest = reserve_frame(t, 0);
            copy_rax_to_frame(width(t), dest);
            if (t == TY_DEC32) {
                load(4, 1);
                insn(0xf8ba0f);
                byte(31);
                store_at(4, 1, dest);
            } else if (t == TY_DEC64) {
                load(8, 0);
                byte(0x48);
                insn(0xf8ba0f);
                byte(63);
                store_at(8, 1, dest);
            } else {
                local_address(dest + 8);
                load(8, 0);
                byte(0x48);
                insn(0xf8ba0f);
                byte(63);
                store_at(8, 1, dest + 8);
            }
            local_address(dest);
            result = t;
            lvalue = 0;
            array_size = 0;
            return;
        }
        if (complex_type(result)) {
            long t = result;
            if (constant_context && constant_end == pc) {
                long idx = constant_value;
                if (op == '!') {
                    long truth = !complex_truth_const(t, idx);
                    erase_code(constant_start);
                    immediate(truth);
                    result = TY_INT;
                    return;
                }
                if (op == '+') return;
                long double re = complex_real(t, idx);
                long double im = complex_imag(t, idx);
                if (op == '-') {
                    re = -re;
                    im = -im;
                } else im = -im;
                idx = complex_pack(t, re, im);
                erase_code(constant_start);
                immediate(idx);
                result = t;
                return;
            }
            if (op == '!') {
                complex_truth_runtime(t);
                insn(0xc08548);
                condition(0x94);
                result = TY_INT;
                return;
            }
            if (op == '+') return;
            long src = reserve_frame(TY_LONG, 0);
            store_at(8, 1, src);
            long dest = reserve_frame(t, 0);
            long c = complex_part(t);
            long part = 0;
            while (part < 2) {
                frame_operand(0x8b48, 2, src);
                load_complex_part(t, part);
                if (!(op == '~' && part == 0)) {
                    if (c == TY_FLOAT) {
                        insn(0xf8ba0f);
                        byte(31);
                    } else if (c == TY_DOUBLE) {
                        byte(0x48);
                        insn(0xf8ba0f);
                        byte(63);
                    } else {
                        ext_load(TY_EXT, 0);
                        insn(0xe0d9);
                        ext_spill();
                    }
                }
                store_complex_part(t, part, dest);
                part = part + 1;
            }
            local_address(dest);
            result = t;
            lvalue = 0;
            array_size = 0;
            return;
        }
        if (floating(result)) {
            if (op == '~') fail_frontend(DIAG_INVALID_FLOATING_OPERATOR);
            if (op == '-' && result == TY_EXT) {
                if (constant_context && constant_end == pc) {
                    long i = ext_pack(-ext_value(TY_EXT, constant_value));
                    erase_code(constant_start);
                    immediate(i);
                }
                else {
                    ext_load(result, 0);
                    insn(0xe0d9);
                    ext_spill();
                }
            } else if (op == '-' && constant_end == pc) {
                long negated = constant_value ^ (1ul << (precision(result)-1));
                erase_code(constant_start);
                immediate(negated);
            } else if (op == '-') {
                if (result == TY_DOUBLE) byte(0x48);
                insn(0xf8ba0f);
                byte(result == TY_DOUBLE ? 63 : 31);
            }
            if (op == '!') {
                fp_truth(result);
                if (constant_context && constant_end == pc) {
                    long truth = !constant_value;
                    erase_code(constant_start);
                    immediate(truth);
                    result = TY_INT;
                    return;
                }
                insn(0xc08548);
                condition(0x94);
                result = TY_INT;
            }
            return;
        }
        if ((optimize || constant_context) && constant_end == pc && result < TY_POINTER &&
            (op != '-' || unsigned_type(promote(result)) ||
             (unsigned long)constant_value != (0ul - (1ul << (precision(promote(result)) - 1))))) {
            long value = constant_value;
            result = promote(result);
            if (op == '!') {
                value = !value;
                result = TY_INT;
            }
            if (op == '~') value = ~value;
            if (op == '-') value = (long)(0ul - (unsigned long)value);
            if (bitint(result)) value = narrow_bits(result, value);
            if (result == TY_UINT) value = value & 0xffffffff;
            erase_code(constant_start);
            immediate(value);
            return;
        }
        if (op == '!') {
            insn(0xc08548);
            condition(0x94);
            result = TY_INT;
        } else {
            result = promote(result);
            if (op == '-') insn(0xd8f748);
            if (op == '~') insn(0xd0f748);
            normalize_type(result);
        }
        return;
    }
    if (accept('(')) {
        long storage = literal_storage();
        if (storage || typename()) {
            long t = type();
            t = split_array(t);
            long count = declarator_count;
            expect(')');
            if (storage && token != '{') fail_frontend(DIAG_EXPECTED_COMPOUND_LITERAL_INITIALIZER);
            if (token == '{') {
                compound_literal(t, count, storage);
                return;
            }
            if (count) fail_frontend(DIAG_CAST_TO_ARRAY_TYPE);
            t = plain(t);
            unary();
            rvalue();
            if (t != TY_VOID) convert_value(t, 1);
            result = t;
            return;
        }
        expression_list();
        expect(')');
    } else {
        primary();
    }
    postfix();
}

void unary(void) {
    descend();
    unary_inner();
    ascend();
}

long precedence(long op) {
    if (op == '=' || op >= COMPOUND) return 1;
    if (op == '?') return 2;
    /* EQ, NE, LE, GE, SHL, SHR, AND, OR in token order. */
    if (op >= EQ && op <= OR) return "\10\10\11\11\12\12\4\3"[op - EQ];
    if (op == '|') return 5;
    if (op == '^') return 6;
    if (op == '&') return 7;
    if (op == '<' || op == '>') return 9;
    if (op == '+' || op == '-') return 11;
    if (op == '*' || op == '/' || op == '%') return 12;
    return 0;
}

struct BinaryIR {
    int op, lhs, rhs, flags; /* 1/2 constants, 4 frame load, 8 void * null, 16 narrow frame */
    long left_end, left_start, left_value, right_value;
    int right_frame_width;
};

void binary_ir(struct BinaryIR *inst);


void truth_test(long t) {
    if (floating(t)) fp_truth(t);
    else if (complex_type(t)) complex_truth_runtime(t);
    else if (decimal_type(t)) decimal_truth_runtime(t);
}

long known_truth(long t) {
    return constant_end == pc && t < TY_POINTER &&
           (constant_context || (optimize && !floating(t) && !complex_type(t) && !decimal_type(t)));
}

long scalar_truth(long t, long v) {
    if (complex_type(t)) return complex_truth_const(t, v);
    if (decimal_type(t)) return decimal_const_truth(t, v);
    if (floating(t)) return ext_value(t, v) != 0.0L;
    return v != 0;
}

long conditional_type(long a, long b, long null_a, long null_b) {
    if (null_a && b >= TY_POINTER) return b;
    if (null_b && a >= TY_POINTER) return a;
    if (a >= TY_POINTER && b >= TY_POINTER) return pointer_common(a, b);
    if (aggregate(a) || aggregate(b) || a >= TY_POINTER || b >= TY_POINTER ||
        a == TY_NULL || b == TY_NULL || !width(a) || !width(b)) {
        if (!compatible_type(a, b)) fail_frontend(DIAG_INCOMPATIBLE_CONDITIONAL_OPERANDS);
        return a;
    }
    if (decimal_type(a) || decimal_type(b)) {
        decimal_validate(a, b);
        if (!decimal_type(a)) return b;
        if (!decimal_type(b)) return a;
        return a > b ? a : b;
    }
    if (complex_type(a) || complex_type(b)) return complex_of(complex_common_part(a, b));
    if (floating(a) || floating(b)) return complex_common_part(a, b);
    return integer_type(a, b);
}

void conditional_expression(long p) {
    rvalue();
    long t = result;
    if (!width(t) || aggregate(t)) fail_frontend(DIAG_INVALID_CONDITIONAL_TEST);
    long mark[8];
    long context = constant_context;
    long known = constant_end == pc && t < TY_POINTER &&
                 (context || (!complex_type(t) && !decimal_type(t) && t != TY_EXT));
    long take = 0;
    long otherwise = 0;
    long end = 0;
    /* Parse both arms for their types. Only the selected arm contributes
     * code, relocations and constant facts in a constant expression. */
    if (known) {
        take = scalar_truth(t, constant_value);
        erase_code(constant_start);
        mark_output(mark);
        constant_context = context && take;
    } else {
        truth_test(t);
        otherwise = branch(0);
    }
    expression_list();
    rvalue();
    long a = result;
    long null_a = null_constant();
    long start_a = constant_start;
    long end_a = constant_end;
    long value_a = constant_value;
    expect(':');
    if (known) {
        if (take) mark_output(mark);
        else discard_output(mark);
        constant_context = context && !take;
    } else {
        end = jump(0xe9);
        patch(otherwise, pc);
    }
    expression(p);
    rvalue();
    long common = conditional_type(a, result, null_a, null_constant());
    long arithmetic = common < TY_POINTER && common != TY_NULL && width(common) && !aggregate(common);
    if (known) {
        constant_context = context;
        if (take) {
            discard_output(mark);
            result = a;
            constant_start = start_a;
            constant_end = end_a;
            constant_value = value_a;
        }
    }
    if (arithmetic && result != common) convert(common);
    if (!known) {
        if (arithmetic && a != common) {
            long skip = jump(0xe9);
            patch(end, pc);
            result = a;
            constant_end = 0;
            convert(common);
            end = skip;
        }
        patch(end, pc);
        constant_end = 0;
    }
    result = common;
}


/* Fuse an unused qword assignment of the form x = x +/- imm8. Only a
 * matching load, immediate ALU operation and nonvolatile store qualify. */
void compact_discarded_store(long begin) {
    if (!optimize || pc != discardable_store_end || pc - begin < 12) return;
    long size = 0;
    long frame = 0;
    if (code[pc-4] == 0x48 && (code[pc-3] & 255) == 0x89 && code[pc-2] == 0x45) {
        size = 4;
        frame = 1;
    } else if (pc - begin >= 18 && code[pc-7] == 0x48 && (code[pc-6] & 255) == 0x89) {
        if ((code[pc-5] & 255) == 0x85) {
            size = 7;
            frame = 1;
        } else if (!object_mode && code[pc-5] == 5) size = 7;
    }
    if (!size) return;
    long start = pc - 2 * size - 4;
    long alu = start + size;
    long dest = alu + 4;
    if (last_join > start || code[start] != 0x48 || (code[start+1] & 255) != 0x8b ||
        code[alu] != 0x48 || (code[alu+1] & 255) != 0x83) return;
    long op = code[alu+2] & 255;
    if (op != 0xc0 && op != 0xe8) return;
    long imm = code[alu+3];
    if (frame) {
        if (fix_count && fix_site[fix_count-1] >= start) return;
        long i = 2;
        while (i < size && code[start+i] == code[dest+i]) i++;
        if (i != size) return;
        long offset = size == 4 ? code[start+3] : signed_word(start+3);
        erase_code(start);
        insn(0x8348);
        long modrm = (size == 4 ? 0x45 : 0x85) + (op & 0x38);
        byte(modrm);
        bytes(offset, size - 3);
        byte(imm);
    } else {
        long i = fix_count - 2;
        if (i < 0 || fix_kind[i] != 26 || fix_kind[i+1] != 26 ||
            fix_site[i] != start+3 || fix_site[i+1] != dest+3 ||
            fix_symbol[i] != fix_symbol[i+1] || code[start+2] != 5) return;
        long symbol = fix_symbol[i];
        fix_count = i;
        erase_code(start);
        insn(0x8348);
        byte(5 + (op & 0x38));
        long site = pc;
        bytes(0, 4);
        byte(imm);
        relocation(FIX_RIP_IMM8, symbol, site);
    }
}

void expression_inner(long min) {
    unary();
    long op = token;
    long p = precedence(op);
    while (p >= min) {
        next();
        long lhs = result;
        if (p == 1) {
            long field = lvalue > 2 ? lvalue - 2 : 0;
            if (!field && lvalue != 1) fail_frontend(DIAG_ASSIGNMENT_REQUIRES_A_MODIFIABLE_LVALUE);
            if ((qualifiers(lhs) & 1) || (aggregate(plain(lhs)) && (member_quals[plain(lhs) - TY_AGGREGATE] & 1)))
                fail_frontend(DIAG_MODIFICATION_OF_CONST_OBJECT);
            if (qualifiers(lhs) & 8) {
                lhs = atomic_target_type(lhs + TY_POINTER);
                push();
                expression(p);
                if (op == '=') {
                    if (atomic_needs_runtime(lhs)) {
                        long value = atomic_generic_value(lhs);
                        pop(0x58);
                        long ptr = reserve_frame(TY_LONG, 0);
                        store_at(8, 1, ptr);
                        atomic_generic_call(1, lhs, ptr, value, 0, 0);
                        local_address(value);
                        result = lhs;
                    } else {
                        atomic_operand(lhs);
                        pop(0x59);
                        atomic_exchange_value(width(lhs), 1);
                        atomic_snapshot(lhs);
                    }
                } else {
                    rvalue();
                    atomic_update(lhs, op - COMPOUND, 0);
                }
            } else {
                long nonvolatile = !(qualifiers(lhs) & 2);
                lhs = plain(lhs);
                long plain_store = lhs != TY_EXT && !complex_type(lhs) && !decimal_type(lhs) &&
                                   !field && optimize && op == '=' && !aggregate(lhs);
                long direct_store = plain_store && address_end == pc;
                long symbol = plain_store && !direct_store ? rip_object() : 0;
                long offset = address_offset;
                if (direct_store) erase_code(address_start);
                else if (symbol) erase_code(pc - 7);
                else push();
                if (op >= COMPOUND) {
                    if (aggregate(lhs)) fail_frontend(DIAG_INVALID_AGGREGATE_COMPOUND_ASSIGNMENT);
                    if (field) read_field(field);
                    else load_type(lhs);
                    push();
                    expression(p);
                    rvalue();
                    if (!width(result)) fail_frontend(DIAG_INVALID_COMPOUND_ASSIGNMENT_OPERAND);
                    pop(0x59);
                    lower_binary(op - COMPOUND, field_promotion(field, lhs), result);
                } else {
                    expression(p);
                }
                if (aggregate(lhs)) {
                    if (!compatible_type(plain(result), lhs)) fail_frontend(DIAG_INCOMPATIBLE_AGGREGATE_ASSIGNMENT);
                    rvalue();
                    pop(0x59);
                    copy_object(width(lhs));
                } else {
                    convert(lhs);
                    if (!direct_store && !symbol) pop(0x59);
                    if (symbol) {
                        long size = width(lhs);
                        if (size == 2) byte(0x66);
                        if (size == 8) byte(0x48);
                        rip_operand(size == 1 ? 0x88 : 0x89, 1, symbol);
                    } else if (field) write_field(field);
                    else if (lhs == TY_EXT) copy_object(10);
                    else if (complex_type(lhs) || decimal_type(lhs)) copy_object(width(lhs));
                    else store_at(width(lhs), direct_store, offset);
                    discardable_store_end = nonvolatile && (direct_store || symbol) && width(lhs) == 8 ? pc : 0;
                }
            }
        } else if (op == '?') {
            conditional_expression(p);
        } else {
            rvalue();
            lhs = result;
            if (!width(lhs) || aggregate(lhs)) fail_frontend(DIAG_INVALID_LEFT_OPERAND);
            if (op == AND || op == OR) {
                long known = known_truth(lhs);
                long lhs_truth = 0;
                long begin = constant_start;
                if (known) lhs_truth = scalar_truth(lhs, constant_value);
                else truth_test(lhs);
                long skip = (lhs_truth != 0) == (op == OR);
                long mark[8];
                long short_path = 0;
                if (known) {
                    erase_code(begin);
                    mark_output(mark);
                } else short_path = branch(op == OR);
                long context = constant_context;
                if (known && skip) constant_context = 0;
                expression(p + 1);
                rvalue();
                constant_context = context;
                if (!width(result) || aggregate(result)) fail_frontend(DIAG_INVALID_LOGICAL_OPERAND);
                long right_const = known && !skip && constant_start == begin && known_truth(result);
                long right_truth = 0;
                if (right_const) right_truth = scalar_truth(result, constant_value);
                else truth_test(result);
                if (known && (skip || right_const)) {
                    long truth = skip ? op == OR : right_truth;
                    discard_output(mark);
                    immediate(truth);
                } else {
                    boolean_value();
                    if (!known) {
                        long end = jump(0xe9);
                        patch(short_path, pc);
                        immediate(op == OR);
                        patch(end, pc);
                    }
                }
                result = TY_INT;
            } else {
                struct BinaryIR inst;
                inst.op = op;
                inst.lhs = lhs;
                inst.left_end = pc;
                inst.left_start = pc;
                inst.flags = 0;
                inst.left_value = constant_value;
                if (constant_end == pc && lhs < TY_POINTER && lhs != TY_NULL) {
                    inst.left_start = constant_start;
                    inst.flags = 1;
                } else if (frame_load) {
                    inst.left_start = address_start;
                    inst.left_value = address_offset;
                    inst.flags = frame_load == 4 ? 20 : 4;
                }
                if (lhs == TY_POINTER + TY_VOID && null_constant()) inst.flags = 8;
                push();
                long right_start = pc;
                expression(p + 1);
                rvalue();
                if (!width(result) || aggregate(result)) fail_frontend(DIAG_INVALID_RIGHT_OPERAND);
                inst.rhs = result;
                inst.right_value = constant_value;
                inst.right_frame_width = address_start == right_start ? frame_load : 0;
                if (inst.right_frame_width) inst.right_value = address_offset;
                if (constant_end == pc && constant_start == right_start &&
                    result < TY_POINTER && result != TY_NULL) inst.flags = inst.flags + 2;
                if (result == TY_POINTER + TY_VOID && null_constant()) inst.flags = inst.flags | 8;
                binary_ir(&inst);
            }
        }
        lvalue = 0;
        array_size = 0;
        op = token;
        p = precedence(op);
    }
}

void expression(long min) {
    descend();
    expression_inner(min);
    ascend();
}

void expression_list(void) {
    expression(1);
    if (token != ',') return;
    do {
        rvalue();
        next();
        expression(1);
    } while (token == ',');
    rvalue();
    constant_end = 0;
}

long scalar_constant(long target) {
    long mark[8];
    mark_output(mark);
    long saved = constant_context;
    constant_context = 1;
    expression(1);
    if (floating(target) || complex_type(target) || decimal_type(target)) convert(target);
    else rvalue();
    constant_context = saved;
    if (!width(result) || result >= TY_POINTER || aggregate(result) ||
        result == TY_NULL || (!target && (floating(result) || complex_type(result) || decimal_type(result))) ||
        constant_end != pc || constant_start != mark[0])
        fail_frontend(DIAG_EXPECTED_A_SUPPORTED_INTEGER_CONSTANT_EXPRESSION);
    long value = constant_value;
    discard_output(mark);
    return value;
}

long integer_constant(void) {
    return scalar_constant(0);
}

/* Static address constants for file-scope pointer initializers and file-scope
 * compound literals. Symbols are > 0 for globals, -1 for a .data offset, and
 * 0 for an absolute null/integer value. */
void initializer(long t, long count, long at);

void sa_decay(void) {
    if (array_type(sa_type)) {
        long el = element[sa_type - TY_ARRAY];
        sa_type = el + TY_POINTER;
        sa_lvalue = 0;
        sa_bitfield = 0;
    } else if (function_type(sa_type)) {
        sa_type = sa_type + TY_POINTER;
        sa_lvalue = 0;
        sa_bitfield = 0;
    } else if (sa_lvalue) {
        fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
    }
}

long checked_constant(long op, long a, long b, long type) {
    long value;
    if (!fold_binary(op, a, b, type, &value)) {
        if (!b && (op == '/' || op == '%')) fail_frontend(DIAG_DIVISION_BY_ZERO_IN_CONSTANT_EXPRESSION);
        fail_frontend(DIAG_INVALID_INTEGER_CONSTANT_OPERATION);
    }
    return value;
}

long sa_offset(long op, long base, long index, long size) {
    return checked_constant(op, base, checked_constant('*', index, size, TY_LONG), TY_LONG);
}

void sa_primary(void) {
    sa_bitfield = 0;
    if (token == STR) {
        long offset = string_data();
        long st = string_type;
        long elem = string_elem_bytes;
        long count = (dc - offset) / elem;
        long merged = merge_literal(offset);
        sa_symbol = -1;
        sa_addend = merged;
        sa_type = array_of(st, count);
        sa_lvalue = 1;
        return;
    }
    if (token == NUM) {
        long t = literal_type;
        long v = number;
        next();
        if (floating(t) || complex_type(t) || decimal_type(t) || t == TY_EXT)
            fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
        sa_symbol = 0;
        sa_addend = v;
        sa_type = t;
        sa_lvalue = 0;
        return;
    }
    if (token == ID) {
        long p = start;
        long n = length;
        if (word("nullptr")) {
            next();
            sa_symbol = 0;
            sa_addend = 0;
            sa_type = TY_NULL;
            sa_lvalue = 0;
            return;
        }
        if (word("true") || word("false")) {
            long v = word("true");
            next();
            sa_symbol = 0;
            sa_addend = v;
            sa_type = TY_BOOL;
            sa_lvalue = 0;
            return;
        }
        if (word("sizeof") || word("alignof") || word("_Alignof") ||
            word("__builtin_offsetof") || word("_Generic")) {
            long v = integer_constant();
            long t = result;
            if (!width(t) || t >= TY_POINTER || aggregate(t)) t = TY_LONG;
            sa_symbol = 0;
            sa_addend = v;
            sa_type = t;
            sa_lvalue = 0;
            return;
        }
        long l = local(p, n);
        long g = 0;
        if (l) {
            if (!l_global[l]) fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
            g = l_global[l];
        } else g = expression_global(p, n);
        if (!g) fail_frontend(DIAG_UNDECLARED_OBJECT_OR_UNSUPPORTED_FUNCTION_VALUE);
        next();
        if (g_kind[g] == GLOBAL_FUNCTION) {
            sa_symbol = g;
            sa_addend = 0;
            sa_type = l ? l_type[l] : g_source_signature[g];
            sa_lvalue = 0;
            return;
        }
        if (g_kind[g] == GLOBAL_ENUMERATOR) {
            sa_symbol = 0;
            sa_addend = g_value[g];
            sa_type = g_type[g];
            sa_lvalue = 0;
            return;
        }
        if (g_kind[g] == GLOBAL_OBJECT || g_kind[g] == GLOBAL_ARRAY) {
            if (g_tls[g] || g_tls_decl[g]) fail_frontend(DIAG_ADDRESS_OF_THREAD_LOCAL_OBJECT_IS_NOT_A_STATIC_CONSTANT);
            sa_symbol = g;
            sa_addend = 0;
            sa_lvalue = 1;
            if (g_kind[g] == GLOBAL_ARRAY) {
                long el = l ? l_type[l] : g_source_type[g];
                long es = width(el);
                if (!es) fail_frontend(DIAG_INCOMPLETE_ARRAY_ELEMENT);
                sa_type = array_of(el, g_size[g] / es);
            } else sa_type = l ? l_type[l] : g_source_type[g];
            return;
        }
        fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
    }
    long v = integer_constant();
    long t = result;
    if (!width(t) || t >= TY_POINTER || aggregate(t)) t = TY_LONG;
    sa_symbol = 0;
    sa_addend = v;
    sa_type = t;
    sa_lvalue = 0;
}

void sa_expr(long min);

void sa_postfix_tail(void) {
    for (;;) {
        if (token == '[') {
            next();
            sa_decay();
            long index;
            if (plain(sa_type) >= TY_POINTER) index = integer_constant();
            else {
                if (sa_type == TY_NULL || sa_symbol) fail_frontend(DIAG_SUBSCRIPT_REQUIRES_INTEGER_INDEX);
                index = sa_addend;
                sa_expr(1);
                sa_decay();
            }
            expect(']');
            long pt = plain(sa_type);
            if (pt < TY_POINTER) fail_frontend(DIAG_SUBSCRIPT_REQUIRES_A_POINTER);
            long el = pt - TY_POINTER;
            long st = stride(el);
            if (st <= 0) fail_frontend(DIAG_SUBSCRIPT_REQUIRES_A_COMPLETE_OBJECT_TYPE);
            sa_addend = sa_offset('+', sa_addend, index, st);
            sa_type = el;
            sa_lvalue = 1;
            sa_bitfield = 0;
        } else if (token == '.' || token == ARROW) {
            long arrow = token == ARROW;
            next();
            if (token != ID) fail_frontend(DIAG_EXPECTED_A_MEMBER_NAME);
            long mp = start;
            long ml = length;
            next();
            long base = sa_type;
            if (arrow) {
                sa_decay();
                long pt = plain(sa_type);
                if (pt < TY_POINTER) fail_frontend(DIAG_MEMBER_ACCESS_REQUIRES_A_POINTER);
                base = pt - TY_POINTER;
            } else if (!sa_lvalue) {
                fail_frontend(DIAG_MEMBER_ACCESS_REQUIRES_AN_AGGREGATE_LVALUE);
            }
            base = plain(base);
            if (!aggregate(base)) fail_frontend(DIAG_MEMBER_ACCESS_REQUIRES_A_COMPLETE_STRUCT_OR_UNION);
            long m = lookup_member(base, mp, ml);
            if (!m) fail_frontend(DIAG_UNKNOWN_MEMBER);
            sa_addend = sa_addend + field_offset(base, m);
            sa_type = member_type[m];
            if (member_array[m] > 0)
                sa_type = array_of(plain(member_type[m]), member_array[m]);
            sa_lvalue = 1;
            sa_bitfield = member_bits[m] ? m : 0;
        } else break;
    }
}

void sa_postfix(void) {
    sa_primary();
    sa_postfix_tail();
}

void sa_cast(void) {
    if (token == '&') {
        next();
        sa_cast();
        if (sa_bitfield) fail_frontend(DIAG_CANNOT_TAKE_ADDRESS_OF_BIT_FIELD);
        if (!sa_lvalue && !array_type(sa_type) && !function_type(sa_type))
            fail_frontend(DIAG_ADDRESS_REQUIRES_AN_LVALUE);
        sa_type = sa_type + TY_POINTER;
        sa_lvalue = 0;
        return;
    }
    if (token == '*') {
        next();
        sa_cast();
        sa_decay();
        long pt = plain(sa_type);
        if (pt < TY_POINTER) fail_frontend(DIAG_INVALID_POINTER_DEREFERENCE);
        long pointed = pt - TY_POINTER;
        sa_type = pointed;
        sa_lvalue = function_type(pointed) ? 0 : 1;
        sa_bitfield = 0;
        return;
    }
    if (token == '+' || token == '-' || token == '!' || token == '~') {
        long op = token;
        next();
        sa_cast();
        if (sa_lvalue || sa_symbol != 0 || plain(sa_type) >= TY_POINTER)
            fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
        long v = sa_addend;
        if (op == '!') {
            v = !v;
            sa_type = TY_INT;
        } else if (op == '~') v = ~v;
        else if (op == '-') v = (long)(0ul - (unsigned long)v);
        sa_symbol = 0;
        sa_addend = v;
        sa_lvalue = 0;
        return;
    }
    if (token == '(') {
        next();
        long storage = literal_storage();
        if (storage || typename()) {
            long t = type();
            t = split_array(t);
            long count = declarator_count;
            expect(')');
            if (storage && token != '{') fail_frontend(DIAG_EXPECTED_COMPOUND_LITERAL_INITIALIZER);
            if (token == '{') {
                if ((storage & CL_TLS) || (active_function && !(storage & ST_STATIC)))
                    fail_frontend(DIAG_LITERAL_ADDRESS_IS_NOT_A_STATIC_CONSTANT);
                long at = literal_data(t, count, storage, alignment(t));
                count = literal_count_bound;
                if (storage & CL_CONST) t = qualify(t, 1);
                sa_symbol = -1;
                sa_addend = at - data_base;
                sa_type = count ? array_of(t, count) : t;
                sa_lvalue = 1;
                sa_bitfield = 0;
                sa_postfix_tail();
                return;
            }
            if (count) fail_frontend(DIAG_CAST_TO_ARRAY_TYPE);
            long ct = plain(t);
            sa_cast();
            if (ct == TY_VOID) fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
            if (ct >= TY_POINTER) {
                sa_decay();
                sa_type = ct;
                sa_lvalue = 0;
                sa_bitfield = 0;
                return;
            }
            if (sa_lvalue || sa_symbol != 0) fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
            if (floating(ct) || complex_type(ct) || decimal_type(ct) || ct == TY_EXT || ct == TY_VA)
                fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
            if (ct == TY_NULL && sa_type != TY_NULL) fail_frontend(DIAG_EXPECTED_NULLPTR_T_VALUE);
            if (scalar_base(ct) == TY_BOOL) sa_addend = sa_addend != 0;
            else sa_addend = narrow_bits(ct, sa_addend);
            sa_type = ct;
            sa_lvalue = 0;
            return;
        }
        sa_expr(1);
        expect(')');
        sa_postfix_tail();
        return;
    }
    sa_postfix();
}

/* Unevaluated operands still participate in type and null constant checks.
 * Keep no emitted code, data or symbol references from the skipped path. */
void sa_operand(long min, long evaluate) {
    if (evaluate) {
        sa_expr(min);
        sa_decay();
        return;
    }
    long mark[8];
    mark_output(mark);
    long context = constant_context;
    constant_context = 0;
    if (min == 1) expression_list();
    else expression(min);
    rvalue();
    constant_context = context;
    sa_type = result;
    sa_addend = !null_constant();
    sa_symbol = sa_lvalue = sa_bitfield = 0;
    discard_output(mark);
}

void sa_expr(long min) {
    sa_cast();
    for (;;) {
        long op = token;
        long p = precedence(op);
        if (!p || p < min) break;
        if (op == '=' || op >= COMPOUND) fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
        next();
        if (op == '?') {
            sa_decay();
            if (sa_symbol != 0 || sa_lvalue) fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
            long cond = sa_addend != 0;
            sa_operand(1, cond);
            long tsym = sa_symbol;
            long tadd = sa_addend;
            long ttype = sa_type;
            if (token != ':') fail_frontend(DIAG_EXPECTED_COLON_IN_CONSTANT_EXPRESSION);
            next();
            sa_operand(2, !cond);
            sa_type = conditional_type(ttype, sa_type,
                    !tsym && !tadd && null_source(ttype),
                    !sa_symbol && !sa_addend && null_source(sa_type));
            if (cond) {
                sa_symbol = tsym;
                sa_addend = tadd;
            }
            if (floating(sa_type) || decimal_type(sa_type) || complex_type(sa_type))
                fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
            if (sa_type < TY_POINTER) sa_addend = narrow_bits(sa_type, sa_addend);
            continue;
        }
        sa_decay();
        long lsym = sa_symbol;
        long ladd = sa_addend;
        long ltype = sa_type;
        long logical = op == AND || op == OR;
        long skip = logical && ((lsym || ladd) == (op == OR));
        sa_operand(p + 1, !skip);
        long rsym = sa_symbol;
        long radd = sa_addend;
        long rtype = sa_type;
        long lptr = plain(ltype) >= TY_POINTER;
        long rptr = plain(rtype) >= TY_POINTER;
        if (logical) {
            if (!width(rtype) || aggregate(rtype)) fail_frontend(DIAG_INVALID_LOGICAL_OPERAND);
            sa_addend = skip ? op == OR : rsym || radd;
            sa_symbol = 0;
            sa_type = TY_INT;
        } else if ((op == '+' && lptr != rptr) || (op == '-' && lptr && !rptr)) {
            if ((lptr ? rtype : ltype) == TY_NULL) fail_frontend(DIAG_INVALID_OPERATION_ON_NULLPTR);
            sa_type = lptr ? ltype : rtype;
            long st = stride(plain(sa_type) - TY_POINTER);
            if (st <= 0) fail_frontend(DIAG_POINTER_ARITHMETIC_REQUIRES_A_COMPLETE_OBJECT_TYPE);
            sa_symbol = lptr ? lsym : rsym;
            sa_addend = sa_offset(op, lptr ? ladd : radd, lptr ? radd : ladd, st);
        } else if (op == '-' && lptr && rptr) {
            if (lsym != rsym || !related_objects(ltype, rtype))
                fail_frontend(DIAG_INVALID_POINTER_DIFFERENCE_IN_CONSTANT_EXPRESSION);
            long st = stride(plain(ltype) - TY_POINTER);
            if (st <= 0) fail_frontend(DIAG_POINTER_ARITHMETIC_REQUIRES_A_COMPLETE_OBJECT_TYPE);
            sa_symbol = 0;
            sa_addend = checked_constant('-', ladd, radd, TY_LONG) / st;
            sa_type = TY_LONG;
        } else if (!lptr && !rptr) {
            if (lsym || rsym) fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
            if ((ltype == TY_NULL || rtype == TY_NULL) && ((op != EQ && op != NE) || ladd || radd))
                fail_frontend(DIAG_INVALID_OPERATION_ON_NULLPTR);
            sa_type = op == SHL || op == SHR ? promote(ltype) : integer_type(ltype, rtype);
            sa_addend = checked_constant(op, ladd, radd, sa_type);
            if (p == precedence(EQ) || p == precedence('<')) sa_type = TY_INT;
        } else fail_frontend(DIAG_INITIALIZER_ELEMENT_IS_NOT_CONSTANT);
    }
}

void static_pointer_initializer(long t, long at) {
    sa_expr(1);
    sa_decay();
    long sym = sa_symbol;
    long add = sa_addend;
    long psrc = plain(sa_type);
    long dst = plain(t);
    long nullpk = !sym && !add && null_source(psrc);
    if (dst == TY_NULL && !nullpk) fail_frontend(DIAG_EXPECTED_NULLPTR_T_VALUE);
    if (dst >= TY_POINTER || dst == TY_NULL) {
        if (!nullpk) {
            if (psrc < TY_POINTER) {
                if (function_type(dst - TY_POINTER))
                    fail_frontend(DIAG_EXPECTED_A_FUNCTION_ADDRESS_OR_NULL_POINTER);
                fail_frontend(DIAG_INVALID_IMPLICIT_POINTER_CONVERSION);
            }
            if ((qualifiers(element_type(psrc - TY_POINTER)) &
                 ~qualifiers(element_type(dst - TY_POINTER))))
                fail_frontend(DIAG_POINTER_CONVERSION_DISCARDS_QUALIFIERS);
            if (!pointer_common(dst, psrc)) fail_frontend(DIAG_INVALID_IMPLICIT_POINTER_CONVERSION);
        }
        if (sym == 0) {
            put(data, at - data_base, add, 8);
        } else {
            if (data_fix_count >= 8192) fail_frontend(DIAG_DATA_RELOCATION_CAPACITY_EXCEEDED);
            data_fix_site[data_fix_count] = at - data_base;
            data_fix_symbol[data_fix_count] = (int)sym;
            data_fix_addend[data_fix_count] = add;
            data_fix_count = data_fix_count + 1;
            put(data, at - data_base, 0, 8);
        }
        return;
    }
    fail_frontend(DIAG_INVALID_STATIC_SCALAR_INITIALIZER);
}

long empty_initializer(void) {
    if (!accept('{')) return 0;
    expect('}');
    return 1;
}

long integer_fits(long value, long from, long to) {
    long uns = unsigned_type(from);
    if (scalar_base(to) == TY_BOOL) return value >= 0 && value <= 1;
    if (unsigned_type(to)) {
        unsigned long max = ~0ul >> (64 - precision(to));
        return (uns || value >= 0) && (unsigned long)value <= max;
    }
    long bits = precision(to) - 1;
    long max = 9223372036854775807 >> (63 - bits);
    if (uns) return (unsigned long)value <= (unsigned long)max;
    return value >= -1 - max && value <= max;
}

long constexpr_value(long t) {
    t = plain(t);
    if (t == TY_VA || t >= TY_POINTER || aggregate(t) || !width(t) || t == TY_NULL)
        fail_frontend(DIAG_CONSTEXPR_REQUIRES_A_SUPPORTED_INTEGER_TYPE);
    if (empty_initializer()) {
        if (complex_type(t)) return complex_pack(t, 0.0L, 0.0L);
        if (decimal_type(t)) return decimal_const_store(0, 0);
        return 0;
    }
    if (floating(t) || complex_type(t) || decimal_type(t)) return scalar_constant(t);
    long value = integer_constant();
    if (!integer_fits(value, result, t)) fail_frontend(DIAG_CONSTEXPR_INITIALIZER_IS_OUT_OF_RANGE);
    return value;
}

long lookup_tag(long p, long n) {
    long i = tag_count;
    while (i && !same(p, n, tag_name[i], tag_len[i])) i = i - 1;
    return i;
}

long new_enum(long p, long n, long base) {
    if (next_enum >= TY_AGGREGATE) fail_frontend(DIAG_ENUM_TYPE_CAPACITY_EXCEEDED);
    long t = next_enum;
    next_enum = next_enum + 1;
    enum_unit[t] = input_unit;
    enum_name[t] = p;
    enum_name_len[t] = n;
    enum_underlying[t] = base;
    enum_fixed[t] = base != 0;
    if (n) {
        if (tag_count >= 4095) fail_frontend(DIAG_TAG_CAPACITY_EXCEEDED);
        tag_count = tag_count + 1;
        tag_name[tag_count] = p;
        tag_len[tag_count] = n;
        tag_type[tag_count] = t;
    }
    return t;
}

long aggregate_specifier(long is_union) {
    long type_flags = attributes(0);
    validate_type_attributes(type_flags);
    long p = start;
    long n = 0;
    if (token == ID) {
        n = length;
        next();
    }
    long definition = token == '{';
    if (!n && !definition) fail_frontend(DIAG_EXPECTED_A_STRUCT_OR_UNION_TAG_OR_DEFINITION);
    long tag = 0;
    if (n) tag = lookup_tag(p, n);
    if ((definition || token == ';') && tag < tag_base) tag = 0;
    long t = 0;
    long previous = 0;
    if (tag) {
        t = tag_type[tag];
        if (!aggregate(t) || aggregate_union[t - TY_AGGREGATE] != is_union)
            fail_frontend(DIAG_CONFLICTING_STRUCT_OR_UNION_TAG);
        if (definition && aggregate_size[t - TY_AGGREGATE]) previous = t;
    }
    if (!tag || previous) {
        if (next_aggregate >= TY_FUNCTION) fail_frontend(DIAG_AGGREGATE_TYPE_CAPACITY_EXCEEDED);
        t = next_aggregate;
        next_aggregate = next_aggregate + 1;
        aggregate_union[t - TY_AGGREGATE] = is_union;
        aggregate_unit[t - TY_AGGREGATE] = input_unit;
        aggregate_name[t - TY_AGGREGATE] = p;
        aggregate_name_len[t - TY_AGGREGATE] = n;
        if (previous) tag_type[tag] = t;
        else if (n) {
            if (tag_count >= 4095) fail_frontend(DIAG_TAG_CAPACITY_EXCEEDED);
            tag_count = tag_count + 1;
            tag_name[tag_count] = p;
            tag_len[tag_count] = n;
            tag_type[tag_count] = t;
        }
    }
    if (type_flags) type_attributes[t] = type_attributes[t] | (int)type_flags;
    if (tag && !previous && token != '{' && token != ';' && (type_attributes[t] & 4))
        diagnostic("warning: deprecated declaration");
    if (!accept('{')) return t;
    long index = t - TY_AGGREGATE;
    if (aggregate_started[index]) fail_frontend(DIAG_DUPLICATE_STRUCT_OR_UNION_DEFINITION);
    aggregate_started[index] = 1;
    type_definitions = type_definitions + 1;
    descend();
    if (token == '}') fail_frontend(DIAG_STRUCT_OR_UNION_REQUIRES_A_MEMBER);

    long align = 1;
    long size = 0;
    long cursor_bits = 0;
    long last = 0;
    while (token != '}') {
        long mflags = attributes(0);
        if (static_assertion()) continue;
        long requested = requested_alignment();
        long q = read_qualifiers();
        long unnamed = (word("struct") || word("union")) && peek_token() == '{';
        long specifier = qualify(type_specifier(), q);
        unnamed = unnamed && token == ';';
        do {
            if (last && member_array[last] < 0) fail_frontend(DIAG_FLEXIBLE_ARRAY_MUST_BE_LAST);
            long field = specifier;
            declarator_length = 0;
            if (!unnamed && token != ':') {
                field = declarator(specifier, 1);
                mflags = mflags | last_declarator_flags;
            }
            field = split_array(field);
            if (declarator_count < 0 || variable_array(plain(field) % TY_POINTER)) fail_frontend(DIAG_VARIABLE_LENGTH_ARRAY_MEMBER);
            validate_member_attributes(mflags);
            long name = declarator_name;
            long length = declarator_length;
            long count_before_attribute = declarator_count;
            long aligned = member_gnu_alignment();
            declarator_name = name;
            declarator_length = length;
            declarator_count = count_before_attribute;
            long alignment_request = aligned > requested ? aligned : requested;
            long trailing_member = attributes(0);
            if (trailing_member) fail_frontend(DIAG_ATTRIBUTE_CANNOT_BE_APPLIED_TO_TYPE);
            long field_size = width(field);
            long bits = 0;
            long bit_start = 0;
            if (accept(':')) {
                long base = plain(field);
                if (alignment_request || declarator_count || !field_size || base >= TY_POINTER ||
                    aggregate(base) || floating(base) || complex_type(base) || decimal_type(base) ||
                    (qualifiers(field) & 8) || base == TY_NULL || base == TY_VA)
                    fail_frontend(DIAG_INVALID_BIT_FIELD_TYPE_OR_ALIGNMENT);
                long name = declarator_name;
                long len = declarator_length;
                bits = integer_constant();
                declarator_name = name;
                declarator_length = len;
                declarator_count = 0;
                long max_bits = base == TY_BOOL ? 1 : precision(base);
                if (bits < 0 || bits > max_bits || (!bits && len)) fail_frontend(DIAG_INVALID_BIT_FIELD_WIDTH);
                /* SysV x86-64 packs into the current naturally aligned unit
                 * when the entire field fits. Zero width starts a new unit. */
                long unit = field_size * 8;
                if (!is_union) {
                    if (!bits || cursor_bits % unit + bits > unit)
                        cursor_bits = (cursor_bits + unit - 1) & -unit;
                    bit_start = cursor_bits;
                    cursor_bits = cursor_bits + bits;
                    size = (cursor_bits + 7) / 8;
                } else if (size < (bits + 7) / 8) size = (bits + 7) / 8;
                if (size > 1048576) fail_frontend(DIAG_STRUCT_OR_UNION_SIZE_EXCEEDS_CAPACITY);
                if (!len) continue;
            }
            long item = element_type(field);
            member_quals[index] = member_quals[index] | object_quals(item);
            if (aggregate(plain(field)) && flexible[plain(field) - TY_AGGREGATE]) {
                if (!is_union) fail_frontend(DIAG_NESTED_FLEXIBLE_STRUCTURE);
                flexible[index] = 1;
            }
            if (!field_size) fail_frontend(DIAG_MEMBER_REQUIRES_A_COMPLETE_OBJECT_TYPE);
            if (member_count >= 16383) fail_frontend(DIAG_MEMBER_CAPACITY_EXCEEDED);
            member_count = member_count + 1;
            long m = member_count;
            member_name[m] = declarator_name;
            member_len[m] = declarator_length;
            member_type[m] = field;
            member_owner[m] = t;
            member_attributes[m] = (char)mflags;
            if (unnamed) anonymous_parent[plain(field) - TY_AGGREGATE] = m;
            check_member(t, m);
            long count = 0;
            if (token == '[' && peek_token() == ']') {
                if (is_union || !last) fail_frontend(DIAG_INVALID_FLEXIBLE_ARRAY_MEMBER);
                next();
                next();
                flexible[index] = 1;
                count = -1;
                field_size = 0;
            } else count = declarator_count;
            long field_align = object_alignment(field, alignment_request, count);
            member_align[m] = field_align;
            member_array[m] = count;
            if (count > 0) field_size = field_size * count;
            if (field_align > align) align = field_align;
            if (bits) {
                member_bits[m] = bits;
                member_shift[m] = bit_start % (field_size * 8);
                member_offset[m] = (bit_start / 8) & -field_size;
            } else if (is_union) {
                if (size < field_size) size = field_size;
            } else {
                long offset = (size + field_align - 1) & -field_align;
                member_offset[m] = offset;
                size = offset + field_size;
                cursor_bits = size * 8;
            }
            if (size > 1048576) fail_frontend(DIAG_STRUCT_OR_UNION_SIZE_EXCEEDS_CAPACITY);
            if (last) member_next[last] = m;
            else aggregate_first[index] = m;
            last = m;
        } while (accept(','));
        expect(';');
    }
    expect('}');
    if (!last) fail_frontend(DIAG_STRUCT_OR_UNION_REQUIRES_A_MEMBER);
    aggregate_size[index] = (size + align - 1) & -align;
    aggregate_align[index] = align;
    if (previous) {
        if (!compatible_type(previous, t)) fail_frontend(DIAG_INCOMPATIBLE_STRUCT_OR_UNION_REDEFINITION);
        tag_type[tag] = previous;
        t = previous;
    }
    ascend();
    return t;
}

void enumerator(long p, long n, long owner, long member, long value, long repeated, long flags) {
    if (repeated) {
        long i = enum_first[owner];
        while (i) {
            if (same(p, n, enumerator_name[i], enumerator_len[i])) fail_frontend(DIAG_DUPLICATE_ENUMERATOR_NAME);
            i = enumerator_next[i];
        }
    }
    if (enumerator_count == 16383) fail_frontend(DIAG_ENUMERATOR_CAPACITY_EXCEEDED);
    enumerator_count = enumerator_count + 1;
    enumerator_name[enumerator_count] = p;
    enumerator_len[enumerator_count] = n;
    enumerator_value[enumerator_count] = value;
    enumerator_next[enumerator_count] = enum_first[owner];
    enum_first[owner] = enumerator_count;
    if (repeated) return;
    if (tag_base) {
        long l = add_local(p, n, member, -2);
        l_offset[l] = owner;
        l_value[l] = value;
        l_attributes[l] = (char)flags;
    } else {
        if (global(p, n)) fail_frontend(DIAG_DUPLICATE_ENUMERATOR_NAME);
        long g = new_global(p, n, member);
        g_kind[g] = GLOBAL_ENUMERATOR;
        g_size[g] = owner;
        g_value[g] = value;
        g_attributes[g] = (char)flags;
    }
}

long enum_specifier(void) {
    long type_flags = attributes(0);
    validate_type_attributes(type_flags);
    long p = start;
    long n = 0;
    if (token == ID) {
        n = length;
        next();
    }
    long base = 0;
    if (accept(':')) {
        base = type_specifier();
        if (base == TY_NULL || base >= TY_VA || !width(base))
            fail_frontend(DIAG_ENUM_REQUIRES_AN_INTEGER_UNDERLYING_TYPE);
    }
    long definition = token == '{';
    if (!n && !definition) fail_frontend(DIAG_EXPECTED_AN_ENUM_TAG_OR_DEFINITION);
    long tag = 0;
    if (n) tag = lookup_tag(p, n);
    if ((definition || base) && tag < tag_base) tag = 0;
    long owner;
    if (!tag) {
        if (!definition && !base) fail_frontend(DIAG_UNKNOWN_ENUM_TAG);
        owner = new_enum(p, n, base);
    } else {
        owner = tag_type[tag];
        if (aggregate(owner)) fail_frontend(DIAG_TAG_KIND_CONFLICTS_WITH_ENUM);
        if (base && (!enum_fixed[owner] || enum_underlying[owner] != base))
            fail_frontend(DIAG_CONFLICTING_ENUM_UNDERLYING_TYPE);
        if (definition && enum_fixed[owner] && !base)
            fail_frontend(DIAG_ENUM_DEFINITION_MUST_REPEAT_ITS_FIXED_UNDERLYING_TYPE);
    }
    if (type_flags) type_attributes[owner] = type_attributes[owner] | (int)type_flags;
    if (tag && token != '{' && token != ';' && (type_attributes[owner] & 4))
        diagnostic("warning: deprecated declaration");
    if (!accept('{')) return owner;
    long previous = 0;
    if (enum_defined[owner]) {
        if (enum_defined[owner] == 2) fail_frontend(DIAG_DUPLICATE_ENUM_DEFINITION);
        previous = owner;
        owner = new_enum(p, 0, base);
        enum_name_len[owner] = n;
    }
    if (token == '}') fail_frontend(DIAG_ENUM_DEFINITION_REQUIRES_AN_ENUMERATOR);
    enum_defined[owner] = 2;
    type_definitions = type_definitions + 1;

    long first_local = local_count + 1;
    long first_global = globals + 1;
    long fits_int = 1;
    long negative = 0;
    long source_type = TY_INT;
    long value = -1;
    unsigned long maximum = 0;
    long minimum = 0;
    do {
        if (token != ID) fail_frontend(DIAG_EXPECTED_AN_ENUMERATOR_NAME);
        long member_name_pos = start;
        long member_name_len = length;
        next();
        long eflags = attributes(0);
        validate_object_attributes(eflags);
        if (accept('=')) {
            value = integer_constant();
            source_type = result;
        } else {
            if (unsigned_type(source_type) && (unsigned long)value == ~0ul)
                fail_frontend(DIAG_IMPLICIT_ENUMERATOR_OVERFLOWS);
            if (!unsigned_type(source_type) && value == 9223372036854775807)
                source_type = TY_ULONG;
            value = (long)((unsigned long)value + 1ul);
        }
        if (base && !integer_fits(value, source_type, base))
            fail_frontend(DIAG_ENUMERATOR_IS_OUT_OF_RANGE_FOR_ITS_UNDERLYING_TYPE);
        long member = source_type;
        if (base) member = owner;
        else if (integer_fits(value, source_type, TY_INT)) member = TY_INT;
        else {
            fits_int = 0;
            if (!integer_fits(value, source_type, source_type)) {
                if (unsigned_type(source_type)) member = TY_ULONG;
                else member = TY_LONG;
            }
        }
        enumerator(member_name_pos, member_name_len, owner, member, value, previous, eflags);
        if (!unsigned_type(source_type) && value < 0) {
            negative = 1;
            if (value < minimum) minimum = value;
        } else if ((unsigned long)value > maximum) {
            maximum = value;
        }
        if (base) source_type = base;
        else source_type = member;
    } while (accept(',') && token != '}');
    expect('}');
    enum_defined[owner] = 1;
    if (!base && negative) {
        if (maximum > 9223372036854775807ul) fail_frontend(DIAG_ENUM_HAS_NO_REPRESENTABLE_UNDERLYING_TYPE);
        if (minimum >= -2147483648 && maximum <= 2147483647ul) enum_underlying[owner] = TY_INT;
        else enum_underlying[owner] = TY_LONG;
    } else if (!base && maximum <= 0xfffffffful) {
        enum_underlying[owner] = TY_UINT;
    } else if (!base) enum_underlying[owner] = TY_ULONG;
    if (previous) {
        if (!compatible_enum(previous, owner)) fail_frontend(DIAG_DUPLICATE_ENUM_DEFINITION_IS_INCOMPATIBLE);
        return previous;
    }
    if (!fits_int) {
        while (first_local <= local_count) {
            if (l_array[first_local] == -2 && l_offset[first_local] == owner)
                l_type[first_local] = owner;
            first_local = first_local + 1;
        }
        while (first_global <= globals) {
            if (g_kind[first_global] == GLOBAL_ENUMERATOR && g_size[first_global] == owner)
                g_type[first_global] = owner;
            first_global = first_global + 1;
        }
    }
    return owner;
}

long static_assertion(void) {
    if (!keyword("static_assert") && !keyword("_Static_assert")) return 0;
    expect('(');
    if (!integer_constant()) fail_frontend(DIAG_STATIC_ASSERTION_FAILED);
    if (accept(',')) {
        if (token != STR) fail_frontend(DIAG_EXPECTED_A_STATIC_ASSERTION_MESSAGE);
        while (token == STR) next();
    }
    expect(')');
    expect(';');
    return 1;
}

void clear_data_fixes(long at, long size) {
    long start_offset = at - data_base;
    long i = 0;
    while (i < data_fix_count) {
        long site = data_fix_site[i];
        if (site >= start_offset && site < start_offset + size) {
            data_fix_count = data_fix_count - 1;
            data_fix_site[i] = data_fix_site[data_fix_count];
            data_fix_symbol[i] = data_fix_symbol[data_fix_count];
            data_fix_addend[i] = data_fix_addend[data_fix_count];
        } else {
            i = i + 1;
        }
    }
}

/* During a local array initializer the final frame offset is unknown.
 * Use a saved base pointer until the last designator fixes the extent. */
long init_slot;

void init_address(long at) {
    if (at < 0) local_address(at);
    else {
        frame_operand(0x8b48, 2, init_slot);
        if (at) {
            insn(0x0548);
            bytes(at, 4);
        }
    }
}

void init_destination(long at) {
    push();
    init_address(at);
    insn(0xc18948);
    pop(0x58);
}

void init_store(long t, long at) {
    if (t == TY_EXT) {
        init_destination(at);
        copy_object(10);
    } else if (complex_type(t) || decimal_type(t)) {
        init_destination(at);
        copy_object(width(t));
    } else if (at < 0) store_at(width(t), 1, at);
    else {
        init_destination(at);
        store(width(t));
    }
}

void zero_object(long at, long size) {
    if (at >= data_base) {
        clear_data_fixes(at, size);
        long i = 0;
        while (i < size) {
            data[at - data_base + i] = 0;
            i = i + 1;
        }
    } else {
        init_address(at);
        insn(0xc78948);
        immediate(size);
        insn(0xc18948);
        insn(0xc031);
        insn(0xaaf3);
    }
}

void initialize_field(long m, long at, long ready) {
    long braces = !ready && accept('{');
    long empty = braces && token == '}';
    long t = plain(member_type[m]);
    if (at >= data_base) {
        unsigned long value = empty ? 0 : integer_constant();
        if (constexpr_init && !empty) {
            long shift = 64 - member_bits[m];
            unsigned long high = value << shift;
            if (!integer_fits(value, result, t) ||
                (unsigned_type(t) ? (high >> shift) != value : ((long)high >> shift) != (long)value))
                fail_frontend(DIAG_CONSTEXPR_INITIALIZER_IS_OUT_OF_RANGE);
        }
        if (t == TY_BOOL) value = value != 0;
        long i = 0;
        while (i < member_bits[m]) {
            long bit = member_shift[m] + i;
            long pos = at - data_base + bit / 8;
            long mask = 1 << (bit % 8);
            data[pos] = (data[pos] & ~mask) | (value & 1 ? mask : 0);
            value = value >> 1;
            i = i + 1;
        }
    } else {
        if (ready) {
            convert(t);
            init_destination(at);
        } else {
            init_address(at);
            push();
            if (empty) immediate(0);
            else {
                expression(1);
                convert(t);
            }
            pop(0x59);
        }
        write_field(m);
    }
    if (braces) {
        if (!empty) accept(',');
        expect('}');
    }
}

long char_array(long t);

/* Grow a global inferred array while relocating data allocated by nested
 * initializers (for example string literals) past the new array end. */
void grow_global_array(long at, long old_size, long new_size) {
    if (new_size <= old_size) return;
    long base = at - data_base;
    long old_end = base + old_size;
    long new_end = base + new_size;
    long growth = new_end - old_end;
    long cur = dc;
    if (cur < old_end) cur = old_end;
    long len = cur - old_end;
    if (new_end + len > 1048576) fail_frontend(DIAG_GLOBAL_STORAGE_CAPACITY_EXCEEDED);
    long i = len;
    while (i > 0) {
        i = i - 1;
        data[new_end + i] = data[old_end + i];
    }
    i = old_end;
    while (i < new_end) {
        data[i] = 0;
        i = i + 1;
    }
    dc = new_end + len;
    long d = 0;
    while (d < data_fix_count) {
        if (data_fix_site[d] >= old_end && data_fix_site[d] < cur)
            data_fix_site[d] = (int)(data_fix_site[d] + growth);
        if (data_fix_symbol[d] < 0) {
            long off = data_fix_addend[d];
            if (off >= old_end && off < cur) data_fix_addend[d] = off + growth;
        }
        d = d + 1;
    }
    long l = 0;
    while (l < literal_count) {
        long off = literal_offsets[l];
        if (off >= old_end && off < cur) literal_offsets[l] = (int)(off + growth);
        l = l + 1;
    }
}

long aggregate_source(long t) {
    if (token != ID || (peek_token() != ',' && peek_token() != '}')) return 0;
    long l = local(start, length);
    long src = l ? l_type[l] : g_source_type[global(start, length)];
    return compatible_type(plain(src), t);
}

/* An elided list leaves its final comma for the enclosing list. A fresh
 * designator belongs to the nearest explicit brace. A designator chain,
 * however, resumes at the next sibling of the deepest selected object. */
long initializer_list(long t, long count, long at, long nested, long ready) {
    descend();
    t = plain(t);
    long member = aggregate(t) ? aggregate_first[t - TY_AGGREGATE] : 0;
    long index = 0;
    long high = 0;
    for (;;) {
        long designated = !ready && (token == '[' || token == '.');
        long item = t;
        long n = 0;
        long field = 0;
        long place = at;
        long more = 0;
        if (count) {
            if (designated) {
                expect('[');
                index = integer_constant();
                expect(']');
            }
            if (index < 0 || (count > 0 && index >= count) || index >= 1048576 / width(t))
                fail_frontend(DIAG_ARRAY_INITIALIZER_INDEX_OUT_OF_RANGE);
            place = at + index * width(t);
            index = index + 1;
            if (index > high) {
                if (count < 0 && at >= data_base)
                    grow_global_array(at, high * width(t), index * width(t));
                high = index;
            }
            more = index < count;
        } else if (aggregate(t)) {
            if (designated) {
                expect('.');
                if (token != ID) fail_frontend(DIAG_EXPECTED_AN_INITIALIZER_MEMBER);
                member = lookup_member(t, start, length);
                if (!member) fail_frontend(DIAG_UNKNOWN_MEMBER);
                next();
            }
            if (!member) fail_frontend(DIAG_TOO_MANY_MEMBER_INITIALIZERS);
            place = at + field_offset(t, member);
            if (constexpr_init) union_path(t, member, place, 1);
            item = plain(member_type[member]);
            n = member_array[member];
            if (n < 0) fail_frontend(DIAG_CANNOT_INITIALIZE_FLEXIBLE_ARRAY);
            if (member_bits[member]) field = member;
            member = next_field(t, member);
            more = member != 0;
        } else if (designated) fail_frontend(DIAG_DESIGNATOR_REQUIRES_AGGREGATE_OR_ARRAY);

        if (!n && array_type(item)) {
            n = bound[item - TY_ARRAY];
            item = plain(element[item - TY_ARRAY]);
        }
        long chain = designated && (token == '[' || token == '.');
        if (designated && !chain) expect('=');
        if (chain && !n && !aggregate(item)) fail_frontend(DIAG_INVALID_NESTED_DESIGNATOR);
        if (field) initialize_field(field, place, ready);
        else if (chain) initializer_list(item, n, place, 1, 0);
        else if (!ready && (token == '{' ||
                 (place >= data_base && !n && aggregate(item) && aggregate_source(item)) ||
                 (n && string_array_possible(item) && token == STR))) {
            initializer(item, n, place);
        } else if (n) initializer_list(item, n, place, 1, ready);
        else if (aggregate(item)) {
            /* Parse a local expression once: it can copy the whole object
             * or provide the first value of an elided subaggregate. */
            if (!ready && place < data_base && token != STR) {
                expression(1);
                ready = 1;
            }
            if (ready && plain(result) == item) {
                rvalue();
                init_destination(place);
                copy_object(width(item));
            } else initializer_list(item, 0, place, 1, ready);
        } else if (ready) {
            convert(item);
            init_store(item, place);
        } else initializer(item, 0, place);
        ready = 0;
        if (token != ',') break;
        if (nested && (!more || peek_token() == '}' || peek_token() == '[' || peek_token() == '.')) break;
        next();
        if (token == '}') break;
        if (!count && !aggregate(t)) fail_frontend(DIAG_TOO_MANY_SCALAR_INITIALIZERS);
    }
    ascend();
    return high;
}

long char_array(long t) {
    t = plain(t);
    return t == TY_CHAR || t == TY_UCHAR;
}

void initialize_string(long at, long count, long offset) {
    long elem = string_elem_bytes;
    long total = count * elem;
    long size = dc - offset;
    if (size > total + elem) fail_frontend(DIAG_STRING_TOO_LONG_FOR_CHARACTER_ARRAY);
    if (at >= data_base) {
        dc = offset;
        clear_data_fixes(at, total);
        long i = 0;
        while (i < total) {
            data[at - data_base + i] = i < size ? data[offset + i] : 0;
            i = i + 1;
        }
    } else {
        long copy = total < size ? total : size;
        if (total > copy) zero_object(at + copy, total - copy);
        init_address(at);
        insn(0xc18948);
        long address = data_base + merge_literal(offset);
        object_address(data_base - address - 1, address);
        copy_object(copy);
    }
}

void write_scalar(long at, long t, long value) {
    if (scalar_base(t) == TY_BOOL) value = value != 0;
    if (t == TY_EXT) ext_write(at, value);
    else if (complex_type(t)) complex_write(at, t, value);
    else if (decimal_type(t)) decimal_write(at, t, value);
    else put(data, at - data_base, value, width(t));
}

void initializer(long t, long count, long at) {
    if (!count && array_type(t)) {
        count = bound[t - TY_ARRAY];
        t = element[t - TY_ARRAY];
    }
    t = plain(t);
    if (count < 0) fail_frontend(DIAG_CANNOT_INITIALIZE_FLEXIBLE_ARRAY);
    if (count && string_array_possible(t) &&
        (token == STR || (token == '{' && peek_token() == STR))) {
        long braces = accept('{');
        long literal = string_data();
        if (!string_array_compatible(t)) fail_frontend(DIAG_INCOMPATIBLE_STRING_LITERAL_TYPE);
        initialize_string(at, count, literal);
        if (braces) {
            accept(',');
            expect('}');
        }
        return;
    }
    if (accept('{')) {
        long size = width(t);
        if (count) size = size * count;
        zero_object(at, size);
        if (constexpr_init && !count && aggregate(t) && aggregate_union[t - TY_AGGREGATE] && token == '}')
            select_union(at, aggregate_first[t - TY_AGGREGATE]);
        if (token != '}') {
            initializer_list(t, count, at, 0, 0);
        }
        expect('}');
        return;
    }
    if (count) fail_frontend(DIAG_ARRAY_INITIALIZER_REQUIRES_BRACES);
    if (at >= data_base) {
        if (aggregate(t)) {
            long mark[8];
            mark_output(mark);
            long saved = constant_context;
            constant_context = 1;
            expression(1);
            constant_context = saved;
            if (lvalue != 2 || !compatible_type(plain(result), t))
                fail_frontend(DIAG_STATIC_AGGREGATE_INITIALIZER_REQUIRES_BRACES);
            long i = 0;
            while (i < width(t)) {
                data[at - data_base + i] = data[const_value - data_base + i];
                i = i + 1;
            }
            long end = union_count;
            discard_output(mark);
            if (constexpr_init) {
                i = 0;
                while (i < end) {
                    long off = union_at[i] - const_value;
                    if (off >= 0 && off < width(t)) select_union(at + off, union_field[i]);
                    i = i + 1;
                }
            }
            return;
        }
        if (t == TY_VA) fail_frontend(DIAG_STATIC_AGGREGATE_INITIALIZER_REQUIRES_BRACES);
        if (t >= TY_POINTER || t == TY_NULL) {
            clear_data_fixes(at, 8);
            long before = data_fix_count;
            static_pointer_initializer(t, at);
            if (constexpr_init && (before != data_fix_count || data_word(at, 8))) fail_frontend(DIAG_CONSTEXPR_POINTER_MUST_BE_NULL);
            return;
        }
        long value = constexpr_init ? constexpr_value(t) :
            scalar_constant(floating(t) || complex_type(t) || decimal_type(t) ? t : 0);
        write_scalar(at, t, value);
        return;
    }
    if (aggregate(t)) {
        init_address(at);
        push();
    }
    expression(1);
    if (aggregate(t)) {
        if (!compatible_type(plain(result), t)) fail_frontend(DIAG_INCOMPATIBLE_AGGREGATE_INITIALIZER);
        rvalue();
        pop(0x59);
        copy_object(width(t));
    } else {
        convert(t);
        init_store(t, at);
    }
}

/* Finish an array of unknown bound without parsing expressions twice.
 * Global storage grows monotonically. For locals patch the base address
 * and zero-fill length after the largest initialized index is known. */
long infer_array(long t, long align, long l, long g) {
    if (l != -1 && !infer_no_equals) expect('=');
    if (!width(t)) fail_frontend(DIAG_INCOMPLETE_ARRAY_ELEMENT);
    long at = 0;
    if (!l) {
        at = allocate(0, align, 1);
        g_kind[g] = GLOBAL_ARRAY;
        g_address[g] = at;
    }
    long count;
    long literal = -1;
    long saved = init_slot;
    long base_site = 0;
    long size_site = 0;
    if (string_array_possible(t) && (token == STR || (token == '{' && peek_token() == STR))) {
        long braces = accept('{');
        literal = string_data();
        if (!string_array_compatible(t)) fail_frontend(DIAG_INCOMPATIBLE_STRING_LITERAL_TYPE);
        count = (dc - literal) / string_elem_bytes;
        if (braces) {
            accept(',');
            expect('}');
        }
    } else {
        expect('{');
        if (token == '}') fail_frontend(DIAG_EMPTY_INITIALIZER_CANNOT_DETERMINE_ARRAY_SIZE);
        if (l) {
            init_slot = reserve_frame(TY_LONG, 0);
            if (l > 0) l_offset[l] = init_slot;
            insn(0x858d48);  /* lea rax, [rbp + offset] */
            base_site = pc;
            bytes(0, 4);
            store_at(8, 1, init_slot);
            insn(0xc78948);
            byte(0xb9);
            size_site = pc;
            bytes(0, 4);
            insn(0xc031);
            insn(0xaaf3);
        }
        count = initializer_list(t, -1, at, 0, 0);
        expect('}');
    }
    if (l) {
        reserve_frame(t, count);
        frame = (frame + align - 1) & -align;
        if (l > 0) {
            l_offset[l] = -frame;
            l_array[l] = count;
        }
        if (literal >= 0) initialize_string(-frame, count, literal);
        else {
            put(code, base_site, -frame, 4);
            put(code, size_site, width(t) * count, 4);
        }
        init_slot = saved;
    } else {
        g_size[g] = count * width(t);
        g_declared_count[g] = count;
    }
    return count;
}

void statement(void);

long declaration_start(void) {
    return typename() || word("alignas") || word("_Alignas") || word("typedef") ||
           word("constexpr") || word("auto") || word("static") || word("extern") ||
           word("register") || word("inline") || word("_Noreturn") ||
           word("_Thread_local") || word("thread_local");
}

void unwind_vla(long from, long target) {
    long saved = 0;
    while (from != target) {
        if (!from) fail_frontend(DIAG_JUMP_INTO_SCOPE_OF_VARIABLE_LENGTH_ARRAY);
        if (vla_saved[from]) saved = vla_saved[from];
        from = vla_parent[from];
    }
    if (!saved) return;
    insn(0xa58b48);  /* mov rsp, [rbp + saved] */
    bytes(saved, 4);
}

void leave_vlas(long target) {
    unwind_vla(vla_top, target);
    vla_top = target;
}

void enter_vla(long saved) {
    if (vla_count == 4095) fail_frontend(DIAG_VARIABLE_LENGTH_ARRAY_CAPACITY_EXCEEDED);
    vla_count = vla_count + 1;
    vla_parent[vla_count] = vla_top;
    vla_saved[vla_count] = saved;
    vla_top = vla_count;
}

void local_vla(long p, long n, long t, long count) {
    long i = add_local(p, n, t, count);
    long saved = reserve_frame(TY_LONG, 0);
    l_offset[i] = reserve_frame(TY_LONG, 0);
    enter_vla(saved);
    insn(0xa58948);  /* mov [rbp + saved], rsp */
    bytes(saved, 4);
    runtime_size(count);
    long zero = accept('=');
    if (zero) {
        if (!accept('{') || !accept('}')) fail_frontend(DIAG_VARIABLE_LENGTH_ARRAY_REQUIRES_EMPTY_INITIALIZER);
        insn(0xc18948);  /* rcx = byte count */
    }
    insn(0xc42948);  /* sub rsp, rax */
    insn(0xf0e48348); /* align for calls */
    insn(0xe08948);
    store_at(8, 1, l_offset[i]);
    if (zero) {
        insn(0xc78948);
        insn(0xc031);
        insn(0xaaf3);
    }
}

long global_declarator(long t, long requested, long alias, long readonly, long flags, long tls,
                       long storage, long allow_body);

void local_declarator(long t, long requested, long alias, long readonly,
                      long storage, long tls, long flags) {
    long p = declarator_name;
    long n = declarator_length;
    if (variable_array(plain(t) % TY_POINTER) && (alias || declarator_count >= 0)) enter_vla(0);
    if (alias) {
        validate_object_attributes(flags);
        long old = local(p, n);
        if (old > scope_start) {
            if (l_array[old] != -1 || l_type[old] != t || variable_array(plain(t) % TY_POINTER))
                fail_frontend(DIAG_CONFLICTING_TYPEDEF_DECLARATION);
            l_attributes[old] = (char)(l_attributes[old] | flags);
            return;
        }
        long li = add_local(p, n, t, -1);
        l_attributes[li] = (char)flags;
        return;
    }
    if (function_type(t)) {
        validate_function_attributes(flags);
        if (storage & ST_STATIC) fail_frontend(DIAG_INVALID_STATIC_FUNCTION_DECLARATION);
        if (storage & ST_REGISTER) fail_frontend(DIAG_INVALID_FUNCTION_STORAGE_CLASS);
        if (token == '=') fail_frontend(DIAG_FUNCTION_DECLARATION_CANNOT_HAVE_AN_INITIALIZER);
        long save_p = declarator_name;
        long save_n = declarator_length;
        global_declarator(t, requested, 0, 0, flags, tls, storage & ST_EXTERN, 0);
        bind_external(save_p, save_n, t, 0);
        declarator_name = save_p;
        declarator_length = save_n;
        return;
    }
    validate_object_attributes(flags);
    if (storage & ST_EXTERN) {
        if (readonly) fail_frontend(DIAG_INVALID_CONSTEXPR_DECLARATION);
        if (token == '=') fail_frontend(DIAG_BLOCK_SCOPE_EXTERN_DECLARATION_CANNOT_HAVE_INITIALIZER);
        long save_p = declarator_name;
        long save_n = declarator_length;
        global_declarator(t, requested, 0, 0, flags, tls, ST_EXTERN, 0);
        bind_external(save_p, save_n, t, declarator_count);
        declarator_name = save_p;
        declarator_length = save_n;
        return;
    }
    if (storage & ST_STATIC) {
        if (!readonly && !(qualifiers(element_type(t)) & 1))
            g_inline_violation[active_function] = 1;
        if (declarator_count < -1) fail_frontend(DIAG_STATIC_LOCAL_VARIABLE_LENGTH_ARRAY);
        long save_p = declarator_name;
        long save_n = declarator_length;
        long pos = append_internal_name();
        long len = synthetic_length;
        declarator_name = pos;
        declarator_length = len;
        global_declarator(t, requested, 0, readonly, 0, tls, ST_STATIC, 0);
        declarator_name = save_p;
        declarator_length = save_n;
        long g = global(pos, len);
        long count = 0;
        if (g_kind[g] == GLOBAL_ARRAY) count = g_size[g] / width(t);
        add_local_backing(save_p, save_n, t, count, g, 0);
        return;
    }
    long count = declarator_count;
    if (readonly && count >= -1) {
        expect('=');
        long at = literal_data(t, count, CL_CONST, alignment(t));
        count = literal_count_bound;
        long align = object_alignment(t, requested, count);
        long i = add_local(p, n, t, count);
        frame = (frame + align - 1) & -align;
        l_offset[i] = -frame;
        l_const[i] = !count;
        if (!count) l_value[i] = object_value(plain(t), at);
        l_register[i] = storage & ST_REGISTER;
        object_address(data_base - at - 1, at);
        init_destination(-frame);
        copy_object(width(t) * (count ? count : 1));
        return;
    }
    if (count == -1) {
        infer_array(t, object_alignment(t, requested, 1), add_local(p, n, t, -3), 0);
        return;
    }
    long align = object_alignment(t, requested, count);
    if (count < 0) {
        if (readonly) fail_frontend(DIAG_CONSTEXPR_VARIABLE_LENGTH_ARRAY);
        local_vla(p, n, t, count);
        return;
    }
    long i = add_local(p, n, t, count);
    if (storage & ST_REGISTER) l_register[i] = 1;
    frame = (frame + align - 1) & -align;
    l_offset[i] = -frame;
    if (accept('=')) {
        initializer(t, count, l_offset[i]);
    }
}

void auto_declaration(long qual, long requested, long readonly, long storage, long tls, long flags) {
    long tape[AUTO_WORDS];
    long mark[8];
    long p = declarator_name;
    long n = declarator_length;
    long definitions = type_definitions;
    long saved_frame = frame;
    long fixes = data_fix_count;
    long replay = !active_function || readonly || (storage & ST_STATIC);
    if (replay) {
        mark_output(mark);
        auto_tokens = tape;
        auto_pos = -1;
        auto_used = 0;
    }
    auto_name = p;
    auto_length = n;
    expect('=');
    expression(1);
    rvalue();
    auto_length = 0;
    long t = result;
    if (!width(t) || t == TY_VA || definitions != type_definitions) fail_frontend(DIAG_INVALID_AUTO_INITIALIZER);
    if (token == ',') fail_frontend(DIAG_INVALID_AUTO_DECLARATOR);
    long declared = qualify(t, qual | readonly);
    if (!replay) {
        long align = object_alignment(declared, requested, 0);
        long i = add_local(p, n, declared, 0);
        frame = (frame + align - 1) & -align;
        l_offset[i] = -frame;
        l_register[i] = storage & ST_REGISTER;
        if (aggregate(t)) {
            init_destination(-frame);
            copy_object(width(t));
        } else init_store(t, -frame);
        return;
    }
    discard_output(mark);
    frame = saved_frame;
    data_fix_count = fixes;
    declarator_name = p;
    declarator_length = n;
    declarator_count = 0;
    if (auto_used >= AUTO_WORDS) fail_frontend(DIAG_AUTO_INITIALIZER_TOKEN_CAPACITY_EXCEEDED);
    token_fields(tape + auto_used, 0);
    auto_used = auto_used + 10;
    auto_pos = 0;
    next();
    if (active_function) local_declarator(declared, requested, 0, readonly, storage, tls, flags);
    else global_declarator(declared, requested, 0, readonly, flags, tls, storage, 0);
    auto_tokens = 0;
    auto_used = auto_pos = 0;
}

void declaration(long flags) {
    long requested = 0;
    long alias = 0;
    long readonly = 0;
    long inferred = 0;
    long tls = 0;
    long storage = 0;
    long qual = 0;
    long base = 0;
    long tag = 0;
    long definitions = type_definitions;
    for (;;) {
        if (word("alignas") || word("_Alignas")) {
            long r = requested_alignment();
            if (r > requested) requested = r;
        } else if (word("typedef")) {
            if (alias) fail_frontend(DIAG_DUPLICATE_TYPEDEF);
            alias = 1;
            next();
        } else if (word("static")) {
            if (storage) fail_frontend(DIAG_CONFLICTING_STORAGE_CLASS);
            storage = storage | ST_STATIC;
            next();
        } else if (word("extern")) {
            if (storage) fail_frontend(DIAG_CONFLICTING_STORAGE_CLASS);
            storage = storage | ST_EXTERN;
            next();
        } else if (word("register")) {
            if (storage) fail_frontend(DIAG_CONFLICTING_STORAGE_CLASS);
            storage = storage | ST_REGISTER;
            next();
        } else if (word("inline")) {
            flags = flags | 32;
            next();
        } else if (word("_Noreturn")) {
            flags = flags | 16;
            next();
        } else if (word("constexpr")) {
            if (readonly) fail_frontend(DIAG_DUPLICATE_CONSTEXPR);
            readonly = 1;
            next();
        } else if (word("auto")) {
            if (inferred) fail_frontend(DIAG_DUPLICATE_AUTO);
            inferred = 1;
            next();
        } else if (word("_Thread_local") || word("thread_local")) {
            if (tls) fail_frontend(DIAG_DUPLICATE_THREAD_LOCAL);
            tls = 1;
            next();
        } else if (word("const") || word("volatile") || word("restrict") ||
                   (word("_Atomic") && peek_token() != '(')) {
            qual = qual | read_qualifiers();
        } else if (!base && (!inferred || typename())) {
            tag = word("enum") || word("struct") || word("union");
            base = type_specifier();
        } else break;
    }
    if (inferred && (alias || (base && (!active_function || tls || storage)) ||
        (active_function && (storage & ST_EXTERN)))) fail_frontend(DIAG_INVALID_AUTO_DECLARATION);
    if (base) {
        inferred = 0;
        base = qualify(base, qual);
    } else {
        if (readonly && (qual & 14)) fail_frontend(DIAG_INVALID_CONSTEXPR_DECLARATION);
        inferred = 1;
    }
    if (alias && (readonly || tls || storage || inferred)) fail_frontend(DIAG_INVALID_TYPEDEF_DECLARATION);
    if (readonly && definitions != type_definitions)
        fail_frontend(DIAG_TYPE_DEFINITION_IN_CONSTEXPR_DECLARATION);
    if (tls && (alias || readonly || (storage & ST_REGISTER)))
        fail_frontend(DIAG_INVALID_THREAD_LOCAL_DECLARATION);
    if (tls && active_function && !(storage & (ST_STATIC | ST_EXTERN)))
        fail_frontend(DIAG_BLOCK_SCOPE_THREAD_LOCAL_REQUIRES_STATIC_OR_EXTERN);
    if (requested && alias) fail_frontend(DIAG_INVALID_ALIGNED_DECLARATION);
    if (tag && !alias && !readonly && !tls && !storage && accept(';')) return;
    long first = 1;
    do {
        /* Only the specifiers are shared. Restart pointer parsing after each comma. */
        long t = declarator(base, active_function ? 4 : alias ? -1 : 3);
        long declared = last_declarator_flags;
        long extra = attributes(0);
        if (extra) {
            if (!alias && (function_type(t) || function_type(plain(t) - TY_POINTER)) &&
                !(extra & ~(64 | 128))) {
                /* Function-only attributes may follow a function declarator. */
            } else if (extra & (64 | 128)) {
                fail_frontend(DIAG_FUNCTION_ATTRIBUTE_REQUIRES_A_FUNCTION_TYPE);
            } else {
                fail_frontend(DIAG_ATTRIBUTE_CANNOT_BE_APPLIED_TO_TYPE);
            }
        }
        long dflags = flags | declared | extra;
        if ((dflags & 48) && (alias || !function_type(t)))
            fail_frontend(DIAG_FUNCTION_SPECIFIER_REQUIRES_A_FUNCTION_DECLARATION);
        if ((dflags & 192) && !function_type(t) && !function_type(plain(t) - TY_POINTER))
            fail_frontend(DIAG_FUNCTION_ATTRIBUTE_REQUIRES_A_FUNCTION_TYPE);
        if (!alias) t = split_array(t);
        if (readonly && !first) fail_frontend(DIAG_CONSTEXPR_REQUIRES_ONE_DECLARATOR);
        if (readonly && t) {
            if (function_type(t) || (object_quals(t) & 14) || (storage & ST_EXTERN))
                fail_frontend(DIAG_INVALID_CONSTEXPR_DECLARATION);
            t = qualify(t, 1);
        }
        if (inferred && (t || !first)) fail_frontend(DIAG_INVALID_AUTO_DECLARATOR);
        if (inferred) {
            validate_object_attributes(dflags);
            auto_declaration(qual, requested, readonly, storage, tls, dflags);
        } else if (active_function)
            local_declarator(t, requested, alias, readonly, storage, tls, dflags);
        else if (global_declarator(t, requested, alias, readonly, dflags, tls,
                                   storage, 1)) {
            if (!first) fail_frontend(DIAG_FUNCTION_DEFINITION_IN_DECLARATION_LIST);
            return;
        }
        first = 0;
    } while (accept(','));
    expect(';');
}

long label_index(void) {
    long i = 0;
    while (i < label_count) {
        if (same(start, length, label_name[i], label_len[i])) return i;
        i = i + 1;
    }
    if (label_count >= 4096) fail_frontend(DIAG_LABEL_CAPACITY_EXCEEDED);
    label_count = label_count + 1;
    label_name[i] = start;
    label_len[i] = length;
    label_address[i] = 0;
    label_pending[i] = 0;
    return i;
}

long named_label(long flags) {
    if (token != ID || peek_token() != ':') return 0;
    long i = label_index();
    if (label_address[i]) fail_frontend(DIAG_DUPLICATE_LABEL);
    label_attributes[i] = (char)flags;
    label_address[i] = pc;
    label_vla[i] = vla_top;
    if (vla_top && label_pending[i]) fail_frontend(DIAG_JUMP_INTO_SCOPE_OF_VARIABLE_LENGTH_ARRAY);
    long site = label_pending[i];
    while (site) {
        long next_site = signed_word(site);
        patch(site, pc);
        site = next_site;
    }
    label_pending[i] = 0;
    next();
    expect(':');
    return 1;
}

void go_to(void) {
    if (token != ID) fail_frontend(DIAG_EXPECTED_A_LABEL_NAME);
    long i = label_index();
    next();
    expect(';');
    long site = jump(0xe9);
    if (vla_top) {
        if (exit_count == 4096) fail_frontend(DIAG_VLA_GOTO_CAPACITY_EXCEEDED);
        exit_site[exit_count] = site;
        exit_label[exit_count] = i;
        exit_vla[exit_count] = vla_top;
        exit_count = exit_count + 1;
    } else if (label_address[i]) {
        if (label_vla[i]) fail_frontend(DIAG_JUMP_INTO_SCOPE_OF_VARIABLE_LENGTH_ARRAY);
        patch(site, label_address[i]);
    } else {
        put(code, site, label_pending[i], 4);
        label_pending[i] = site;
    }
}

long case_label(void) {
    long is_case = keyword("case");
    if (!is_case && !keyword("default")) return 0;
    if (!switch_type) fail_frontend(DIAG_CASE_OR_DEFAULT_OUTSIDE_A_SWITCH);
    if (vla_top != switch_vla) fail_frontend(DIAG_JUMP_INTO_SCOPE_OF_VARIABLE_LENGTH_ARRAY);
    if (is_case) {
        long value = integer_constant();
        if (switch_type == TY_UINT) value = (unsigned int)value;
        if (switch_type == TY_INT) value = (int)value;
        if (bitint(switch_type)) value = narrow_bits(switch_type, value);
        long i = switch_base;
        while (i < case_count) {
            if (case_value[i] == value) fail_frontend(DIAG_DUPLICATE_CASE_VALUE);
            i = i + 1;
        }
        if (case_count >= 8192) fail_frontend(DIAG_CASE_LABEL_CAPACITY_EXCEEDED);
        case_value[case_count] = value;
        case_target[case_count] = pc;
        case_count = case_count + 1;
    } else {
        if (switch_default) fail_frontend(DIAG_DUPLICATE_DEFAULT_LABEL);
        switch_default = pc;
    }
    expect(':');
    return 1;
}

void block(long function_body) {
    long outer = vla_top;
    long saved = scope_start;
    long count = local_count;
    long saved_tag_base = tag_base;
    long tags = tag_count;
    if (!function_body) {
        scope_start = count;
        tag_base = tags + 1;
    }
    expect('{');
    while (token && token != '}') {
        long flags = attributes(1);
        if (flags & 1) continue;
        if (flags && token == ID && peek_token() == ':') {
            validate_object_attributes(flags);
            named_label(flags);
            continue;
        }
        if (case_label() || named_label(0) || static_assertion()) continue;
        if (declaration_start()) declaration(flags);
        else {
            validate_statement_attributes(flags);
            statement();
        }
    }
    expect('}');
    leave_vlas(outer);
    local_count = count;
    scope_start = saved;
    tag_base = saved_tag_base;
    tag_count = tags;
}

void test(void) {
    expression_list();
    rvalue();
    if (!width(result) || aggregate(result)) fail_frontend(DIAG_INVALID_CONDITION);
    truth_test(result);
}

void loop_body(long target) {
    long previous = loop_target;
    long old_break = break_vla;
    long old_continue = continue_vla;
    break_vla = continue_vla = vla_top;
    loop_target = target;
    statement();
    break_vla = old_break;
    continue_vla = old_continue;
    patch(jump(0xe9), target);
    loop_target = previous;
}

void patch_breaks(long base) {
    while (break_count > base) {
        break_count = break_count - 1;
        patch(breaks[break_count], pc);
    }
}

void switch_statement(void) {
    expect('(');
    test();
    if (floating(result) || complex_type(result) || decimal_type(result) ||
        result >= TY_POINTER || result == TY_NULL)
        fail_frontend(DIAG_SWITCH_REQUIRES_AN_INTEGER);
    long t = promote(result);
    expect(')');
    long dispatch = jump(0xe9);
    long previous_type = switch_type;
    long previous_base = switch_base;
    long previous_default = switch_default;
    long base = case_count;
    long break_base = break_count;
    switch_type = t;
    switch_base = base;
    switch_default = 0;
    long old_break = break_vla;
    long old_switch = switch_vla;
    break_vla = switch_vla = vla_top;
    statement();
    break_vla = old_break;
    switch_vla = old_switch;
    long exit = jump(0xe9);
    patch(dispatch, pc);

    // The controlling expression reaches dispatch in RAX.
    long wide = width(t) == 8;
    long i = base;
    while (i < case_count) {
        long value = case_value[i];
        if (optimize && value >= -128 && value <= 127) {
            if (wide) byte(0x48);
            insn(0xf883);
            byte(value);
        } else if (!wide || (optimize && value >= -2147483648 && value <= 2147483647)) {
            if (wide) byte(0x48);
            byte(0x3d);
            bytes(value, 4);
        } else {
            if (optimize && value >= 0 && (unsigned long)value <= 0xfffffffful) {
                byte(0xb9);
                bytes(value, 4);
            } else {
                insn(0xb948);
                bytes(value, 8);
            }
            insn(0xc83948);
        }
        patch(jump(0x840f), case_target[i]);
        i = i + 1;
    }
    if (switch_default) patch(jump(0xe9), switch_default);
    patch(exit, pc);
    patch_breaks(break_base);
    case_count = base;
    switch_type = previous_type;
    switch_base = previous_base;
    switch_default = previous_default;
}

void statement_inner(void) {
    if (case_label() || named_label(0)) {
        statement();
    } else if (token == '{') {
        block(0);
    } else if (keyword("return")) {
        if (g_attributes[active_function] & 16) diagnostic("warning: return in noreturn function");
        if (token != ';') {
            expression_list();
            if (return_type == TY_VOID) fail_frontend(DIAG_VOID_FUNCTION_RETURNS_A_VALUE);
            else if (aggregate(return_type)) finish_return();
            else {
                convert(return_type);
                if (decimal_type(return_type)) {
                    if (return_type == TY_DEC32) {
                        load(4, 1);
                        fp_bits(TY_FLOAT, 0, 0xc0);
                    } else if (return_type == TY_DEC64) {
                        load(8, 0);
                        fp_bits(TY_DOUBLE, 0, 0xc0);
                    } else {
                        byte(0x0f);
                        byte(0x10);
                        byte(0x00);
                    }
                }
                else if (complex_type(return_type)) {
                    if (return_type == TY_CFLOAT) {
                        load(8, 0);
                        fp_bits(TY_DOUBLE, 0, 0xc0);
                    } else if (return_type == TY_CDOUBLE) {
                        long ptr = reserve_frame(TY_LONG, 0);
                        store_at(8, 1, ptr);
                        frame_operand(0x8b48, 2, ptr);
                        load(8, 0);
                        fp_bits(TY_DOUBLE, 0, 0xc0);
                        frame_operand(0x8b48, 2, ptr);
                        insn(0x0548);
                        bytes(8, 4);
                        load(8, 0);
                        fp_bits(TY_DOUBLE, 0, 0xc8);
                    } else {
                        insn(0x28db);
                        insn(0x0548);
                        bytes(16, 4);
                        insn(0x28db);
                        insn(0xc9d9);
                    }
                }
                else if (return_type == TY_EXT) ext_load(return_type, 0);
                else if (floating(return_type)) fp_bits(return_type, 0, 0xc0);
            }
        } else if (return_type != TY_VOID) {
            fail_frontend(DIAG_MISSING_RETURN_VALUE);
        }
        expect(';');
        ret();
    } else if (keyword("if")) {
        expect('(');
        test();
        expect(')');
        long skip = branch(0);
        statement();
        if (keyword("else")) {
            long end = jump(0xe9);
            patch(skip, pc);
            statement();
            patch(end, pc);
        } else {
            patch(skip, pc);
        }
    } else if (keyword("goto")) {
        go_to();
    } else if (keyword("switch")) {
        switch_statement();
    } else if (keyword("while")) {
        expect('(');
        long head = pc;
        test();
        expect(')');
        long end = branch(0);
        long base = break_count;
        loop_body(head);
        patch(end, pc);
        patch_breaks(base);
    } else if (keyword("do")) {
        long first = jump(0xe9);
        long target = pc;
        long condition_site = jump(0xe9);
        patch(first, pc);
        long head = pc;
        long base = break_count;
        loop_body(target);
        patch(condition_site, pc);
        if (!keyword("while")) fail_frontend(DIAG_EXPECTED_WHILE_AFTER_DO_BODY);
        expect('(');
        test();
        expect(')');
        expect(';');
        patch(branch(1), head);
        patch_breaks(base);
    } else if (keyword("for")) {
        long outer = vla_top;
        expect('(');
        long count = local_count;
        long saved = scope_start;
        long tags = tag_count;
        long saved_tag_base = tag_base;
        scope_start = count;
        tag_base = tags + 1;
        long flags = attributes(0);
        if (declaration_start()) declaration(flags);
        else {
            if (token != ';') {
                expression_list();
                rvalue();
            }
            expect(';');
        }
        long head = pc;
        long end = 0;
        if (token != ';') {
            test();
            end = branch(0);
        }
        expect(';');
        long body = jump(0xe9);
        long increment = pc;
        if (token != ')') {
            expression_list();
            rvalue();
        }
        expect(')');
        patch(jump(0xe9), head);
        patch(body, pc);
        long base = break_count;
        loop_body(increment);
        if (end) patch(end, pc);
        patch_breaks(base);
        leave_vlas(outer);
        local_count = count;
        scope_start = saved;
        tag_count = tags;
        tag_base = saved_tag_base;
    } else if (keyword("break")) {
        if (!loop_target && !switch_type) fail_frontend(DIAG_BREAK_OUTSIDE_A_LOOP_OR_SWITCH);
        expect(';');
        if (break_count >= 8192) fail_frontend(DIAG_BREAK_RELOCATION_CAPACITY_EXCEEDED);
        unwind_vla(vla_top, break_vla);
        breaks[break_count] = jump(0xe9);
        break_count = break_count + 1;
    } else if (keyword("continue")) {
        if (!loop_target) fail_frontend(DIAG_CONTINUE_OUTSIDE_A_LOOP);
        expect(';');
        unwind_vla(vla_top, continue_vla);
        patch(jump(0xe9), loop_target);
    } else if (!accept(';')) {
        discarded_call = token == ID ? start : -1;
        long begin = pc;
        discardable_store_end = 0;
        expression_list();
        discarded_call = -1;
        rvalue();
        compact_discarded_store(begin);
        expect(';');
    }
}

void statement(void) {
    descend();
    long flags = attributes(1);
    if (!(flags & 1)) {
        validate_statement_attributes(flags);
        statement_inner();
    }
    ascend();
}

void parameter_list(long bind) {
    descend();
    int params[MAX_ARGS];
    long argc = 0;
    long variadic = 0;
    if (token != ')') {
        do {
            if (accept(DOTS)) {
                variadic = 1;
                break;
            }
            long pt = parameter_type();
            long pflags = last_parameter_flags;
            if (!argc && pt == TY_VOID && !declarator_length && token == ')') break;
            if (argc >= MAX_ARGS) fail_frontend(DIAG_INVALID_PARAMETER_LIST);
            params[argc] = plain(pt);
            /* Unnamed parameters still consume their ABI slots. */
            if (width(pt) && (bind || declarator_length)) {
                long l = add_local(declarator_name, declarator_length, pt, 0);
                l_attributes[l] = (char)pflags;
                // Register aggregates occupy whole eightbytes on entry.
                if (aggregate(plain(pt))) {
                    frame = (frame + 7) & -8;
                    l_offset[l] = -frame;
                }
            }
            argc = argc + 1;
        } while (accept(','));
    }
    expect(')');
    ascend();
    long i = 0;
    while (i < argc) {
        record_op(params[i]);
        i = i + 1;
    }
    record_op(-1 - 2 * argc - variadic);
}

long function(long g, long t, long signature) {
    long tags = tag_base - 1;
    return_type = t;
    g_attributes[g] = g_attributes[g] | attributes(0);
    g_kind[g] = GLOBAL_FUNCTION;
    g_signature[g] = signature;
    if (token == ';' || token == ',') {
        discard_output(parameter_mark);
        local_count = 0;
        tag_count = tags;
        tag_base = 0;
        return 0;
    }
    if (t == TY_VA || (aggregate(t) && !width(t))) fail_frontend(DIAG_INCOMPLETE_FUNCTION_RETURN_TYPE);
    if (parameter_star) fail_frontend(DIAG_UNSPECIFIED_ARRAY_BOUND_IN_DEFINITION);
    if (g_body_unit[g] == input_unit || signature_arity[signature - TY_FUNCTION] != local_count) fail_frontend(DIAG_INVALID_FUNCTION_DEFINITION);
    /* Bounds are parsed before the body but depend on incoming arguments.
     * Enter their code only after the ABI prologue has saved all parameters. */
    long bounds_end = 0;
    if (pc != parameter_mark[0]) bounds_end = jump(0xe9);
    g_prior_definition[g] = g_defined[g];
    g_prior_address[g] = g_address[g];
    g_body_unit[g] = input_unit;
    g_defined[g] = 1;
    g_address[g] = pc;
    insn(0xe5894855);
    layout_record(0, 7);
    insn(0xec8148);
    long frame_site = pc;
    bytes(0, 4);
    return_slot = 0;
    if (aggregate(t) && (!direct_return_size(width(t)) || fp_class(t) >= 7)) {
        long slots = 1;
        if (width(t) > 8 && width(t) <= 16) slots = 2;
        return_slot = reserve_frame(TY_LONG, slots);
        if (width(t) > 16 || fp_class(t) == 7) save_return_pointer(return_slot);
    }
    save_parameters(g);
    if (bounds_end) {
        patch(jump(0xe9), parameter_mark[0]);
        patch(bounds_end, pc);
    }
    vla_count = exit_count = 0;
    label_count = 0;
    active_function = g;
    function_name_symbol = 0;
    block(1);
    if (function_name_symbol) {
        long symbol = function_name_symbol;
        long address = allocate(g_size[symbol], 1, 1);
        long i = 0;
        while (i < g_len[g]) {
            data[address - data_base + i] = source[g_name[g] + i];
            i++;
        }
        data[address - data_base + i] = 0;
        g_address[symbol] = address;
        g_allocated[symbol] = g_initialized[symbol] = 1;
    }
    function_name_symbol = 0;
    active_function = 0;
    long i = 0;
    while (i < label_count) {
        if (!label_address[i]) {
            say(2, "undefined label: ");
            write_all(2, source + label_name[i], label_len[i]);
            say(2, "\n");
            fail_frontend(DIAG_UNRESOLVED_GOTO);
        }
        i = i + 1;
    }
    if (depth) fail_frontend(DIAG_UNBALANCED_EXPRESSION_STACK);
    if (!optimize || last_return_end != pc || last_join == pc) {
        immediate(0);
        ret();
    }
    /* Resolve gotos after all labels have a known VLA scope. Only edges
     * leaving a scope need an out-of-line stack restoration. */
    i = 0;
    while (i < exit_count) {
        long label = exit_label[i];
        long target = label_address[label];
        if (exit_vla[i] != label_vla[label]) {
            patch(exit_site[i], pc);
            unwind_vla(exit_vla[i], label_vla[label]);
            patch(jump(0xe9), target);
        } else patch(exit_site[i], target);
        i = i + 1;
    }
    put(code, frame_site, (frame + 15) & -16, 4);
    local_count = 0;
    tag_count = tags;
    tag_base = 0;
    return 1;
}

void register_tls(long g, long bytes, long align) {
    if (g_tls[g]) return;
    g_tls[g] = 1;
    g_tls_off[g] = (tls_size + align - 1) & -align;
    g_tls_align[g] = align;
    tls_size = g_tls_off[g] + bytes;
    if (align > tls_align) tls_align = align;
}

long global_declarator(long t, long requested, long alias, long readonly, long flags, long tls,
                       long storage, long allow_body) {
    long pos = declarator_name;
    long len = declarator_length;
    if (requested && (function_type(t) || token == '(')) fail_frontend(DIAG_INVALID_ALIGNED_DECLARATION);
    if (tls && (alias || readonly)) fail_frontend(DIAG_INVALID_THREAD_LOCAL_DECLARATION);
    if ((storage & ST_STATIC) && (storage & ST_EXTERN)) fail_frontend(DIAG_CONFLICTING_STORAGE_CLASS);
    if (alias && storage) fail_frontend(DIAG_INVALID_TYPEDEF_DECLARATION);
    long signature = 0;
    if (!alias && function_type(t)) {
        signature = t - TY_FUNCTION;
        t = signature_result[signature];
    }
    if (signature) validate_function_attributes(flags);
    else validate_object_attributes(flags);
    long g = alias ? global(pos, len) : link_global(pos, len);
    if (g && (storage & ST_STATIC) && g_unit[g] != input_unit) g = 0;
    long previous = g != 0;
    if (!g) {
        g = new_global(pos, len, t);
        if (!alias && !signature) g_static[g] = (storage & ST_STATIC) ? 1 : 0;
    } else if (!compatible_type(g_type[g], t)) {
        fail_frontend(DIAG_CONFLICTING_GLOBAL_TYPE);
    }
    declared_global = g;
    if (signature && !active_function) {
        long view = signature + TY_FUNCTION;
        if (previous && g_visible_unit[g] == input_unit)
            view = composite_type(g_source_signature[g], view);
        g_source_signature[g] = view;
    }
    if ((!active_function || (storage & ST_STATIC)) && !signature && !alias) {
        if (previous && g_visible_unit[g] == input_unit)
            g_source_type[g] = composite_type(g_source_type[g], t);
        else g_source_type[g] = t;
    }
    if ((!active_function || (storage & ST_STATIC)) && !signature && !alias) {
        if (!previous || g_visible_unit[g] != input_unit || declarator_count > 0 ||
            g_declared_count[g] <= 0)
            g_declared_count[g] = declarator_count;
    }
    if (!active_function || (storage & ST_STATIC)) g_visible_unit[g] = input_unit;
    else if (!previous) g_visible_unit[g] = 0;
    if (previous && !alias && !signature) {
        t = composite_type(g_type[g], t);
        g_type[g] = t;
    }
    g_attributes[g] = g_attributes[g] | flags;
    if (alias) {
        if (previous && (g_kind[g] != GLOBAL_TYPEDEF || g_type[g] != t)) fail_frontend(DIAG_CONFLICTING_TYPEDEF_DECLARATION);
        g_kind[g] = GLOBAL_TYPEDEF;
        return 0;
    }
    if (signature) {
        if (g_inline_unit[g] != input_unit) {
            g_inline_unit[g] = input_unit;
            g_inline[g] = 0;
            g_external_definition[g] = 0;
            g_inline_violation[g] = 0;
        }
        if (flags & 32) g_inline[g] = 1;
        if (!active_function && (!(flags & 32) || (storage & ST_EXTERN)))
            g_external_definition[g] = 1;
        if (readonly || tls || (storage & ST_REGISTER) ||
            (previous && g_kind[g] != GLOBAL_FUNCTION))
            fail_frontend(DIAG_CONFLICTING_FUNCTION_DECLARATION);
        if (storage & ST_STATIC) {
            if (previous && !g_static[g]) fail_frontend(DIAG_STATIC_DECLARATION_FOLLOWS_NON_STATIC_DECLARATION);
            g_static[g] = 1;
        }
        if (previous) {
            long old = g_signature[g];
            if (!compatible_type(old, signature + TY_FUNCTION)) fail_frontend(DIAG_CONFLICTING_FUNCTION_DECLARATION);
            signature = composite_type(old, signature + TY_FUNCTION) - TY_FUNCTION;
            t = signature_result[signature];
            g_type[g] = t;
        }
        if (!allow_body) {
            if (token != ';' && token != ',')
                fail_frontend(DIAG_FUNCTION_DEFINITION_IS_NOT_ALLOWED_HERE);
            g_signature[g] = signature + TY_FUNCTION;
            g_kind[g] = GLOBAL_FUNCTION;
            return 0;
        }
        if (tag_base) return function(g, t, signature + TY_FUNCTION);
        g_signature[g] = signature + TY_FUNCTION;
        g_kind[g] = GLOBAL_FUNCTION;
        return 0;
    }
    if (storage & ST_REGISTER) fail_frontend(DIAG_INVALID_STORAGE_CLASS_FOR_GLOBAL_OBJECT);
    if (!width(t) && (t == TY_VOID || !(storage & ST_EXTERN) || token == '='))
        fail_frontend(DIAG_INVALID_GLOBAL_DECLARATION);
    long n = declarator_count;
    if (n < -1) fail_frontend(DIAG_VARIABLE_LENGTH_ARRAY_AT_FILE_SCOPE);
    long align = object_alignment(t, requested, n ? 1 : 0);
    t = plain(t);
    long size = width(t);
    long bytes_count = size;
    if (n > 0) bytes_count = n * size;
    if (previous) {
        if (g_kind[g] != GLOBAL_OBJECT && g_kind[g] != GLOBAL_ARRAY)
            fail_frontend(DIAG_CONFLICTING_GLOBAL_TYPE);
        if (g_kind[g] == GLOBAL_ARRAY) {
            if (n == 0) fail_frontend(DIAG_CONFLICTING_GLOBAL_TYPE);
            if (n > 0 && g_size[g] && g_size[g] != bytes_count)
                fail_frontend(DIAG_CONFLICTING_GLOBAL_TYPE);
        } else if (n != 0) {
            fail_frontend(DIAG_CONFLICTING_GLOBAL_TYPE);
        }
        if (storage & ST_STATIC) {
            if (!g_static[g]) fail_frontend(DIAG_STATIC_DECLARATION_FOLLOWS_NON_STATIC_DECLARATION);
        } else if (!(storage & ST_EXTERN) && g_static[g]) {
            fail_frontend(DIAG_NON_STATIC_DECLARATION_FOLLOWS_STATIC_DECLARATION);
        }
    }
    if (tls) g_tls_decl[g] = 1;
    if (n == -1 && g_size[g]) {
        bytes_count = g_size[g];
        n = bytes_count / size;
    }
    if (readonly) {
        if (g_initialized[g]) fail_frontend(DIAG_DUPLICATE_GLOBAL_DEFINITION);
        expect('=');
        g_address[g] = literal_data(t, n, CL_CONST, align);
        n = literal_count_bound;
        g_kind[g] = n ? GLOBAL_ARRAY : GLOBAL_OBJECT;
        g_declared_count[g] = n;
        g_size[g] = n ? size * n : size;
        g_const[g] = !n;
        if (!n) g_value[g] = object_value(t, g_address[g]);
        g_initialized[g] = g_allocated[g] = 1;
        g_tentative[g] = 0;
        return 0;
    }
    if (n == -1) {
        if (token != '=') {
            g_kind[g] = GLOBAL_ARRAY;
            if (!(storage & ST_EXTERN)) {
                if (g_static[g]) fail_frontend(DIAG_INCOMPLETE_ARRAY_WITH_INTERNAL_LINKAGE);
                g_tentative[g] = align;
            }
            return 0;
        } else {
            if (g_initialized[g]) fail_frontend(DIAG_DUPLICATE_GLOBAL_DEFINITION);
            long arr_align = align;
            g_kind[g] = GLOBAL_ARRAY;
            infer_array(t, arr_align, 0, g);
            g_allocated[g] = 1;
            g_initialized[g] = 1;
            g_tentative[g] = 0;
            if (tls) {
                g_tls_decl[g] = 1;
                if (!g_tls[g]) register_tls(g, g_size[g], arr_align);
            }
            return 0;
        }
    }
    long has_init = accept('=');
    g_kind[g] = n ? GLOBAL_ARRAY : GLOBAL_OBJECT;
    if (n >= 0) g_size[g] = bytes_count;
    if ((storage & ST_EXTERN) && !has_init) return 0;
    if (has_init) {
        if (g_initialized[g]) fail_frontend(DIAG_DUPLICATE_GLOBAL_DEFINITION);
        if (aggregate(t) || t == TY_EXT || complex_type(t) || decimal_type(t) || (n && token == STR) ||
            (token == '{' && peek_token() != '}') || t >= TY_POINTER || t == TY_NULL) {
            long at = allocate(bytes_count, align, 1);
            g_address[g] = at;
            g_allocated[g] = 1;
            initializer(t, n, at);
            if (tls) {
                g_tls_decl[g] = 1;
                if (!g_tls[g]) register_tls(g, bytes_count, align);
            }
            g_initialized[g] = 1;
            g_tentative[g] = 0;
            return 0;
        }
        long init = 0;
        if (!empty_initializer()) {
            if (n || aggregate(t) || t == TY_VA) fail_frontend(DIAG_STATIC_AGGREGATE_INITIALIZER_REQUIRES_BRACES);
            if ((t >= TY_POINTER || t == TY_NULL) && keyword("nullptr")) init = 0;
            else {
                if (t == TY_NULL) fail_frontend(DIAG_EXPECTED_NULLPTR_T_VALUE);
                init = scalar_constant(floating(t) || complex_type(t) || decimal_type(t) ? t : 0);
                if (t >= TY_POINTER && init) fail_frontend(DIAG_INVALID_IMPLICIT_POINTER_CONVERSION);
            }
            if (scalar_base(t) == TY_BOOL) init = init != 0;
        }
        if (init) {
            long at = allocate(bytes_count, align, 1);
            g_address[g] = at;
            g_allocated[g] = 1;
            if (t == TY_EXT) ext_write(at, init);
            else if (complex_type(t)) complex_write(at, t, init);
            else if (decimal_type(t)) decimal_write(at, t, init);
            else put(data, at - data_base, init, size);
        } else if (!g_allocated[g]) {
            long at = allocate(bytes_count, align, 0);
            g_address[g] = at;
            g_allocated[g] = 1;
        }
        if (tls) {
            g_tls_decl[g] = 1;
            if (!g_tls[g]) register_tls(g, bytes_count, align);
        }
        g_initialized[g] = 1;
        g_tentative[g] = 0;
        return 0;
    }
    if (g_initialized[g]) return 0;
    if (!g_allocated[g]) {
        g_address[g] = allocate(bytes_count, align, 0);
        g_allocated[g] = 1;
        g_tentative[g] = 1;
    }
    if (tls) {
        g_tls_decl[g] = 1;
        if (!g_tls[g]) register_tls(g, bytes_count, align);
    }
    return 0;
}

void translation_unit(void) {
    input_unit = input_unit + 1;
    tag_count = 0;
    while (token) {
        long flags = attributes(0);
        if (!static_assertion()) declaration(flags);
    }
    /* Only an unresolved tentative array acquires a default bound of one. */
    long g = 1;
    while (g <= globals) {
        if (g_inline_unit[g] == input_unit && g_inline[g] && !g_static[g] &&
            !g_external_definition[g] && g_inline_violation[g])
            fail_frontend(DIAG_EXTERNAL_INLINE_DEFINITION_USES_INTERNAL_LINKAGE_OR_MODIFIABLE_STATIC_STORAGE);
        if (g_body_unit[g] == input_unit && !g_static[g]) {
            if (g_inline[g] && !g_external_definition[g]) {
                g_defined[g] = g_prior_definition[g];
                g_address[g] = g_prior_address[g];
            } else if (g_prior_definition[g]) fail_frontend(DIAG_DUPLICATE_EXTERNAL_FUNCTION_DEFINITION);
        }
        if (g_tentative[g] && !g_allocated[g]) {
            if (!g_size[g]) g_size[g] = width(g_type[g]);
            g_address[g] = allocate(g_size[g], g_tentative[g], 0);
            if (g_tls_decl[g]) register_tls(g, g_size[g], g_tentative[g]);
            g_allocated[g] = 1;
        }
        g = g + 1;
    }
}
