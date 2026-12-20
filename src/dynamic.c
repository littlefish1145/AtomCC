/* Linux/glibc dynamic imports. Calls use eager GOT relocations. */
long libc_mode;
long libm_mode;
long imports;
long import_symbol[4096];
long import_got[4096];
long g_stub[4096];
int g_import[4096];
long interp_offset;
long interp_size;
long dynamic_offset;
long dynamic_size;

long dyn_alloc(long size, long align) {
    long i = dc;
    long at = allocate(size, align, 1) - data_base;
    while (i < dc) {
        data[i] = 0;
        i = i + 1;
    }
    return at;
}

void copy_to_data(long at, char *s, long n) {
    long i = 0;
    while (i < n) {
        data[at+i] = s[i];
        i = i + 1;
    }
}

long import_stub(long g) {
    if (g_stub[g]) return g_stub[g];
    if (imports >= 4095) fail("dynamic import capacity exceeded");
    imports = imports + 1;
    import_symbol[imports] = g;
    g_import[g] = imports;
    import_got[imports] = dyn_alloc(8, 8);
    g_stub[g] = pc;
    bytes(0x25ff, 2);
    bytes(data_base + import_got[imports] - text_base - pc - 4, 4);
    return g_stub[g];
}

void dynamic_tag(long tag, long value) {
    long at = dyn_alloc(16, 8);
    put(data, at, tag, 8);
    put(data, at + 8, value, 8);
}

void dynamic_metadata(void) {
    char *loader = "/lib64/ld-linux-x86-64.so.2";
    interp_size = slen(loader) + 1;
    interp_offset = dyn_alloc(interp_size, 1);
    copy_to_data(interp_offset, loader, interp_size);
    long symbols = dyn_alloc((imports + 1) * 24, 8);
    long relocations = imports;
    long d = 0;
    while (d < data_fix_count) {
        if (data_fix_symbol[d] > 0 && !global_value_defined(data_fix_symbol[d]))
            relocations = relocations + 1;
        d = d + 1;
    }
    long rela = dyn_alloc(relocations * 24, 8);
    long hash = dyn_alloc((imports + 4) * 4, 4);
    put(data, hash, 1, 4);
    put(data, hash + 4, imports + 1, 4);
    // Place names in one block, including the initial NUL and DT_NEEDED name.
    long library_names = libm_mode ? 21 : 11;
    long names_size = library_names;
    long i = 1;
    while (i <= imports) {
        long g = import_symbol[i];
        if (g) names_size = names_size + g_len[g] + 1;
        else names_size = names_size + 5;
        i = i + 1;
    }
    long strings = dyn_alloc(names_size, 1);
    copy_to_data(strings+1, "libc.so.6", 9);
    if (libm_mode) copy_to_data(strings+11, "libm.so.6", 9);
    long next_name = library_names;
    i = 1;
    while (i <= imports) {
        long g = import_symbol[i];
        long size = 4;
        char *name = "exit";
        if (g) {
            size = g_len[g];
            name = source + g_name[g];
        }
        copy_to_data(strings + next_name, name, size);
        put(data, symbols + i * 24, next_name, 4);
        long info = 18;
        if (g && (g_kind[g] == GLOBAL_OBJECT || g_kind[g] == GLOBAL_ARRAY)) info = 17;
        put(data, symbols + i * 24 + 4, info, 1);
        put(data, rela + (i - 1) * 24, data_base + import_got[i], 8);
        put(data, rela + (i - 1) * 24 + 8, (i << 32) + 6, 8);
        next_name = next_name + size + 1;
        i = i + 1;
    }
    d = 0;
    while (d < data_fix_count) {
        long g = data_fix_symbol[d];
        if (g > 0 && !global_value_defined(g)) {
            put(data, rela + (i - 1) * 24, data_base + data_fix_site[d], 8);
            put(data, rela + (i - 1) * 24 + 8, ((long)g_import[g] << 32) + 1, 8);
            put(data, rela + (i - 1) * 24 + 16, data_fix_addend[d], 8);
            i = i + 1;
        }
        d = d + 1;
    }
    dynamic_offset = (dc + 7) & -8;
    dynamic_tag(1, 1);
    if (libm_mode) dynamic_tag(1, 11);
    dynamic_tag(4, data_base + hash);
    dynamic_tag(5, data_base + strings);
    dynamic_tag(6, data_base + symbols);
    dynamic_tag(7, data_base + rela);
    dynamic_tag(8, relocations * 24);
    dynamic_tag(9, 24);
    dynamic_tag(10, names_size);
    dynamic_tag(11, 24);
    dynamic_tag(0, 0);
    dynamic_size = dc - dynamic_offset;
}
