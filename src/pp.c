#include "atom.h"

/* Temporary token spellings live off-source until an expansion is complete.
 * Nested prescans can allocate more source without splitting the output slice.
 */
char pp_buffer[1048576];
long pp_size;
unsigned char buffer_flags[262144];
long scan_blocked;

struct MacroArg {
    long begin, end, line;
    long expanded_begin, expanded_end;
};

long pp_whitespace(long c) {
    return c == ' ' || (c >= 9 && c <= 13);
}

long pp_skip(long p, long end) {
    while (p < end) {
        if (pp_whitespace(source[p])) p = p + 1;
        else if (p + 1 < end && source[p] == '/' && source[p+1] == '/') {
            while (p < end && source[p] != 10) p = p + 1;
        } else if (p + 1 < end && source[p] == '/' && source[p+1] == '*') {
            p = p + 2;
            while (p + 1 < end && (source[p] != '*' || source[p+1] != '/')) p = p + 1;
            if (p + 1 >= end) fail_frontend(DIAG_UNTERMINATED_COMMENT_IN_MACRO);
            p = p + 2;
        } else break;
    }
    return p;
}

long pp_digit(long c) {
    return c >= '0' && c <= '9';
}

long pp_token_end(char *buf, long p, long end) {
    long c = buf[p];
    long b = 0;
    if (p + 1 < end) b = buf[p+1];
    long quote_pos = -1;
    if (c == 'u' && b == '8' && p + 2 < end && (buf[p+2] == 34 || buf[p+2] == 39))
        quote_pos = p + 2;
    else if ((c == 'u' || c == 'U' || c == 'L') && (b == 34 || b == 39))
        quote_pos = p + 1;
    else if (c == 34 || c == 39) quote_pos = p;
    if (quote_pos >= 0) {
        long quote = buf[quote_pos];
        p = quote_pos + 1;
        while (p < end && buf[p] != quote && buf[p] != 10) {
            if (buf[p] == 92) p = p + 1;
            p = p + 1;
        }
        if (p >= end || buf[p] != quote) fail_frontend(DIAG_UNTERMINATED_MACRO_LITERAL);
        return p + 1;
    }
    if (pp_digit(c) || (c == '.' && pp_digit(b))) {
        p = p + 1;
        while (p < end) {
            long d = buf[p];
            long prev = buf[p-1];
            if (alpha(d) || pp_digit(d) || d == '.' || (unsigned char)d >= 128 ||
                (d == 39 && p + 1 < end && (alpha(buf[p+1]) || pp_digit(buf[p+1]))) ||
                ((d == '+' || d == '-') &&
                 (prev == 'e' || prev == 'E' || prev == 'p' || prev == 'P')))
                p = p + 1;
            else break;
        }
        return p;
    }
    if (alpha(c) || (unsigned char)c >= 128 ||
        (c == 92 && b == (long)'u') || (c == 92 && b == (long)'U')) {
        p = p + 1;
        while (p < end) {
            unsigned long d = (unsigned char)buf[p];
            if (alpha((long)d) || pp_digit((long)d) || d >= 128) {
                p = p + 1;
                continue;
            }
            if (d == 92 && p + 1 < end && (buf[p+1] == 'u' || buf[p+1] == 'U')) {
                long q = p + 2;
                if (q < end && buf[q] == '{') {
                    q = q + 1;
                    while (q < end && buf[q] != '}') q = q + 1;
                    if (q < end && q > p + 3) {
                        p = q + 1;
                        continue;
                    }
                } else {
                    long n = buf[p+1] == 'u' ? 4 : 8;
                    if (q + n <= end) {
                        long ok = 1;
                        long i = 0;
                        while (i < n) {
                            if (digit(buf[q + i]) >= 16) {
                                ok = 0;
                                break;
                            }
                            i = i + 1;
                        }
                        if (ok) {
                            p = q + n;
                            continue;
                        }
                    }
                }
            }
            break;
        }
        return p;
    }
    if (p + 2 < end) {
        if (c == '.' && b == '.' && buf[p+2] == '.') return p + 3;
        if ((c == '<' || c == '>') && b == c && buf[p+2] == '=') return p + 3;
    }
    char *pairs = "##==!=<=>=<<>>&&||++--->*=/=%=&=|=^=+=-=";
    long i = 0;
    while (pairs[i]) {
        if (pairs[i] == c && pairs[i+1] == b) return p + 2;
        i = i + 2;
    }
    return p + 1;
}

/* C requires matching parameter spellings and whitespace positions,
 * but ignores the amount and kind of separating whitespace. */
long identical_macro(long a, long b) {
    if (macro_arity[a] != macro_arity[b] || macro_variadic[a] != macro_variadic[b]) return 0;
    long i = 0;
    while (i < macro_arity[a] - 1) {
        long x = parameter_base[a] + i;
        long y = parameter_base[b] + i;
        if (!identifier_equal(macro_parameter[x], macro_parameter_len[x],
                              macro_parameter[y], macro_parameter_len[y]))
            return 0;
        i = i + 1;
    }
    long p = pp_skip(macro_begin[a], macro_end[a]);
    long q = pp_skip(macro_begin[b], macro_end[b]);
    while (p < macro_end[a] && q < macro_end[b]) {
        long r = pp_token_end(source, p, macro_end[a]);
        long s = pp_token_end(source, q, macro_end[b]);
        if (!same_token_range(p, r - p, q, s - q)) return 0;
        p = pp_skip(r, macro_end[a]);
        q = pp_skip(s, macro_end[b]);
        if (p < macro_end[a] && q < macro_end[b] && (p == r) != (q == s)) return 0;
    }
    return p == macro_end[a] && q == macro_end[b];
}

