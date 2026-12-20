/* Compile Annex-G complex and decimal helpers with AtomCC itself on first use. */

#include "decimal_helpers.h"
#include "decimal_runtime_text.h"

void append_runtime_source(char *text) {
    long n = slen(text);
    if (source_size + n + 1 >= SOURCE_CAPACITY) fail("source capacity exceeded");
    long i = 0;
    while (i < n) {
        source[source_size] = text[i];
        source_size = source_size + 1;
        i = i + 1;
    }
}

void append_packed_runtime(const unsigned char *text) {
    long size = packed_text_size(text);
    if (size >= SOURCE_CAPACITY - source_size - 1) fail("source capacity exceeded");
    unpack_text(source + source_size, text, size);
    source_size += size;
}

void runtime_translation_unit(long definitions, long definitions_end) {
    /* Only retained calls need helpers. Type probes and unevaluated
     * expressions have already discarded their relocation records. */
    long runtime_needed = 0;
    long decimal_runtime_needed = 0;
    long fix = 0;
    while (fix < fix_count) {
        if (fix_kind[fix] == 10) {
            if (fix_symbol[fix] >= 100) decimal_runtime_needed = 1;
            else runtime_needed = 1;
        }
        fix = fix + 1;
    }
    long memory_needed = memory_runtime_mask();
    long atomic_needed = atomic_runtime_needed();
    if (!runtime_needed && !decimal_runtime_needed && !memory_needed && !atomic_needed) return;
    macro_count = 0;
    parameter_used = 0;
    predefined_count = 0;
    cursor = definitions;
    limit = definitions_end;
    space();
    predefined_count = macro_count;
    physical_name = input_name = "<runtime>";
    scan_line = 1 - splice_count;
    input_line = 1;
    cond_depth = 0;
    cond_floor = 0;
    include_depth = 0;
    macro_depth = 0;
    prescan_depth = 0;
    nesting = 0;
    depth = 0;
    constant_context = 0;
    lvalue = 0;
    array_size = 0;
    long first = globals + 1;
    long saved_ir = dump_ir;
    dump_ir = 0;
    long start_pos = source_size;
    if (atomic_needed) append_runtime_source(atomic_runtime_source);
    long mem = 0;
    while (mem < 5) {
        if (memory_needed & (1 << mem)) append_runtime_source(memory_source(mem));
        mem = mem + 1;
    }
    if (decimal_runtime_needed) append_packed_runtime(decimal_runtime_packed);
    if (runtime_needed) append_packed_runtime(complex_runtime_packed);
    source[source_size] = 0;
    source_size = source_size + 1;
    cursor = start_pos;
    limit = source_size - 1;
    next();
    translation_unit();
    dump_ir = saved_ir;
    long i = first;
    while (i <= globals) {
        helper_global[i] = 1;
        i = i + 1;
    }
    if (runtime_needed) {
        i = 1;
        while (i <= globals) {
            if (named(g_name[i], g_len[i], "__atom_mul_f")) runtime_helpers[0] = i;
            else if (named(g_name[i], g_len[i], "__atom_mul_d")) runtime_helpers[1] = i;
            else if (named(g_name[i], g_len[i], "__atom_mul_l")) runtime_helpers[2] = i;
            else if (named(g_name[i], g_len[i], "__atom_div_f")) runtime_helpers[3] = i;
            else if (named(g_name[i], g_len[i], "__atom_div_d")) runtime_helpers[4] = i;
            else if (named(g_name[i], g_len[i], "__atom_div_l")) runtime_helpers[5] = i;
            i = i + 1;
        }
        i = 0;
        while (i < 6) {
            if (!runtime_helpers[i]) fail("missing complex runtime helper");
            i = i + 1;
        }
    }
    if (decimal_runtime_needed) {
        long id = 0;
        while (id < DEC_HELPER_COUNT) {
            char *hname = dec_helper_suffix(id);
            long found = 0;
            long j = 1;
            while (j <= globals) {
                if (g_kind[j] == GLOBAL_FUNCTION && g_len[j] > 11 &&
                    named(g_name[j], 11, "__atom_dec_") && named(g_name[j]+11, g_len[j]-11, hname)) {
                    found = j;
                    break;
                }
                j = j + 1;
            }
            if (!found) fail("missing decimal runtime helper");
            runtime_dec_helpers[id] = found;
            id = id + 1;
        }
    }
    i = 0;
    while (i < fix_count) {
        if (fix_kind[i] == 10) {
            long k = fix_symbol[i];
            if (k < 100) fix_symbol[i] = runtime_helpers[k];
            else fix_symbol[i] = runtime_dec_helpers[k - 100];
            fix_kind[i] = 4;
        }
        i = i + 1;
    }
}
