/* Compile Annex-G complex and decimal helpers with AtomCC itself on first use. */

#include "atom.h"
#include "decimal_core.h"
#include "decimal_helpers.h"
#include "decimal_runtime_text.h"

char decimal_runtime_decoded[131072];
long decimal_runtime_decoded_len;

char *decimal_runtime_text(void) {
    if (decimal_runtime_decoded_len) return decimal_runtime_decoded;
    decimal_runtime_decoded_len = lzss_unpack(decimal_runtime_compressed,
        DECIMAL_RUNTIME_COMPRESSED_LEN, decimal_runtime_decoded, 131072);
    return decimal_runtime_decoded;
}

void append_runtime_source(char *text) {
    long n = slen(text);
    if (source_size + n + 1 >= 1048576) fail("source capacity exceeded");
    long i = 0;
    while (i < n) {
        source[source_size] = text[i];
        source_size = source_size + 1;
        i = i + 1;
    }
}

void runtime_translation_unit(long definitions, long definitions_end) {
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
    if (decimal_runtime_needed) append_runtime_source(decimal_runtime_text());
    if (runtime_needed) append_runtime_source(runtime_source_text(0));
    if (ckd_runtime_needed) append_runtime_source(runtime_source_text(1));
    if (atomic_runtime_needed) append_runtime_source(runtime_source_text(2));
    source[source_size] = 0;
    source_size = source_size + 1;
    cursor = start_pos;
    limit = source_size - 1;
    next();
    translation_unit();
    dump_ir = saved_ir;
    long i = first;
    while (i <= globals) {
        if (g_kind[i] == GLOBAL_FUNCTION) helper_global[i] = 1;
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
            char *hname = dec_helper_name(id);
            long found = 0;
            long j = 1;
            while (j <= globals) {
                if (g_kind[j] == GLOBAL_FUNCTION && named(g_name[j], g_len[j], hname)) {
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
    if (ckd_runtime_needed) {
        i = 1;
        while (i <= globals) {
            if (named(g_name[i], g_len[i], "__atom_ckd_add")) runtime_ckd_helpers[0] = i;
            else if (named(g_name[i], g_len[i], "__atom_ckd_sub")) runtime_ckd_helpers[1] = i;
            else if (named(g_name[i], g_len[i], "__atom_ckd_mul")) runtime_ckd_helpers[2] = i;
            i = i + 1;
        }
        i = 0;
        while (i < 3) {
            if (!runtime_ckd_helpers[i]) fail("missing checked arithmetic helper");
            i = i + 1;
        }
    }
    if (atomic_runtime_needed) {
        i = 1;
        while (i <= globals) {
            if (named(g_name[i], g_len[i], "__atom_big_load")) atomic_helpers[0] = i;
            else if (named(g_name[i], g_len[i], "__atom_big_store")) atomic_helpers[1] = i;
            else if (named(g_name[i], g_len[i], "__atom_big_exchange")) atomic_helpers[2] = i;
            else if (named(g_name[i], g_len[i], "__atom_big_cmpxchg")) atomic_helpers[3] = i;
            i = i + 1;
        }
        i = 0;
        while (i < 4) {
            if (!atomic_helpers[i]) fail("missing atomic runtime helper");
            i = i + 1;
        }
    }
    i = 0;
    while (i < fix_count) {
        if (fix_kind[i] == 10) {
            long k = fix_symbol[i];
            if (k >= 2000) fix_symbol[i] = atomic_helpers[k - 2000];
            else if (k < 100) fix_symbol[i] = runtime_helpers[k];
            else if (k < 1000) fix_symbol[i] = runtime_dec_helpers[k - 100];
            else fix_symbol[i] = runtime_ckd_helpers[k - 1000];
            fix_kind[i] = 4;
        }
        i = i + 1;
    }
}