void pp_char(long c) {
    if (pp_size >= 1048576) fail_frontend(DIAG_MACRO_EXPANSION_BUFFER_EXHAUSTED);
    pp_buffer[pp_size] = c;
    set_pp_flags(buffer_flags, pp_size, 0);
    pp_size = pp_size + 1;
}

void pp_separator(long gap) {
    pp_char(' ');
    if (!gap) set_pp_flags(buffer_flags, pp_size - 1, 1);
}

void pp_copy(long begin, long end) {
    while (begin < end) {
        pp_char(source[begin]);
        set_pp_flags(buffer_flags, pp_size - 1, pp_flags(source_flags, begin));
        begin = begin + 1;
    }
}

long pp_source(char *buffer, long begin, long end) {
    if (end - begin >= SOURCE_CAPACITY - source_size) fail_frontend(DIAG_MACRO_EXPANSION_CAPACITY_EXCEEDED);
    long at = source_size;
    while (begin < end) {
        if (buffer == pp_buffer) set_pp_flags(source_flags, source_size, pp_flags(buffer_flags, begin));
        else if (buffer == source) set_pp_flags(source_flags, source_size, pp_flags(source_flags, begin));
        source[source_size] = buffer[begin];
        source_size = source_size + 1;
        begin = begin + 1;
    }
    source[source_size] = 0;
    source_size = source_size + 1;
    return at;
}

long read_macro_arguments(long id, long opening, struct MacroArg *args) {
    long fixed = macro_arity[id] - 1;
    long variadic = macro_variadic[id];
    long count = 0;
    long p = opening + 1;
    long first = pp_skip(p, limit);
    long line = scan_line;
    if (macro_depth > macro_floor) line = line - splices_before(opening);
    long previous = cursor;
    if (!fixed && !variadic && first < limit && source[first] == ')') return first + 1;

    long done = 0;
    while (!done) {
        if (count >= fixed + variadic) fail_frontend(DIAG_WRONG_NUMBER_OF_MACRO_ARGUMENTS);
        while (previous < p) {
            if (source[previous] == 10) line = line + 1;
            previous = previous + 1;
        }
        args[count].line = line;
        args[count].begin = p;
        long depth = 0;
        long rest = variadic && count == fixed;
        while (p < limit) {
            p = pp_skip(p, limit);
            if (p >= limit) break;
            long c = source[p];
            if (!depth && (c == ')' || (c == ',' && !rest))) break;
            if (c == '(') depth = depth + 1;
            if (c == ')') depth = depth - 1;
            p = pp_token_end(source, p, limit);
        }
        if (p >= limit) return -1;
        args[count].end = p;
        args[count].expanded_begin = -1;
        count = count + 1;
        done = source[p] == ')';
        p = p + 1;
    }
    if (count < fixed) fail_frontend(DIAG_WRONG_NUMBER_OF_MACRO_ARGUMENTS);
    if (variadic && count == fixed) {
        args[count].line = line;
        args[count].begin = p - 1;
        args[count].end = p - 1;
        args[count].expanded_begin = -1;
    }
    return p;
}

void expand_argument(struct MacroArg *arg) {
    if (arg->expanded_begin >= 0) return;
    if (prescan_depth >= 128) fail_frontend(DIAG_MACRO_ARGUMENT_EXPANSION_DEPTH_EXCEEDED);
    long save_cursor = cursor;
    long save_limit = limit;
    long save_floor = macro_floor;
    long save_line = scan_line;
    long save_input_line = input_line;
    long scratch = pp_size;
    cursor = arg->begin;
    limit = arg->end;
    scan_line = arg->line;
    macro_floor = macro_depth;
    prescan_depth = prescan_depth + 1;
    scan_expanded();
    while (token) {
        if (pp_size != scratch) pp_separator(scan_gap);
        long at = pp_size;
        pp_copy(start, start + length);
        if (scan_blocked) set_pp_flags(buffer_flags, at, 2);
        scan_expanded();
    }
    arg->expanded_begin = pp_source(pp_buffer, scratch, pp_size);
    arg->expanded_end = source_size - 1;
    pp_size = scratch;
    prescan_depth = prescan_depth - 1;
    macro_floor = save_floor;
    limit = save_limit;
    cursor = save_cursor;
    scan_line = save_line;
    input_line = save_input_line;
}

