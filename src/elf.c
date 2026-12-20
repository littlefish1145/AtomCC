#include "atom.h"

/* ELF64 image headers and executable output. */
long page(long n) {
    return (n + 4095) & -4096;
}

void elf_header(long kind) {
    put(code, 0, 0x464c457f, 4);
    put(code, 4, 0x010102, 4);
    put(code, 16, 0x003e0000 + kind, 4);
    put(code, 20, 1, 4);
    put(code, 52, 64, 2);
}

void finish_output(long fd, char *temp, char *path) {
    if (syscall(3, fd, 0, 0) < 0 || syscall(82, temp, path, 0) < 0)
        fail("cannot finish output");
    pending_output = 0;
}

void segment(long at, long flags, long offset, long address, long files, long memory) {
    put(code, at, 1, 4);
    put(code, at + 4, flags, 4);
    put(code, at + 8, offset, 8);
    put(code, at + 16, address, 8);
    put(code, at + 24, address, 8);
    put(code, at + 32, files, 8);
    put(code, at + 40, memory, 8);
    put(code, at + 48, 4096, 8);
}

void write_elf(char *path) {
    long tls_aligned = 0;
    if (tls_size) {
        tls_aligned = (tls_size + tls_align - 1) & -tls_align;
        if (!tls_aligned) tls_aligned = 1;
    }
    long m = 1;
    while (m <= globals && (g_static[m] || !named(g_name[m], g_len[m], "main"))) m = m + 1;
    if (m > globals || g_kind[m] != GLOBAL_FUNCTION || !g_defined[m]) fail("missing main definition");
    long signature = g_signature[m] - TY_FUNCTION;
    long arity = signature_arity[signature];
    long at = signature_base[signature];
    if (g_type[m] != TY_INT || signature_variadic[signature] || (arity != 0 && arity != 2) ||
        (arity == 2 && (signature_args[at] != TY_INT || signature_args[at + 1] != TY_CHAR + 2 * TY_POINTER)))
        fail("main must be int main(void) or int main(int, char **)");
    if (libc_mode) import_stub(0);
    long i = 0;
    while (i < fix_count) {
        if (fix_kind[i] == 5 || fix_kind[i] == FIX_ANCHORED_OBJECT || fix_kind[i] == FIX_TABLE_CALL ||
            fix_kind[i] == FIX_RIP_IMM8 || fix_kind[i] == FIX_INDEXED_OBJECT) {
            i = i + 1;
            continue;
        }
        if (fix_kind[i] == 23) {
            long tg = fix_symbol[i];
            put(code, fix_site[i], g_tls_off[tg] - tls_aligned, 4);
            i = i + 1;
            continue;
        }
        if (fix_kind[i] == 26) {
            long dg = fix_symbol[i];
            if (!global_value_defined(dg) || g_kind[dg] == GLOBAL_FUNCTION) {
                if (libc_mode) {
                    long stub = import_stub(dg);
                    code[fix_site[i] - 2] = (char)0x8b;
                    put(code, fix_site[i], stub + 6 + signed_word(stub + 2) - fix_site[i] - 4, 4);
                } else {
                    say(2, "undefined object: ");
                    write_all(2, source + g_name[dg], g_len[dg]);
                    say(2, "\n");
                    fail("unresolved internal object address");
                }
            }
            i = i + 1;
            continue;
        }
        long g = fix_symbol[i];
        if (g_defined[g]) {
            patch(fix_site[i], g_address[g]);
        } else if (libc_mode && !g_static[g]) {
            long stub = import_stub(g);
            if (fix_kind[i] == 2) {
                // Change LEA to MOV and use the stub's GOT slot.
                code[fix_site[i] - 2] = (char)0x8b;
                patch(fix_site[i], stub + 6 + signed_word(stub + 2));
            } else patch(fix_site[i], stub);
        } else {
            say(2, "undefined function: ");
            write_all(2, source + g_name[g], g_len[g]);
            say(2, "\n");
            fail("unresolved internal call");
        }
        i = i + 1;
    }
    i = 0;
    while (i < data_fix_count) {
        long dg = data_fix_symbol[i];
        if (dg > 0 && !global_value_defined(dg)) {
            if (libc_mode) import_stub(dg);
            else {
                say(2, "undefined function: ");
                write_all(2, source + g_name[dg], g_len[dg]);
                say(2, "\n");
                fail("unresolved function address in initializer");
            }
        }
        i = i + 1;
    }
    long tls_file_at = 0;
    if (tls_size) {
        tls_file_at = (dc + tls_align - 1) & -tls_align;
        if (tls_file_at + tls_size > 1048576) fail("global storage capacity exceeded");
        long k = 0;
        while (k < tls_size) {
            data[tls_file_at + k] = 0;
            k = k + 1;
        }
        long gi = 1;
        while (gi <= globals) {
            if (g_tls[gi]) {
                long sz = g_size[gi];
                long off = g_tls_off[gi];
                long addr = g_address[gi];
                long j = 0;
                while (j < sz) {
                    char val;
                    if (addr >= bss_base) val = 0;
                    else val = data[addr - data_base + j];
                    data[tls_file_at + off + j] = val;
                    j = j + 1;
                }
            }
            gi = gi + 1;
        }
        dc = tls_file_at + tls_size;
    }
    long entry = pc;
    long call_base_site = 0;
    if (call_table_count) {
        byte(0xbb);
        call_base_site = pc;
        bytes(0, 4);
    }
    long tls_fs_site = 0;
    if (tls_size && !libc_mode) {
        byte(0xbf);
        bytes(0x1002, 4);
        byte(0x48);
        byte(0xbe);
        tls_fs_site = pc;
        bytes(0, 8);
        byte(0xb8);
        bytes(158, 4);
        insn(0x050f);
        /* Static TLS uses FS:0 as the self pointer, like a minimal TCB. */
        insn(0x368948);
    }
    long anchor = 0;
    while (anchor < BSS_ANCHORS && bss_anchor[anchor]) {
        byte(0x41);
        byte(0xbd + anchor);
        bytes(bss_anchor[anchor], 4);
        anchor++;
    }
    if (arity == 2) {
        insn(0x243c8b48);
        insn(0x24748d48);
        byte(8);
    }
    patch(jump(0xe8), g_address[m]);
    insn(0xc789);
    if (libc_mode) {
        patch(jump(0xe8), g_stub[0]);
        dynamic_metadata();
    }
    byte(0xb8);
    bytes(60, 4);
    insn(0x050f);
    if (call_base_site) {
        put(code, call_base_site, text_base + pc + (call_table_count / 2) * 8, 4);
        long slot = 0;
        while (slot < call_table_count) {
            bytes(text_base + g_address[call_table[slot++]], 8);
        }
    }

    long has_data = dc || bss;
    long end = pc;
    long data_bias = 0;
    if (has_data) {
        end = page(pc);
        // Match the file offset's page residue without giving the RW mapping
        // execute permission. The loader uses separate private mappings.
        if (optimize && !libc_mode && dc && dc + ((pc + 15) & 4080) <= bss_base - data_base) {
            end = (pc + 15) & -16;
            data_bias = end & 4095;
        }
    }
    i = 0;
    while (i < data_fix_count) {
        long dg = data_fix_symbol[i];
        long add = data_fix_addend[i];
        if (dg > 0 && global_value_defined(dg)) {
            long value;
            if (g_kind[dg] == GLOBAL_FUNCTION) value = text_base + g_address[dg] + add;
            else if (g_address[dg] >= bss_base) value = g_address[dg] + add;
            else value = g_address[dg] + data_bias + add;
            put(data, data_fix_site[i], value, 8);
        } else if (dg < 0) {
            put(data, data_fix_site[i], data_base + data_bias + add, 8);
        } else if (dg == 0) {
            put(data, data_fix_site[i], add, 8);
        }
        i = i + 1;
    }
    if (tls_size) {
        long gi = 1;
        while (gi <= globals) {
            if (g_tls[gi]) {
                long sz = g_size[gi];
                long off = g_tls_off[gi];
                long addr = g_address[gi];
                long j = 0;
                while (j < sz) {
                    char val;
                    if (addr >= bss_base) val = 0;
                    else val = data[addr - data_base + j];
                    data[tls_file_at + off + j] = val;
                    j = j + 1;
                }
            }
            gi = gi + 1;
        }
    }
    i = 0;
    while (i < fix_count) {
        if (fix_kind[i] == 5) put(code, fix_site[i], fix_symbol[i] + data_bias, 4);
        if (fix_kind[i] == 26 || fix_kind[i] == FIX_RIP_IMM8 || fix_kind[i] == FIX_INDEXED_OBJECT) {
            long dg = fix_symbol[i];
            if (fix_kind[i] != 26 && !global_value_defined(dg))
                fail("unresolved internal object address");
            if (global_value_defined(dg) && g_kind[dg] != GLOBAL_FUNCTION) {
                long target = g_address[dg] >= bss_base ? g_address[dg] : g_address[dg] + data_bias;
                long end = fix_site[i] + 4 + (fix_kind[i] == FIX_RIP_IMM8);
                if (fix_kind[i] == FIX_INDEXED_OBJECT) target += signed_word(fix_site[i]);
                else target -= text_base + end;
                put(code, fix_site[i], target, 4);
            }
        }
        i = i + 1;
    }
    if (tls_size && !libc_mode && tls_fs_site)
        put(code, tls_fs_site, data_base + data_bias + tls_file_at + tls_aligned, 8);
    elf_header(2);
    put(code, 24, text_base + entry, 8);
    put(code, 32, 64, 8);
    put(code, 54, 56, 2);
    long text_header = 64;
    long count = 2 + has_data + (tls_size != 0);
    if (libc_mode) {
        count = 5 + (tls_size != 0);
        text_header = 120;
        segment(64, 4, end + interp_offset, data_base + interp_offset, interp_size, interp_size);
        put(code, 64, 3, 4);
        put(code, 64 + 48, 1, 8);
    }
    put(code, 56, count, 2);
    segment(text_header, 5, 0, text_base, pc, pc);
    long stack_header = text_header + 56;
    if (has_data) {
        long memory = dc;
        if (bss) memory = bss_base - data_base - data_bias + bss;
        if (tls_size && !libc_mode) {
            long tls_need = tls_file_at + tls_aligned + 8;
            if (tls_need > memory) memory = tls_need;
        }
        segment(stack_header, 6, end, data_base + data_bias, dc, memory);
        stack_header = stack_header + 56;
    }
    if (libc_mode) {
        segment(stack_header, 6, end + dynamic_offset, data_base + dynamic_offset,
                dynamic_size, dynamic_size);
        put(code, stack_header, 2, 4);
        put(code, stack_header + 48, 8, 8);
        stack_header = stack_header + 56;
    }
    if (tls_size) {
        long tls_vaddr = data_base + data_bias + tls_file_at;
        put(code, stack_header, 7, 4);
        put(code, stack_header + 4, 4, 4);
        put(code, stack_header + 8, end + tls_file_at, 8);
        put(code, stack_header + 16, tls_vaddr, 8);
        put(code, stack_header + 24, tls_vaddr, 8);
        put(code, stack_header + 32, tls_size, 8);
        put(code, stack_header + 40, tls_size, 8);
        put(code, stack_header + 48, tls_align, 8);
        stack_header = stack_header + 56;
    }
    put(code, stack_header, 0x6474e551, 4);
    put(code, stack_header + 4, 6, 4);
    prevent_input_overwrite(path);
    char temp[4096];
    long fd = create_output(path, temp);
    write_all(fd, code, end);
    write_all(fd, data, dc);
    finish_output(fd, temp, path);
}
