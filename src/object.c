/* ELF64 ET_REL. Code offsets omit the space reserved for executable headers. */
char object_strings[1048576];
char object_symbols[98328];
char object_relas[393216];
long object_string_size = 1;
long object_index[4096];

long symbol_name(long g) {
    long at = object_string_size;
    long n = g_len[g];
    if (n >= 1048576 - at) fail("ELF string table capacity exceeded");
    long i = 0;
    while (i < n) {
        object_strings[at+i] = source[g_name[g]+i];
        i = i + 1;
    }
    object_string_size = at + n + 1;
    return at;
}

void elf_symbol(long i, long name, long info, long section_index, long value, long size) {
    long at = i * 24;
    put(object_symbols, at, name, 4);
    put(object_symbols, at + 4, info, 1);
    put(object_symbols, at + 6, section_index, 2);
    put(object_symbols, at + 8, value, 8);
    put(object_symbols, at + 16, size, 8);
}

void section(long at, long name, long kind, long flags, long offset, long size) {
    put(code, at, name, 4);
    put(code, at + 4, kind, 4);
    put(code, at + 8, flags, 8);
    put(code, at + 24, offset, 8);
    put(code, at + 32, size, 8);
    put(code, at + 48, 1, 8);
}

void write_object(char *path) {
    long text_size = pc - 232;
    long reloc_count = 0;
    long fi = 0;
    while (fi < fix_count) {
        long fs = fix_symbol[fi];
        if (!(fix_kind[fi] == 4 && fs > 0 && helper_global[fs])) reloc_count = reloc_count + 1;
        fi = fi + 1;
    }
    long data_rela_name = sizeof("\0.text\0.data\0.bss\0.rela.text\0.symtab\0.strtab\0.shstrtab\0.note.GNU-stack");
    long names_size = data_rela_name;
    long section_size = 576;
    char *names = "\0.text\0.data\0.bss\0.rela.text\0.symtab\0.strtab\0.shstrtab\0.note.GNU-stack\0.rela.data";
    if (data_fix_count) {
        names_size = names_size + 11;
        section_size = section_size + 64;
    }
    long text_offset = 64;
    long data_offset = (text_offset + text_size + 15) & -16;
    long rela_offset = (data_offset + dc + 15) & -16;
    long data_rela_offset = rela_offset + reloc_count * 24;
    long sym_offset = data_rela_offset + data_fix_count * 24;
    long symbols = 2;

    elf_symbol(1, 0, 3, 2, 0, 0);
    long g = 1;
    while (g <= globals) {
        if (g_const[g] && !helper_global[g]) {
            long index = 2;
            long value = g_address[g] - data_base;
            if (g_address[g] >= bss_base) {
                index = 3;
                value = g_address[g] - bss_base;
            }
            object_index[g] = symbols;
            elf_symbol(symbols, symbol_name(g), 1, index, value, g_size[g]);
            symbols = symbols + 1;
        }
        g = g + 1;
    }
    long first_global = symbols;
    g = 1;
    while (g <= globals) {
        if (g_kind[g] < GLOBAL_TYPEDEF && !g_const[g] && !helper_global[g]) {
            long index = 0;
            long value = 0;
            long info = 17;
            if (g_kind[g] == GLOBAL_FUNCTION) {
                info = 18;
                if (g_defined[g]) {
                    index = 1;
                    value = g_address[g] - 232;
                }
            } else if (g_address[g] >= bss_base) {
                index = 3;
                value = g_address[g] - bss_base;
            } else if (g_address[g]) {
                index = 2;
                value = g_address[g] - data_base;
            }
            object_index[g] = symbols;
            elf_symbol(symbols, symbol_name(g), info, index, value, g_size[g]);
            symbols = symbols + 1;
        }
        g = g + 1;
    }
    long i = 0;
    long rel = 0;
    while (i < fix_count) {
        g = fix_symbol[i];
        if (fix_kind[i] == 4 && g > 0 && helper_global[g]) {
            patch(fix_site[i], g_address[g]);
            i = i + 1;
            continue;
        }
        long index = 1;
        long addend = -4;
        if (g < 0) addend = -g - 5;
        else index = object_index[g];
        put(object_relas, rel * 24, fix_site[i] - 232, 8);
        put(object_relas, rel * 24 + 8, (index << 32) + fix_kind[i], 8);
        put(object_relas, rel * 24 + 16, addend, 8);
        rel = rel + 1;
        i = i + 1;
    }
    long str_offset = sym_offset + symbols * 24;
    long names_offset = str_offset + object_string_size;
    long sections_offset = (names_offset + names_size + 7) & -8;
    elf_header(1);
    put(code, 40, sections_offset, 8);
    put(code, 58, 64, 2);
    put(code, 60, section_size / 64, 2);
    put(code, 62, 7, 2);

    prevent_input_overwrite(path);
    char temp[4096];
    long fd = create_output(path, temp);
    write_all(fd, code, 64);
    write_all(fd, code + 232, text_size);
    long zero[2] = {0};
    write_all(fd, (char *)zero, data_offset - text_offset - text_size);
    write_all(fd, data, dc);
    write_all(fd, (char *)zero, rela_offset - data_offset - dc);
    write_all(fd, object_relas, reloc_count * 24);
    i = 0;
    while (i < data_fix_count) {
        char record[24];
        put(record, 0, data_fix_site[i], 8);
        put(record, 8, (object_index[data_fix_symbol[i]] << 32) + 1, 8);
        put(record, 16, 0, 8);
        write_all(fd, record, 24);
        i = i + 1;
    }
    write_all(fd, object_symbols, symbols * 24);
    write_all(fd, object_strings, object_string_size);
    write_all(fd, names, names_size);
    write_all(fd, (char *)zero, sections_offset - names_offset - names_size);

    i = 0;
    while (i < section_size) {
        code[i] = 0;
        i = i + 1;
    }
    section(64, 1, 1, 6, text_offset, text_size);
    section(128, 7, 1, 3, data_offset, dc);
    section(192, 13, 8, 3, rela_offset, bss);
    section(256, 18, 4, 64, rela_offset, reloc_count * 24);
    section(320, 29, 2, 0, sym_offset, symbols * 24);
    section(384, 37, 3, 0, str_offset, object_string_size);
    section(448, 45, 3, 0, names_offset, names_size);
    section(512, 55, 1, 0, sections_offset, 0);
    put(code, 128 + 48, 16, 8);
    put(code, 192 + 48, 16, 8);
    put(code, 256 + 40, 5, 4);
    put(code, 256 + 44, 1, 4);
    put(code, 256 + 48, 8, 8);
    put(code, 256 + 56, 24, 8);
    put(code, 320 + 40, 6, 4);
    put(code, 320 + 44, first_global, 4);
    put(code, 320 + 48, 8, 8);
    put(code, 320 + 56, 24, 8);
    if (data_fix_count) {
        section(576, data_rela_name, 4, 64, data_rela_offset, data_fix_count * 24);
        put(code, 576 + 40, 5, 4);
        put(code, 576 + 44, 2, 4);
        put(code, 576 + 48, 8, 8);
        put(code, 576 + 56, 24, 8);
    }
    write_all(fd, code, section_size);
    finish_output(fd, temp, path);
}