void stringify(struct MacroArg *arg) {
    long p = pp_skip(arg->begin, arg->end);
    pp_char(34);
    while (p < arg->end) {
        long end = pp_token_end(source, p, arg->end);
        long literal = source[p] == 34 || source[p] == 39;
        if (source[p] == 'u' && p + 1 < end && source[p + 1] == '8' &&
            p + 2 < end && (source[p + 2] == 34 || source[p + 2] == 39))
            literal = 1;
        else if ((source[p] == 'u' || source[p] == 'U' || source[p] == 'L') &&
                 p + 1 < end && (source[p + 1] == 34 || source[p + 1] == 39))
            literal = 1;
        while (p < end) {
            long c = source[p];
            if (literal && (c == 34 || c == 92)) pp_char(92);
            pp_char(c);
            p = p + 1;
        }
        long next = pp_skip(p, arg->end);
        if (next > p && next < arg->end && !(pp_flags(source_flags, p) & 1)) pp_char(' ');
        p = next;
    }
    pp_char(34);
}

long paste_marker(long p, long end) {
    return p + 1 < end && source[p] == '#' && source[p+1] == '#';
}

/* Diagnose malformed operators even in macros that are never invoked. */
void validate_replacement(long id) {
    long end = macro_end[id];
    long p = pp_skip(macro_begin[id], end);
    long optional = 0;
    long operand = 0;
    long paste = 0;
    while (p < end) {
        long next = pp_token_end(source, p, end);
        long after = pp_skip(next, end);
        if (paste_marker(p, end)) {
            if (!operand || paste || after == end) fail_frontend(DIAG_MISPLACED_MACRO_TOKEN_PASTE);
            paste = 1;
            p = after;
            continue;
        }
        if (named(p, next - p, "__VA_OPT__")) {
            if (!macro_variadic[id] || optional) fail_frontend(DIAG_INVALID_VA_OPT);
            if (after == end || source[after] != '(') fail_frontend(DIAG_EXPECTED_OPEN_PAREN_AFTER_VA_OPT);
            optional = 1;
            operand = paste = 0;
            p = pp_skip(after + 1, end);
            continue;
        }
        if (named(p, next - p, "__VA_ARGS__") && !macro_variadic[id])
            fail_frontend(DIAG_VA_ARGS_REQUIRES_A_VARIADIC_MACRO);
        if (optional && source[p] == '(') optional = optional + 1;
        if (optional && source[p] == ')') {
            optional = optional - 1;
            if (!optional && paste) fail_frontend(DIAG_MISPLACED_MACRO_TOKEN_PASTE);
        }
        if (source[p] == '#' && macro_arity[id]) {
            if (after == end || !identifier_start_at(after)) fail_frontend(DIAG_EXPECTED_MACRO_PARAMETER_AFTER_HASH);
            long len = pp_token_end(source, after, end) - after;
            if (parameter_index(id, after, len) < 0 && !named(after, len, "__VA_OPT__"))
                fail_frontend(DIAG_EXPECTED_MACRO_PARAMETER_AFTER_HASH);
        }
        operand = 1;
        paste = 0;
        p = after;
    }
    if (optional) fail_frontend(DIAG_UNTERMINATED_VA_OPT);
}

long emit_operand(long from, long end, long output, long paste, long prior, long gap) {
    long p = pp_skip(from, end);
    long last = -1;
    while (p < end) {
        long next = pp_token_end(source, p, end);
        if (paste && prior >= 0) {
            pp_copy(p, next);
            if (pp_token_end(pp_buffer, prior, pp_size) != pp_size)
                fail_frontend(DIAG_TOKEN_PASTE_DOES_NOT_FORM_ONE_PREPROCESSING_TOKEN);
            set_pp_flags(buffer_flags, prior, 0);
            last = prior;
        } else {
            if (pp_size > output) pp_separator(gap);
            last = pp_size;
            pp_copy(p, next);
        }
        paste = 0;
        p = pp_skip(next, end);
        gap = p > next && !(pp_flags(source_flags, next) & 1);
    }
    return last;
}

long render_macro(long id, struct MacroArg *args, long p, long end, long output) {
    long prior = -1;
    long paste = 0;
    long have_operand = 0;
    long gap = 0;
    p = pp_skip(p, end);
    while (p < end) {
        if (paste_marker(p, end)) {
            if (!have_operand || paste) fail_frontend(DIAG_MISPLACED_MACRO_TOKEN_PASTE);
            paste = 1;
            p = pp_skip(p + 2, end);
            continue;
        }
        long next = pp_token_end(source, p, end);
        long quote = source[p] == '#' && macro_arity[id];
        if (quote) {
            p = pp_skip(next, end);
            next = pp_token_end(source, p, end);
        }
        long from = p;
        long to = next;
        long param = -1;
        if (identifier_start_at(p) && identifier_scan(p, next) == next)
            param = parameter_index(id, p, next - p);
        if (param >= 0) {
            if (quote || paste || paste_marker(pp_skip(next, end), end)) {
                from = args[param].begin;
                to = args[param].end;
            } else {
                expand_argument(&args[param]);
                from = args[param].expanded_begin;
                to = args[param].expanded_end;
            }
        } else if (macro_variadic[id] && named(p, next - p, "__VA_OPT__")) {
            long inner = pp_skip(next, end) + 1;
            long close = pp_skip(inner, end);
            long depth = 0;
            while (close < end) {
                if (!depth && source[close] == ')') break;
                if (source[close] == '(') depth = depth + 1;
                if (source[close] == ')') depth = depth - 1;
                close = pp_skip(pp_token_end(source, close, end), end);
            }
            next = close + 1;
            long variadic = macro_arity[id] - 1;
            expand_argument(&args[variadic]);
            from = to = inner;
            if (args[variadic].expanded_begin != args[variadic].expanded_end) {
                /* Render the optional sequence as one operand. Its outer
                 * tokens can then participate in either adjacent paste. */
                long saved = pp_size;
                render_macro(id, args, inner, close, saved);
                from = pp_source(pp_buffer, saved, pp_size);
                to = source_size - 1;
                pp_size = saved;
            }
        }
        if (quote) {
            struct MacroArg raw;
            raw.begin = from;
            raw.end = to;
            long literal = pp_size;
            stringify(&raw);
            from = pp_source(pp_buffer, literal, pp_size);
            to = source_size - 1;
            pp_size = literal;
        }
        long last = emit_operand(from, to, output, paste, prior, gap);
        if (last >= 0 || !paste) prior = last;
        have_operand = 1;
        paste = 0;
        p = pp_skip(next, end);
        gap = p > next && !(pp_flags(source_flags, next) & 1);
    }
    if (paste) fail_frontend(DIAG_MISPLACED_MACRO_TOKEN_PASTE);
    return prior;
}

