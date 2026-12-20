/* ELF64 ET_REL. Code offsets omit the space reserved for executable headers. */
#include "atom.h"
char object_strings[1048576];
char object_symbols[196800];
char object_relas[786432];
char object_tdata[1048576];
long object_string_size = 1;
long object_index[8192];
long object_tls_off[8192];
long object_tls_sec[8192];
long object_extra_fix_tls[8192];

long symbol_name(long g) {
    long at = object_string_size;
    long begin = at;
    long p = g_name[g];
    long end = p + g_len[g];
    while (p < end) {
        unsigned long cp = 0;
        identifier_next(&p, end, &cp);
        unsigned char utf[4];
        long n = encode_utf8((long)cp, utf);
        if (n >= 1048576 - at) fail("ELF string table capacity exceeded");
        long i = 0;
        while (i < n) {
            object_strings[at + i] = (char)utf[i];
            i = i + 1;
        }
        at = at + n;
    }
    object_strings[at] = 0;
    object_string_size = at + 1;
    return begin;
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
    long has_tls = tls_size != 0;
    long tdata_size = 0;
    long tbss_size = 0;
    long tdata_align = 1;
    long tbss_align = 1;
    if (has_tls) {
        long tg = 1;
        while (tg <= globals) {
            if (g_tls[tg]) {
                long align = g_tls_align[tg];
                if (align < 1) align = 1;
                long sz = g_size[tg];
                long nonzero = 0;
                long addr = g_address[tg];
                if (addr && addr < bss_base) {
                    long base = addr - data_base;
                    long j = 0;
                    while (j < sz) {
                        if (data[base + j]) {
                            nonzero = 1;
                            break;
                        }
                        j = j + 1;
                    }
                    long d = 0;
                    while (!nonzero && d < data_fix_count) {
                        if (data_fix_site[d] >= base && data_fix_site[d] < base + sz)
                            nonzero = 1;
                        d = d + 1;
                    }
                }
                if (nonzero) {
                    long off = (tdata_size + align - 1) & -align;
                    object_tls_off[tg] = off;
                    object_tls_sec[tg] = 1;
                    long j = 0;
                    while (j < sz) {
                        object_tdata[off + j] = data[addr - data_base + j];
                        j = j + 1;
                    }
                    tdata_size = off + sz;
                    if (align > tdata_align) tdata_align = align;
                } else {
                    long off = (tbss_size + align - 1) & -align;
                    object_tls_off[tg] = off;
                    object_tls_sec[tg] = 2;
                    tbss_size = off + sz;
                    if (align > tbss_align) tbss_align = align;
                }
            }
            tg = tg + 1;
        }
    }
    long tls_fix_count = 0;
    long plain_fix_count = 0;
    long df = 0;
    while (df < data_fix_count) {
        long found = -1;
        if (has_tls) {
            long tg = 1;
            while (tg <= globals && found < 0) {
                if (g_tls[tg] && object_tls_sec[tg] == 1) {
                    long addr = g_address[tg];
                    long base = addr - data_base;
                    long site = data_fix_site[df];
                    if (site >= base && site < base + g_size[tg])
                        found = object_tls_off[tg] + (site - base);
                }
                tg = tg + 1;
            }
        }
        object_extra_fix_tls[df] = found;
        if (found >= 0) tls_fix_count = tls_fix_count + 1;
        else plain_fix_count = plain_fix_count + 1;
        df = df + 1;
    }
    long names_size = 107;
    long section_size = 576 + (has_tls ? 128 : 0) + (tls_fix_count ? 64 : 0) +
                        (plain_fix_count ? 64 : 0);
    char *names = "\0.text\0.data\0.bss\0.rela.text\0.symtab\0.strtab\0.shstrtab\0.note.GNU-stack\0.tdata\0.tbss\0.rela.tdata\0.rela.data";
    long text_offset = 64;
    long data_offset = (text_offset + text_size + 15) & -16;
    long tdata_offset = (data_offset + dc + 15) & -16;
    long tdata_end = has_tls ? tdata_offset + tdata_size : data_offset + dc;
    long rela_offset = (tdata_end + 15) & -16;
    long tbss_offset = tdata_offset + tdata_size;
    long tdata_rela_offset = rela_offset + reloc_count * 24;
    long data_rela_offset = tdata_rela_offset + tls_fix_count * 24;
    long sym_offset = data_rela_offset + plain_fix_count * 24;
    long symbols = 2;

    elf_symbol(1, 0, 3, 2, 0, 0);
    long g = 1;
    while (g <= globals) {
        if (!helper_global[g] && g_kind[g] < GLOBAL_TYPEDEF && (g_const[g] || g_static[g] || (g_kind[g] == GLOBAL_FUNCTION && g_inline_def[g]))) {
            long index = 0;
            long value = 0;
            long info = 1;
            if (g_kind[g] == GLOBAL_FUNCTION) {
                info = 2;
                if (g_defined[g]) {
                    index = 1;
                    value = g_address[g] - 232;
                }
            } else if (g_tls[g] && g_allocated[g]) {
                index = object_tls_sec[g] == 1 ? 9 : 10;
                value = object_tls_off[g];
                info = 6;
            } else if (g_allocated[g]) {
                if (g_address[g] >= bss_base) {
                    index = 3;
                    value = g_address[g] - bss_base;
                } else {
                    index = 2;
                    value = g_address[g] - data_base;
                }
            }
            object_index[g] = symbols;
            elf_symbol(symbols, symbol_name(g), info, index, value, g_size[g]);
            symbols = symbols + 1;
        }
        g = g + 1;
    }
    long first_global = symbols;
    g = 1;
    while (g <= globals) {
        if (g_kind[g] < GLOBAL_TYPEDEF && !g_const[g] && !g_static[g] && !helper_global[g] &&
            !(g_kind[g] == GLOBAL_FUNCTION && g_inline_def[g])) {
            long index = 0;
            long value = 0;
            long info = 17;
            if (g_kind[g] == GLOBAL_FUNCTION) {
                info = 18;
                if (g_defined[g]) {
                    index = 1;
                    value = g_address[g] - 232;
                }
            } else if (g_tls[g] && g_allocated[g]) {
                index = object_tls_sec[g] == 1 ? 9 : 10;
                value = object_tls_off[g];
                info = 22;
            } else if (g_allocated[g]) {
                if (g_address[g] >= bss_base) {
                    index = 3;
                    value = g_address[g] - bss_base;
                } else {
                    index = 2;
                    value = g_address[g] - data_base;
                }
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
        if (fix_kind[i] == 23) addend = 0;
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
    if (has_tls) {
        write_all(fd, (char *)zero, tdata_offset - (data_offset + dc));
        write_all(fd, object_tdata, tdata_size);
        write_all(fd, (char *)zero, rela_offset - (tdata_offset + tdata_size));
    } else {
        write_all(fd, (char *)zero, rela_offset - (data_offset + dc));
    }
    write_all(fd, object_relas, reloc_count * 24);
    i = 0;
    while (i < data_fix_count) {
        if (object_extra_fix_tls[i] >= 0) {
            long dg = data_fix_symbol[i];
            long index = dg > 0 ? object_index[dg] : 1;
            long addend = data_fix_addend[i];
            char record[24];
            put(record, 0, object_extra_fix_tls[i], 8);
            put(record, 8, (index << 32) + 1, 8);
            put(record, 16, addend, 8);
            write_all(fd, record, 24);
        }
        i = i + 1;
    }
    i = 0;
    while (i < data_fix_count) {
        if (object_extra_fix_tls[i] < 0) {
            long dg = data_fix_symbol[i];
            long index = dg > 0 ? object_index[dg] : 1;
            long addend = data_fix_addend[i];
            char record[24];
            put(record, 0, data_fix_site[i], 8);
            put(record, 8, (index << 32) + 1, 8);
            put(record, 16, addend, 8);
            write_all(fd, record, 24);
        }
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
    long next_section = 9;
    if (has_tls) {
        section(576, 71, 1, 0x403, tdata_offset, tdata_size);
        put(code, 576 + 48, tdata_align, 8);
        section(640, 78, 8, 0x403, tbss_offset, tbss_size);
        put(code, 640 + 48, tbss_align, 8);
        next_section = 11;
    }
    if (tls_fix_count) {
        long rela_section = next_section * 64;
        section(rela_section, 84, 4, 64, tdata_rela_offset, tls_fix_count * 24);
        put(code, rela_section + 40, 5, 4);
        put(code, rela_section + 44, 9, 4);
        put(code, rela_section + 48, 8, 8);
        put(code, rela_section + 56, 24, 8);
        next_section = next_section + 1;
    }
    if (plain_fix_count) {
        long rela_section = next_section * 64;
        section(rela_section, 96, 4, 64, data_rela_offset, plain_fix_count * 24);
        put(code, rela_section + 40, 5, 4);
        put(code, rela_section + 44, 2, 4);
        put(code, rela_section + 48, 8, 8);
        put(code, rela_section + 56, 24, 8);
    }
    write_all(fd, code, section_size);
    finish_output(fd, temp, path);
}