long macro_opening(void) {
    long level = macro_depth;
    long bound = limit;
    long p = pp_skip(cursor, bound);
    while (p >= bound && level > macro_floor) {
        level = level - 1;
        bound = macro_limit[level];
        p = pp_skip(macro_cursor[level], bound);
    }
    if (p >= bound || source[p] != '(') return -1;
    while (macro_depth > level) pop_macro();
    return p;
}

/* A replacement may supply the opening parenthesis while the caller
 * supplies the closing one. Join just the consumed fragments and retain
 * the caller's cursor after the closing token. */
void spanning_arguments(long id, long opening, struct MacroArg *args) {
    long saved = pp_size;
    long depth = 0;
    long p = opening;
    long invocation = current_line();
    while (1) {
        long begin = p;
        while (p < limit) {
            p = pp_skip(p, limit);
            if (p >= limit) break;
            if (source[p] == '(') depth = depth + 1;
            if (source[p] == ')') depth = depth - 1;
            p = pp_token_end(source, p, limit);
            if (!depth) break;
        }
        pp_copy(begin, p);
        while (cursor < p) {
            if (source[cursor] == 10) scan_line = scan_line + 1;
            cursor = cursor + 1;
        }
        if (!depth) break;
        if (macro_depth == macro_floor) fail_frontend(DIAG_UNTERMINATED_MACRO_ARGUMENT_LIST);
        pop_macro();
        pp_separator(0);
        p = cursor;
    }
    long outer = limit;
    long joined = pp_source(pp_buffer, saved, pp_size);
    pp_size = saved;
    long resume = cursor;
    long line = scan_line;
    cursor = joined;
    scan_line = invocation;
    if (macro_depth == macro_floor) scan_line = scan_line - splices_before(joined);
    limit = source_size - 1;
    if (read_macro_arguments(id, joined, args) < 0) fail_frontend(DIAG_UNTERMINATED_MACRO_ARGUMENT_LIST);
    cursor = resume;
    scan_line = line;
    limit = outer;
}

long substitute(long id, long opening) {
    struct MacroArg args[128];
    if (macro_arity[id]) {
        long end = read_macro_arguments(id, opening, args);
        if (end < 0) spanning_arguments(id, opening, args);
        while (cursor < end) {
            if (source[cursor] == 10) scan_line = scan_line + 1;
            cursor = cursor + 1;
        }
    }
    long saved = pp_size;
    render_macro(id, args, macro_begin[id], macro_end[id], saved);
    long expansion = pp_source(pp_buffer, saved, pp_size);
    pp_size = saved;
    return expansion;
}

void push_macro(long id, long begin, long end) {
    if (macro_depth >= 128) fail_frontend(DIAG_MACRO_EXPANSION_DEPTH_EXCEEDED);
    macro_active[id] = 1;
    macro_stack[macro_depth] = id;
    macro_line[macro_depth] = scan_line;
    macro_cursor[macro_depth] = cursor;
    macro_limit[macro_depth] = limit;
    macro_depth = macro_depth + 1;
    cursor = begin;
    limit = end;
}

void byte_digits(long n);

void expand_location(void) {
    long saved = pp_size;
    if (word("__LINE__")) {
        token = NUM;
        literal_encoding = 0;
        number = token_line;
        literal_type = TY_INT;
        byte_digits(number);
    } else {
        token = STR;
        literal_encoding = 0;
        pp_char(34);
        char *p = input_name;
        while (*p) {
            long c = *p & 255;
            if (c == 34 || c == 92) pp_char(92);
            if (c < 32 || c == 127) {
                pp_char(92);
                pp_char('0' + (c >> 6));
                pp_char('0' + ((c >> 3) & 7));
                c = '0' + (c & 7);
            }
            pp_char(c);
            p = p + 1;
        }
        pp_char(34);
    }
    start = pp_source(pp_buffer, saved, pp_size);
    length = pp_size - saved;
    pp_size = saved;
}

long pragma_depth;

void scan_expanded(void) {
    long gap = 0;
    while (1) {
        scan_gap = 0;
        scan_blocked = 0;
        token = scan();
        gap = gap || scan_gap;
        scan_gap = gap;
        length = cursor - start;
        if (token != ID) return;
        if (word("_Pragma")) {
            if (pragma_depth == 128) fail_frontend(DIAG_EXCESSIVE_PRAGMA_NESTING);
            pragma_depth = pragma_depth + 1;
            scan_expanded();
            if (token != '(') fail_frontend(DIAG_EXPECTED_OPEN_PAREN_AFTER_PRAGMA);
            scan_expanded();
            if (token != STR) fail_frontend(DIAG_EXPECTED_A_STRING_LITERAL_IN_PRAGMA);
            long body = start;
            while (body < start + length && source[body] != '"') body = body + 1;
            check_pragma(body + 1, start + length - 1);
            scan_expanded();
            if (token != ')') fail_frontend(DIAG_EXPECTED_CLOSE_PAREN_AFTER_PRAGMA);
            pragma_depth = pragma_depth - 1;
            continue;
        }
        if (location_macro(start, length)) {
            expand_location();
            return;
        }
        long invocation = token_line;
        long id = macro_lookup(start, length);
        if (!id || (pp_flags(source_flags, start) & 2)) return;
        if (macro_active[id]) {
            scan_blocked = 1;
            return;
        }
        long opening = -1;
        if (macro_arity[id]) {
            opening = macro_opening();
            if (opening < 0) return;
        }
        long begin = macro_begin[id];
        long end = macro_end[id];
        if (macro_arity[id] || macro_has_hash[id]) {
            begin = substitute(id, opening);
            end = source_size - 1;
        }
        push_macro(id, begin, end);
        scan_line = invocation;
    }
}

long precedence(long op);
long unsigned_type(long type);
long fold_binary(long op, long a, long b, long type, long *out);
void descend(void);
void ascend(void);

/* Parse skipped operands for syntax and signedness without evaluating them. */
long pp_unsigned;
long resource(char *path, long kind, long probe, long run);

long pp_expr(long min, long evaluate);

long pp_sequence(long evaluate) {
    long value = pp_expr(2, evaluate);
    while (token == ',') {
        if (evaluate) fail_frontend(DIAG_EVALUATED_COMMA_OPERATOR_IN_HASH_IF);
        scan_expanded();
        value = pp_expr(2, 0);
    }
    return value;
}

long probe_identifier(void) {
    if (token != ID) return 0;
    char *keywords[] = {
        "alignas", "alignof", "auto", "bool", "break", "case", "char", "const",
        "constexpr", "continue", "default", "do", "double", "else", "enum",
        "extern", "false", "float", "for", "goto", "if", "inline", "int",
        "long", "nullptr", "register", "restrict", "return", "short", "signed",
        "sizeof", "static", "static_assert", "struct", "switch", "thread_local",
        "true", "typedef", "typeof", "typeof_unqual", "union", "unsigned",
        "void", "volatile", "while", "_Alignas", "_Alignof", "_Atomic", "_BitInt",
        "_Bool", "_Complex", "_Decimal32", "_Decimal64", "_Decimal128", "_Generic",
        "_Noreturn", "_Static_assert", "_Thread_local", "__builtin_va_list", 0
    };
    long i = 0;
    while (keywords[i]) {
        if (word(keywords[i++])) return 0;
    }
    return 1;
}

long pp_expr(long min, long evaluate) {
    descend();
    long op = token;
    long a = 0;
    pp_unsigned = 0;
    if (op == ID && probe_name(start, length)) {
        long attribute = word("__has_c_attribute");
        long kind = word("__has_embed") + 2 * word("__has_include_next");
        long header = kind || word("__has_include");
        long builtin = word("__has_builtin");
        long feature = word("__has_feature") || word("__has_extension");
        long identifier = word("__is_identifier");
        scan_expanded();
        if (token != '(') fail_frontend(DIAG_EXPECTED_OPEN_PAREN_IN_FEATURE_PROBE);
        scan_expanded();
        if (attribute) {
            if (attribute_kind()) a = 202311;
            scan_expanded();
            if (token == ':') {
                scan_expanded();
                if (token != ':') fail_frontend(DIAG_EXPECTED_ATTRIBUTE_NAMESPACE_SEPARATOR);
                scan_expanded();
                attribute_kind();
                scan_expanded();
                a = 0;
            }
        } else if (header) {
            a = resource(include_paths + include_depth * 4096, kind, 1, evaluate);
        } else {
            if (builtin)
                a = word("__builtin_va_start") || word("__builtin_va_end") ||
                    word("__builtin_va_arg") || word("__builtin_va_copy") ||
                    word("__builtin_offsetof") || word("__builtin_complex") ||
                    word("__builtin_add_overflow") || word("__builtin_sub_overflow") ||
                    word("__builtin_mul_overflow");
            if (feature)
                a = word("c_alignas") || word("c_alignof") || word("c_atomic") ||
                    word("c_generic_selections") || word("c_static_assert") || word("c_thread_local");
            if (identifier) a = probe_identifier();
            scan_expanded();
        }
        pp_unsigned = 0;
        if (token != ')') fail_frontend(DIAG_EXPECTED_CLOSE_PAREN_IN_FEATURE_PROBE);
        scan_expanded();
    } else if (word("defined")) {
        long t = scan();
        long parens = t == '(';
        if (parens) t = scan();
        if (t != ID) fail_frontend(DIAG_EXPECTED_A_MACRO_IDENTIFIER);
        a = macro_lookup(start, cursor - start) || probe_name(start, cursor - start) ||
            location_macro(start, cursor - start);
        if (parens && scan() != ')') fail_frontend(DIAG_EXPECTED_CLOSE_PAREN_AFTER_DEFINED);
        scan_expanded();
    } else if (op == NUM || op == ID) {
        if (op == NUM) {
            a = number;
            pp_unsigned = unsigned_type(literal_type);
        } else a = word("true");
        scan_expanded();
    } else {
        scan_expanded();
        if (op == '(') {
            a = pp_sequence(evaluate);
            if (token != ')') fail_frontend(DIAG_EXPECTED_CLOSE_PAREN_IN_HASH_IF);
            scan_expanded();
        } else if (op == '+' || op == '-' || op == '!' || op == '~') {
            a = pp_expr(13, evaluate);
            if (op == '-') {
                if (evaluate && !pp_unsigned && (unsigned long)a == (1ul << 63))
                    fail_frontend(DIAG_INVALID_ARITHMETIC_IN_HASH_IF);
                a = 0ul - a;
            }
            if (op == '~') a = ~a;
            if (op == '!') {
                a = !a;
                pp_unsigned = 0;
            }
        } else fail_frontend(DIAG_EXPECTED_EXPRESSION_IN_HASH_IF);
    }
    while (precedence(token) >= min) {
        op = token;
        long p = precedence(op);
        long uns = pp_unsigned;
        scan_expanded();
        if (op == '?') {
            long yes = pp_sequence(evaluate && a);
            uns = pp_unsigned;
            if (token != ':') fail_frontend(DIAG_EXPECTED_COLON_IN_HASH_IF);
            scan_expanded();
            long no = pp_expr(2, evaluate && !a);
            a = a ? yes : no;
            pp_unsigned = uns || pp_unsigned;
        } else {
            long run = evaluate && !(op == AND && !a) && !(op == OR && a);
            long b = pp_expr(p + 1, run);
            if (op != SHL && op != SHR) uns = uns || pp_unsigned;
            pp_unsigned = uns && p > 4 && p != 8 && p != 9;
            if (op == AND) a = a && b;
            else if (op == OR) a = a || b;
            else if (run && !fold_binary(op, a, b, uns ? TY_ULONG : TY_LONG, &a))
                fail_frontend(DIAG_INVALID_ARITHMETIC_IN_HASH_IF);
        }
    }
    ascend();
    return a;
}

long directive_begin(void) {
    long end = limit;
    long begin = cursor;
    directive_skip();
    limit = cursor;
    cursor = begin;
    prescan_depth = 1;
    scan_expanded();
    return end;
}

void line_directive(void) {
    in_line_directive = 1;
    long end = directive_begin();
    in_line_directive = 0;
    if (token != NUM || number < 1 || number > 2147483647) fail_frontend(DIAG_INVALID_HASH_LINE_NUMBER);
    long i = 0;
    while (i < length) {
        if (!pp_digit(source[start + i])) fail_frontend(DIAG_INVALID_HASH_LINE_NUMBER);
        i = i + 1;
    }
    long line = number;
    scan_expanded();
    char *name = input_name;
    if (token == STR) {
        long p = start + 1;
        long saved = pp_size;
        while (p < start + length - 1) {
            long c = escape(&p);
            if (!c) fail_frontend(DIAG_NULL_CHARACTER_IN_HASH_LINE_FILENAME);
            pp_char(c);
        }
        name = source + pp_source(pp_buffer, saved, pp_size);
        pp_size = saved;
        scan_expanded();
    }
    if (token) fail_frontend(DIAG_UNEXPECTED_TEXT_AFTER_HASH_LINE);
    prescan_depth = 0;
    limit = end;
    input_name = name;
    scan_line = line - 1 - splices_before(cursor);
}

long condition_value(void) {
    in_condition = 1;
    long end = directive_begin();
    long selected = pp_expr(2, 1);
    if (token) fail_frontend(DIAG_UNEXPECTED_TOKEN_IN_HASH_IF);
    prescan_depth = 0;
    in_condition = 0;
    limit = end;
    return selected != 0;
}

void byte_digits(long n) {
    if (n >= 10) byte_digits(n / 10);
    pp_char('0' + n % 10);
}

/* Parameter token lists are expanded once, then replayed around raw bytes. */
long resource(char *path, long kind, long probe, long run) {
    long embed = kind == 1;
    long angle = token == '<';
    long name = start + 1;
    long len = length - 2;
    if (angle) {
        name = cursor;
        while (cursor < limit && source[cursor] != '>') cursor = cursor + 1;
        if (cursor == limit) fail_frontend(DIAG_UNTERMINATED_HEADER_NAME);
        len = cursor - name;
        cursor = cursor + 1;
    } else if (token != STR) fail_frontend(DIAG_EXPECTED_A_HEADER_NAME);
    long part[4] = {0};
    long size[4];
    long cap = 9223372036854775807;
    scan_expanded();
    while (embed && token == ID) {
        long k = 0;
        if (word("prefix") || word("__prefix__")) k = 1;
        else if (word("suffix") || word("__suffix__")) k = 2;
        else if (word("if_empty") || word("__if_empty__")) k = 3;
        else if (!word("limit") && !word("__limit__")) fail_frontend(DIAG_UNKNOWN_EMBED_PARAMETER);
        if (part[k]) fail_frontend(DIAG_DUPLICATE_EMBED_PARAMETER);
        scan_expanded();
        if (token != '(') fail_frontend(DIAG_EXPECTED_OPEN_PAREN_IN_EMBED_PARAMETER);
        scan_expanded();
        if (!k) {
            part[0] = 1;
            cap = pp_expr(2, run);
            if (cap < 0 || token != ')') fail_frontend(DIAG_INVALID_EMBED_LIMIT);
        } else {
            long depth = 1;
            while (token) {
                if (token == '(') depth = depth + 1;
                if (token == ')') depth = depth - 1;
                if (!depth) break;
                pp_copy(start, start + length);
                pp_char(' ');
                scan_expanded();
            }
            if (!token) fail_frontend(DIAG_UNTERMINATED_EMBED_PARAMETER);
            part[k] = pp_source(pp_buffer, 0, pp_size);
            size[k] = pp_size;
            pp_size = 0;
        }
        scan_expanded();
    }
    if (!resolve_path(path, name, len, angle, embed, kind == 2)) {
        if (!probe) fail(embed ? "cannot open embed input" : "cannot open input");
        return 0;
    }
    if (builtin_text) return 1;
    if (!run || (!embed && !probe)) return 0;
    long fd = syscall(2, path, 2048, 0);
    if (fd < 0) {
        if (probe) return 0;
        fail_frontend(DIAG_CANNOT_OPEN_EMBED_INPUT);
    }
    if (!probe) track_input(fd);
    char buf[4096];
    long found = 0;
    if (probe && cap) cap = 1;
    while (cap) {
        long n = syscall(0, fd, buf, cap < 4096 ? cap : 4096);
        if (n < 0 && !probe) fail_frontend(DIAG_CANNOT_READ_EMBED_INPUT);
        if (n <= 0) {
            if (n < 0) found = -1;
            break;
        }
        if (probe) {
            found = 1;
            break;
        }
        if (!found && part[1]) pp_copy(part[1], part[1] + size[1]);
        long i = 0;
        while (i < n) {
            if (found) pp_char(',');
            byte_digits(buf[i] & 255);
            found = 1;
            i = i + 1;
        }
        cap = cap - n;
    }
    syscall(3, fd, 0, 0);
    if (found < 0) return 0;
    long tail = found ? 2 : 3;
    if (!probe && part[tail]) {
        pp_char(32);
        pp_copy(part[tail], part[tail] + size[tail]);
    }
    return embed && !found ? 2 : 1;
}

void file_directive(long kind) {
    if (include_depth >= 32) fail_frontend(DIAG_INCLUDE_NESTING_EXCEEDS_32_FILES);
    char *path = include_paths + include_depth * 4096;
    long end = directive_begin();
    resource(path, kind, 0, 1);
    if (token) fail_frontend(DIAG_UNEXPECTED_TEXT_AFTER_INCLUDE_PATH);
    prescan_depth = 0;
    limit = end;
    if (kind == 1) {
        long begin = pp_source(pp_buffer, 0, pp_size);
        pp_size = 0;
        push_macro(0, begin, source_size - 1);
    } else include_file(path);
}

void header_text(char *s) {
    while (*s) {
        pp_char(*s);
        s = s + 1;
    }
}

void two_digits(long n, long pad) {
    pp_char(n < 10 ? pad : '0' + n / 10);
    pp_char('0' + n % 10);
}

/* Generate the date and time once per compiler invocation, in UTC. */
long predefined_text(void) {
    header_text("#define __STDC__ 1\n#define __STDC_VERSION__ 202311L\n"
        "#define __STDC_IEC_60559_COMPLEX__ 201404L\n"
        "#define __STDC_IEC_60559_DFP__ 202311L\n"
        "#define __DEC_EVAL_METHOD__ 2\n#define __DECIMAL_BID_FORMAT__ 1\n"
        "#define __DEC32_MANT_DIG__ 7\n#define __DEC64_MANT_DIG__ 16\n#define __DEC128_MANT_DIG__ 34\n"
        "#define __DEC32_MIN_EXP__ (-94)\n#define __DEC32_MAX_EXP__ 97\n"
        "#define __DEC64_MIN_EXP__ (-382)\n#define __DEC64_MAX_EXP__ 385\n"
        "#define __DEC128_MIN_EXP__ (-6142)\n#define __DEC128_MAX_EXP__ 6145\n"
        "#define __DEC32_MIN__ 1E-95DF\n#define __DEC32_MAX__ 9.999999E96DF\n#define __DEC32_EPSILON__ 1E-6DF\n"
        "#define __DEC32_SUBNORMAL_MIN__ 0.000001E-95DF\n"
        "#define __DEC64_MIN__ 1E-383DD\n#define __DEC64_MAX__ 9.999999999999999E384DD\n"
        "#define __DEC64_EPSILON__ 1E-15DD\n#define __DEC64_SUBNORMAL_MIN__ 0.000000000000001E-383DD\n"
        "#define __DEC128_MIN__ 1E-6143DL\n"
        "#define __DEC128_MAX__ 9.999999999999999999999999999999999E6144DL\n"
        "#define __DEC128_EPSILON__ 1E-33DL\n"
        "#define __DEC128_SUBNORMAL_MIN__ 0.000000000000000000000000000000001E-6143DL\n"
        "#define __STDC_UTF_8__ 1\n#define __STDC_UTF_16__ 1\n#define __STDC_UTF_32__ 1\n"
        "#define __STDC_ISO_10646__ 201706L\n"
        "#define __BITINT_MAXWIDTH__ 64\n#define __STDC_EMBED_NOT_FOUND__ 0\n"
        "#define __STDC_EMBED_FOUND__ 1\n#define __STDC_EMBED_EMPTY__ 2\n");
    header_text("#define __linux__ 1\n#define __unix__ 1\n"
        "#define __x86_64__ 1\n#define __amd64__ 1\n#define __LP64__ 1\n#define _LP64 1\n"
        "#define __ELF__ 1\n#define __SIZEOF_POINTER__ 8\n#define __SIZEOF_LONG__ 8\n"
        "#define __ORDER_LITTLE_ENDIAN__ 1234\n#define __ORDER_BIG_ENDIAN__ 4321\n"
        "#define __ORDER_PDP_ENDIAN__ 3412\n#define __BYTE_ORDER__ __ORDER_LITTLE_ENDIAN__\n"
        "#define __SIZE_TYPE__ unsigned long\n#define __PTRDIFF_TYPE__ long\n"
        "#define __WCHAR_TYPE__ int\n#define __WINT_TYPE__ unsigned int\n"
        "#define __WCHAR_MAX__ 2147483647\n#define __CHAR_BIT__ 8\n");
    header_text(hosted ? "#define __STDC_HOSTED__ 1\n" : "#define __STDC_HOSTED__ 0\n");
    if (!hosted) header_text("#define __STDC_NO_THREADS__ 1\n");
    long now = syscall(201, 0, 0, 0);
    if (now < 0 || now > 253402300799) {
        header_text("#define __DATE__ \"??? ?? ????\"\n#define __TIME__ \"??:??:??\"\n");
    } else {
        long days = now / 86400;
        long year = 1970;
        long leap = 0;
        while (1) {
            leap = !(year % 4) && (year % 100 || !(year % 400));
            if (days < 365 + leap) break;
            days = days - 365 - leap;
            year = year + 1;
        }
        long month = 0;
        char *names = "JanFebMarAprMayJunJulAugSepOctNovDec";
        while (1) {
            long span = 31 - (month + (month >= 7)) % 2;
            if (month == 1) span = 28 + leap;
            if (days < span) break;
            days = days - span;
            month = month + 1;
        }
        header_text("#define __DATE__ \"");
        long i = 0;
        while (i < 3) {
            pp_char(names[month * 3 + i]);
            i = i + 1;
        }
        pp_char(' ');
        two_digits(days + 1, ' ');
        pp_char(' ');
        byte_digits(year);
        header_text("\"\n#define __TIME__ \"");
        two_digits(now / 3600 % 24, '0');
        pp_char(':');
        two_digits(now / 60 % 60, '0');
        pp_char(':');
        two_digits(now % 60, '0');
        header_text("\"\n");
    }
    long begin = pp_source(pp_buffer, 0, pp_size);
    pp_size = 0;
    return begin;
}

long expand_header(char *text) {
    long saved = pp_size;
    long line_start = 1;
    while (*text) {
        if (*text == 10) {
            pp_char(*text);
            text = text + 1;
            line_start = 1;
        } else if (*text == '@' && line_start) {
            header_text("#define ");
            line_start = 0;
            text = text + 1;
        } else if (*text == '~' && line_start) {
            char *name = text + 1;
            while (*text != ' ') text = text + 1;
            char *bits = text + 1;
            while (*text != 10) text = text + 1;
            char *fmt = "@INT$_MIN INT%_MIN\n@INT$_MAX INT%_MAX\n@UINT$_MAX UINT%_MAX\n"
                        "@INT$_WIDTH INT%_WIDTH\n@UINT$_WIDTH UINT%_WIDTH\n";
            while (*fmt) {
                if (*fmt == '@') header_text("#define ");
                else if (*fmt == '$' || *fmt == '%') {
                    char *p = *fmt == '$' ? name : bits;
                    while (*p > 32) {
                        pp_char(*p);
                        p = p + 1;
                    }
                } else pp_char(*fmt);
                fmt = fmt + 1;
            }
            line_start = 0;
        } else {
            pp_char(*text);
            line_start = 0;
            text = text + 1;
        }
    }
    long pos = pp_source(pp_buffer, saved, pp_size);
    pp_size = saved;
    return pos;
}
