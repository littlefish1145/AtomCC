#include "atom.h"

/* Slots 0..5 are integer registers, 6..13 are XMM0..XMM7.
 * fp class 1 uses XMM registers, class 2 is stack-only x87. */
struct Argument {
    int words, staged, reg, stack, align, fp, bytes, reg2;
};

/* Classes: 0 integer, 1 SSE, 2 x87, 3 SSE complex float,
 * 4 two-register SSE complex double, 5 memory/return-ST complex long double,
 * 6 decimal floating in one XMM register. */
/* Merge INTEGER and SSE classes for one eightbyte. INTEGER dominates. */
long aggregate_chunk(long t, long offset, long chunk) {
    t = plain(t);
    if (array_type(t)) {
        long item = element[t - TY_ARRAY];
        long i = 0;
        long cls = 0;
        while (i < bound[t - TY_ARRAY]) {
            cls = cls | aggregate_chunk(item, offset + i * width(item), chunk);
            i = i + 1;
        }
        return cls;
    }
    if (aggregate(t)) {
        long m = aggregate_first[t - TY_AGGREGATE];
        long cls = 0;
        while (m) {
            if (!member_len[m] && !member_bits[m] && !aggregate(plain(member_type[m]))) {
                m = member_next[m];
                continue;
            }
            long count = member_array[m];
            if (!count) count = 1;
            long i = 0;
            while (i < count) {
                cls = cls | aggregate_chunk(member_type[m], offset + member_offset[m] +
                    i * width(member_type[m]), chunk);
                i = i + 1;
            }
            m = member_next[m];
        }
        return cls;
    }
    if (offset >= chunk + 8 || offset + width(t) <= chunk) return 0;
    if (t == TY_EXT) return offset == chunk ? 4 : 8;
    if (t == TY_DEC128) return offset == chunk ? 2 : 16;
    if (t == TY_FLOAT || t == TY_DOUBLE || t == TY_CFLOAT || t == TY_CDOUBLE ||
        t == TY_DEC32 || t == TY_DEC64) return 2;
    return 1;
}

long fp_class(long t) {
    t = plain(t);
    if (decimal_type(t)) return 6;
    if (complex_type(t)) {
        if (t == TY_CFLOAT) return 3;
        if (t == TY_CDOUBLE) return 4;
        return 5;
    }
    if (floating(t)) return t == TY_EXT ? 2 : 1;
    if (aggregate(t) && width(t) <= 16) {
        long a = aggregate_chunk(t, 0, 0);
        long b = width(t) > 8 ? aggregate_chunk(t, 0, 8) : 0;
        if (a == 4 && b == 8) return 2;
        if ((a | b) & 12) return 7;
        if (a == 2 && b == 16) return 12;
        if (b == 16 || ((b & 2) && !(b & 1))) b = 2;
        /* A trailing NO_CLASS eightbyte is padding and takes no register. */
        if (width(t) > 8 && !b) return 16 + (a == 2);
        long mask = (a == 2) + 2 * (b == 2);
        if (mask) return 8 + mask;
    }
    return 0;
}

long arg_words(long t) {
    return (width(t) + 7) / 8;
}

long direct_return_size(long size) {
    return size == 1 || size == 2 || size == 4 || size == 8 || size == 16;
}

long arg_reg(long slot) {
    return (0x981267 >> (4 * slot)) & 15;
}

/* Frame and stack operands share the displacement selection and REX rules. */
void abi_mem(long opcode, long reg, long size, long stack, long offset) {
    long rex = 0x40 + ((reg & 8) >> 1);
    long rm = 5 - stack + (reg & 7) * 8;
    if (size == 2) byte(0x66);
    if (size == 8) rex = rex + 8;
    if (rex != 0x40 || (size == 1 && reg >= 4)) byte(rex);
    byte(opcode);
    if (stack && !offset && optimize) {
        byte(rm);
        byte(0x24);
    } else if (offset >= -128 && offset <= 127 && optimize) {
        byte(0x40 + rm);
        if (stack) byte(0x24);
        byte(offset);
    } else {
        byte(0x80 + rm);
        if (stack) byte(0x24);
        bytes(offset, 4);
    }
}

void xmm_mem(long reg, long t, long stack, long offset) {
    byte(fp_prefix(t));
    byte(15);
    abi_mem(stack ? 0x10 : 0x11, reg, 4, stack, offset);
}

void xmm128_mem(long reg, long stack, long offset) {
    byte(15);
    abi_mem(stack ? 0x10 : 0x11, reg, 4, stack, offset);
}

void save_return_pointer(long offset) {
    abi_mem(0x89, 7, 8, 0, offset);
}

void change_stack(long amount) {
    if (!amount) return;
    /* One word of padding. Cleanup may clobber caller-saved rcx. */
    if (optimize && (amount == 8 || amount == -8)) {
        byte(amount > 0 ? 0x50 : 0x59);
        return;
    }
    long opcode = 0xec;
    if (amount < 0) {
        opcode = 0xc4;
        amount = -amount;
    }
    if (amount <= 127) {
        insn(0x8348);
        byte(opcode);
        byte(amount);
    } else {
        insn(0x8148);
        byte(opcode);
        bytes(amount, 4);
    }
}

long xmm_count;

/* Return the outgoing stack area in eightbytes, without alignment padding. */
long place_arguments(struct Argument *args, long argc, long hidden, long *gp) {
    long reg = hidden;
    xmm_count = 0;
    long stack = 0;
    long i = 0;
    while (i < argc) {
        long words = args[i].words;
        long mask = args[i].fp - 8;
        long nf = (mask & 1) + ((mask >> 1) & 1);
        long registers = words - (args[i].fp >= 16);
        if (args[i].fp >= 8 && args[i].fp != 12 && reg + registers - nf <= 6 && xmm_count + nf <= 8) {
            args[i].reg = (mask & 1) ? 6 + xmm_count : reg;
            if (mask & 1) xmm_count = xmm_count + 1;
            else reg = reg + 1;
            if (registers == 2) {
                args[i].reg2 = (mask & 2) ? 6 + xmm_count : reg;
                if (mask & 2) xmm_count = xmm_count + 1;
                else reg = reg + 1;
            }
        } else if ((args[i].fp == 1 || args[i].fp == 3 || args[i].fp == 6 || args[i].fp == 12) && xmm_count < 8) {
            args[i].reg = 6 + xmm_count;
            xmm_count = xmm_count + 1;
        } else if (args[i].fp == 4 && xmm_count + 2 <= 8) {
            args[i].reg = 6 + xmm_count;
            xmm_count = xmm_count + 2;
        } else if (!args[i].fp && words <= 2 && reg + words <= 6) {
            args[i].reg = reg;
            reg = reg + words;
        } else {
            args[i].reg = -1;
            if (args[i].align > 8) stack = (stack + 1) & -2;
            args[i].stack = stack;
            stack = stack + words;
        }
        i = i + 1;
    }
    if (gp) *gp = reg * 8;
    return stack;
}

void stage_object(long size, long words) {
    if (optimize && (size == 8 || size == 16)) {
        if (size == 16) insn(0x0870ff);
        insn(0x30ff);
        depth = depth + words;
        return;
    }
    if (optimize && (size == 1 || size == 2 || size == 4)) {
        load(size, 1);
        push();
        return;
    }
    change_stack(words * 8);
    insn(0xc68948);
    insn(0xe78948);
    byte(0xb9);
    bytes(size, 4);
    insn(0xa4f3);
    depth = depth + words;
}

void pop_argument(long slot) {
    long reg = arg_reg(slot);
    if (reg >= 8) byte(0x41);
    pop(0x58 + (reg & 7));
}

/* Staged arguments do not need a copy in RAX. */
void stage_scalar(void) {
    if (optimize && constant_end == pc && constant_value >= -128 && constant_value <= 127) {
        pc = constant_start;
        byte(0x6a);
        byte(constant_value);
    } else if (optimize && constant_end == pc && constant_value == (int)constant_value) {
        pc = constant_start;
        byte(0x68);
        bytes(constant_value, 4);
    } else if (direct_load == 8) {
        pc = address_start;
        frame_operand(0xff, 1, address_offset);
    } else byte(0x50);
    depth = depth + 1;
}

void call_signature(long symbol, long system_call, long signature) {
    long indirect = !symbol && !system_call;
    if (indirect) push();
    long expected = signature_arity[signature];
    long variadic = signature_variadic[signature];
    struct Argument args[MAX_ARGS];
    long argc = 0;
    long staged = 0;
    long has_aggregate = 0;
    long register_last = 0;
    if (token != ')') {
        do {
            if (argc == MAX_ARGS) fail("too many arguments");
            expression(1);
            long t = result;
            if (system_call) {
                convert_value(TY_LONG, 1);
                t = TY_LONG;
            } else if (argc < expected) {
                t = signature_args[signature_base[signature] + argc];
                if (aggregate(t)) {
                    if (!compatible_type(plain(result), t)) fail("incompatible aggregate argument");
                    rvalue();
                } else convert(t);
            } else {
                rvalue();
                t = result;
                if (!width(t)) fail("invalid variadic argument");
                if (t == TY_FLOAT) {
                    convert(TY_DOUBLE);
                    t = TY_DOUBLE;
                }
                if (!aggregate(t) && !bitint(t) && width(t) < 4) {
                    convert(TY_INT);
                    t = TY_INT;
                }
            }
            long words = 1;
            long cls = fp_class(t);
            if (aggregate(t) || t == TY_EXT || complex_type(t) || decimal_type(t)) {
                has_aggregate = 1;
                words = arg_words(t);
                stage_object(width(t), words);
            } else if (optimize && symbol && argc < 4 && token == ')' &&
                       !cls && !has_aggregate && !aggregate(signature_result[signature]) &&
                       (value_modrm || (constant_end == pc && !constant_value))) {
                /* No later argument can clobber this register. Earlier
                 * arguments are still in their existing stack slots. */
                long reg = arg_reg(argc);
                if (value_modrm) code[value_modrm] |= reg * 8;
                else {
                    erase_code(constant_start);
                    insn(0xc031 + reg * 0x900);
                }
                words = 0;
                register_last = 1;
            } else stage_scalar();
            args[argc].fp = cls;
            if (cls) has_aggregate = 1;
            args[argc].align = alignment(t);
            args[argc].words = words;
            args[argc].bytes = (int)width(t);
            staged = staged + words;
            args[argc].staged = staged;
            argc = argc + 1;
        } while (accept(','));
    }
    expect(')');
    if (system_call) {
        if (argc != 4) fail("syscall requires a number and three arguments");
        pop(0x5a);
        pop(0x5e);
        pop(0x5f);
        pop(0x58);
        insn(0x050f);
        result = TY_LONG;
        return;
    }
    if (argc < expected || (argc != expected && !variadic))
        fail("wrong number of arguments");

    long t = signature_result[signature];
    long hidden = aggregate(t) && (width(t) > 16 || fp_class(t) == 7);
    long out = 0;
    long temporary = 0;
    if (aggregate(t) && fp_class(t) != 2) {
        temporary = reserve_frame(TY_LONG, arg_words(t));
        if (alignment(t) > 8) {
            frame = (frame + 15) & -16;
            temporary = -frame;
        }
    }
    xmm_count = 0;
    if (!has_aggregate && argc <= 6 && !hidden && !indirect) {
        long i = argc - register_last;
        while (i) {
            i = i - 1;
            pop_argument(i);
        }
        staged = 0;
        out = depth & 1;
        change_stack(out * 8);
    } else {
        long stack = place_arguments(args, argc, hidden, 0);
        out = stack + ((depth + stack) & 1);
        change_stack(out * 8);

        long i = 0;
        while (i < argc) {
            long from = (out + staged - args[i].staged) * 8;
            if (args[i].reg < 0) {
                abi_mem(0x8d, 6, 8, 1, from);
                abi_mem(0x8d, 7, 8, 1, args[i].stack * 8);
                byte(0xb9);
                bytes(args[i].words, 4);
                insn(0xa548f3);
            }
            i = i + 1;
        }
        i = 0;
        while (i < argc) {
            long from = (out + staged - args[i].staged) * 8;
            long slot = args[i].reg;
            if (slot >= 6 && args[i].fp == 12) {
                xmm128_mem(slot - 6, 1, from);
            } else if (slot >= 0 && args[i].fp >= 8) {
                long j = 0;
                while (j < args[i].words - (args[i].fp >= 16)) {
                    long r = j ? args[i].reg2 : slot;
                    if (r >= 6) xmm_mem(r - 6, TY_DOUBLE, 1, from + j * 8);
                    else abi_mem(0x8b, arg_reg(r), 8, 1, from + j * 8);
                    j = j + 1;
                }
            } else if (slot >= 6) {
                if (args[i].fp == 6 && args[i].bytes == 16) xmm128_mem(slot - 6, 1, from);
                else xmm_mem(slot - 6, TY_DOUBLE, 1, from);
                if (args[i].fp == 4) xmm_mem(slot - 5, TY_DOUBLE, 1, from + 8);
            } else if (slot >= 0) {
                abi_mem(0x8b, arg_reg(slot), 8, 1, from);
                if (args[i].words == 2) abi_mem(0x8b, arg_reg(slot + 1), 8, 1, from + 8);
            }
            i = i + 1;
        }
        if (hidden) abi_mem(0x8d, 7, 8, 0, temporary);
    }

    if (variadic) immediate(xmm_count);
    if (indirect) {
        abi_mem(0x8b, 11, 8, 1, (out + staged) * 8);
        insn(0xd3ff41);
    } else relocation(4, symbol, jump(0xe8));
    change_stack(-(out + staged + indirect) * 8);
    depth = depth - staged - indirect;
    result = t;
    if (complex_type(t)) {
        if (t == TY_CFLOAT) {
            long tmp = reserve_frame(t, 0);
            fp_bits(TY_DOUBLE, 1, 0xc0);
            store_at(8, 1, tmp);
            local_address(tmp);
        } else if (t == TY_CDOUBLE) {
            long tmp = reserve_frame(t, 0);
            fp_bits(TY_DOUBLE, 1, 0xc0);
            store_at(8, 1, tmp);
            fp_bits(TY_DOUBLE, 1, 0xc8);
            store_at(8, 1, tmp + 8);
            local_address(tmp);
        } else {
            long tmp = reserve_frame(t, 0);
            x87_fstp_frame(tmp);
            x87_fstp_frame(tmp + 16);
            local_address(tmp);
        }
    } else if (decimal_type(t)) {
        long tmp = reserve_frame(t, 0);
        if (t == TY_DEC32) xmm_mem(0, TY_FLOAT, 0, tmp);
        else if (t == TY_DEC64) xmm_mem(0, TY_DOUBLE, 0, tmp);
        else xmm128_mem(0, 0, tmp);
        local_address(tmp);
    } else if (fp_class(t) == 2) ext_spill();
    else if (aggregate(t)) {
        if (!hidden && fp_class(t) == 12) xmm128_mem(0, 0, temporary);
        else if (!hidden) {
            long cls = fp_class(t);
            long gp = 0;
            long fp = 0;
            long j = 0;
            while (j < arg_words(t) - (cls >= 16)) {
                if (cls >= 8 && ((cls - 8) & (1 << j))) {
                    xmm_mem(fp, width(t) - j * 8 <= 4 ? TY_FLOAT : TY_DOUBLE, 0, temporary + j * 8);
                    fp = fp + 1;
                } else {
                    abi_mem(0x89, gp ? 2 : 0, 8, 0, temporary + j * 8);
                    gp = gp + 1;
                }
                j = j + 1;
            }
        }
        local_address(temporary);
    } else if (floating(t)) fp_bits(t, 1, 0xc0);
    else normalize_type(result);
}

void call(long symbol, long system_call, long signature) {
    if (system_call) signature = 0;
    else signature = signature - TY_FUNCTION;
    call_signature(symbol, system_call, signature);
}

void call_indirect(long signature) {
    call_signature(0, 0, signature);
}

long va_save;
long va_stack;
long va_gp;
long va_fp;

void save_parameters(long g) {
    struct Argument args[MAX_ARGS];
    long argc = signature_arity[g_signature[g] - TY_FUNCTION];
    long i = 0;
    while (i < argc) {
        long t = plain(l_type[i + 1]);
        args[i].fp = fp_class(t);
        args[i].align = alignment(plain(l_type[i + 1]));
        args[i].words = arg_words(plain(l_type[i + 1]));
        args[i].bytes = (int)width(t);
        i = i + 1;
    }
    long hidden = aggregate(return_type) && (width(return_type) > 16 || fp_class(return_type) == 7);
    long stack = place_arguments(args, argc, hidden, &va_gp);
    va_save = 0;
    if (signature_variadic[g_signature[g] - TY_FUNCTION]) {
        va_save = reserve_frame(TY_LONG, 22);
        va_fp = 48 + xmm_count * 16;
        i = xmm_count;
        while (i < 8) {
            xmm128_mem(i, 0, va_save + 48 + i * 16);
            i = i + 1;
        }
        va_stack = 16 + stack * 8;
        i = va_gp / 8;
        while (i < 6) {
            abi_mem(0x89, arg_reg(i), 8, 0, va_save + i * 8);
            i = i + 1;
        }
    }
    i = 0;
    while (i < argc) {
        long slot = args[i].reg;
        long t = plain(l_type[i + 1]);
        long offset = l_offset[i + 1];
        if (slot >= 6 && args[i].fp == 12) {
            xmm128_mem(slot - 6, 0, offset);
        } else if (slot >= 0 && args[i].fp >= 8) {
            long j = 0;
            while (j < args[i].words - (args[i].fp >= 16)) {
                long r = j ? args[i].reg2 : slot;
                if (r >= 6) xmm_mem(r - 6, width(t) - j * 8 <= 4 ? TY_FLOAT : TY_DOUBLE, 0, offset + j * 8);
                else abi_mem(0x89, arg_reg(r), 8, 0, offset + j * 8);
                j = j + 1;
            }
        } else if (slot >= 6) {
            long cls = args[i].fp;
            if (cls == 4) {
                xmm_mem(slot - 6, TY_DOUBLE, 0, offset);
                xmm_mem(slot - 5, TY_DOUBLE, 0, offset + 8);
            } else if (cls == 3) xmm_mem(slot - 6, TY_DOUBLE, 0, offset);
            else if (cls == 6) {
                if (t == TY_DEC32) xmm_mem(slot - 6, TY_FLOAT, 0, offset);
                else if (t == TY_DEC64) xmm_mem(slot - 6, TY_DOUBLE, 0, offset);
                else xmm128_mem(slot - 6, 0, offset);
            }
            else xmm_mem(slot - 6, t, 0, offset);
        }
        else if (slot >= 0) {
            long size = width(t);
            if (aggregate(t)) size = 8;
            long opcode = 0x89;
            if (size == 1) opcode = 0x88;
            abi_mem(opcode, arg_reg(slot), size, 0, offset);
            if (args[i].words == 2) abi_mem(0x89, arg_reg(slot + 1), 8, 0, offset + 8);
        }
        i = i + 1;
    }
    i = 0;
    while (i < argc) {
        if (args[i].reg < 0) {
            long from = 16 + args[i].stack * 8;
            long t = plain(l_type[i + 1]);
            long offset = l_offset[i + 1];
            if (aggregate(t) || t == TY_EXT || complex_type(t) || decimal_type(t)) {
                abi_mem(0x8d, 6, 8, 0, from);
                abi_mem(0x8d, 7, 8, 0, offset);
                byte(0xb9);
                bytes(width(t), 4);
                insn(0xa4f3);
            } else {
                abi_mem(0x8b, 0, 8, 0, from);
                long opcode = 0x89;
                if (width(t) == 1) opcode = 0x88;
                abi_mem(opcode, 0, width(t), 0, offset);
            }
        }
        i = i + 1;
    }
}

void finish_return(void) {
    if (!compatible_type(plain(result), return_type)) fail("incompatible aggregate return");
    rvalue();
    long size = width(return_type);
    if (fp_class(return_type) == 2) ext_load(TY_EXT, 0);
    else if (fp_class(return_type) == 12) {
        abi_mem(0x8d, 1, 8, 0, return_slot);
        copy_object(size);
        byte(15);
        abi_mem(0x10, 0, 4, 0, return_slot);
    } else if (fp_class(return_type) >= 8) {
        abi_mem(0x8d, 1, 8, 0, return_slot);
        copy_object(size);
        long cls = fp_class(return_type) - 8;
        long gp = 0;
        long fp = 0;
        long j = 0;
        while (j < arg_words(return_type) - (cls >= 8)) {
            if (cls & (1 << j)) {
                byte(fp_prefix(size - j * 8 <= 4 ? TY_FLOAT : TY_DOUBLE));
                byte(15);
                abi_mem(0x10, fp, 4, 0, return_slot + j * 8);
                fp = fp + 1;
            } else {
                abi_mem(0x8b, gp ? 2 : 0, 8, 0, return_slot + j * 8);
                gp = gp + 1;
            }
            j = j + 1;
        }
    } else if (size > 16 || fp_class(return_type) == 7) {
        abi_mem(0x8b, 1, 8, 0, return_slot);
        copy_object(size);
    } else if (direct_return_size(size)) {
        if (size == 16) insn(0x08508b48);
        if (size == 16) load(8, 1);
        else load(size, 1);
    } else {
        abi_mem(0x8d, 1, 8, 0, return_slot);
        copy_object(size);
        abi_mem(0x8b, 0, 8, 0, return_slot);
        if (size > 8) abi_mem(0x8b, 2, 8, 0, return_slot + 8);
    }
}

void va_operand(void) {
    expression(1);
    rvalue();
    if (result != TY_VA_STATE + TY_POINTER) fail("expected va_list");
}

/* Check both register banks before consuming either one. */
void va_mixed(long t) {
    long mask = fp_class(t) - 8;
    long nf = (mask & 1) + ((mask >> 1) & 1);
    long registers = arg_words(t) - (fp_class(t) >= 16);
    long ng = registers - nf;
    long tmp = reserve_frame(TY_LONG, arg_words(t));
    insn(0xc18948);
    long gp_overflow = 0;
    if (ng) {
        insn(0x018b);
        byte(0x3d);
        bytes(48 - ng * 8, 4);
        gp_overflow = jump(0x870f);
    }
    long fp_overflow = 0;
    if (nf) {
        insn(0x04418b);
        byte(0x3d);
        bytes(176 - nf * 16, 4);
        fp_overflow = jump(0x870f);
    }
    long j = 0;
    while (j < registers) {
        long sse = mask & (1 << j);
        if (sse) insn(0x04418b);
        else insn(0x018b);
        insn(0x10410348);
        insn(0x108b48);
        abi_mem(0x89, 2, 8, 0, tmp + j * 8);
        if (sse) insn(0x10044183);
        else insn(0x080183);
        j = j + 1;
    }
    local_address(tmp);
    long done = jump(0xe9);
    if (gp_overflow) patch(gp_overflow, pc);
    if (fp_overflow) patch(fp_overflow, pc);
    insn(0x08418b48);
    if (alignment(t) > 8) {
        insn(0x0fc08348);
        insn(0xf0e08348);
        insn(0x08418948);
    }
    insn(0x08418148);
    bytes(arg_words(t) * 8, 4);
    copy_rax_to_frame(width(t), tmp);
    patch(done, pc);
}

/* SysV va_list: gp_offset, fp_offset, overflow_arg_area, reg_save_area. */
void va_builtin(long op) {
    expect('(');
    va_operand();
    long t = TY_VOID;
    if (!op) {
        if (!active_function || !va_save) fail("va_start requires a variadic function");
        insn(0xc18948);
        insn(0x01c7);
        bytes(va_gp, 4);
        insn(0x0441c7);
        bytes(va_fp, 4);
        local_address(va_stack);
        insn(0x08418948);
        local_address(va_save);
        insn(0x10418948);
        if (accept(',')) {
            long mark[16];
            mark_output(mark);
            expression(1);
            discard_output(mark);
        }
    } else if (op != 3) {
        expect(',');
        if (op == 2) {
            push();
            va_operand();
            pop(0x59);
            copy_object(24);
        } else {
            t = plain(type());
            if (!width(t) || t == TY_VA) fail("invalid va_arg type");
            long size = arg_words(t) * 8;
            long done = 0;
            if (aggregate(t) && fp_class(t) >= 8 && fp_class(t) != 12) {
                va_mixed(t);
            } else if (decimal_type(t) || (aggregate(t) && fp_class(t) == 12)) {
                insn(0xc18948);
                long tmp = reserve_frame(t, 0);
                insn(0x04418b);
                byte(0x3d);
                bytes(160, 4);
                long overflow = jump(0x870f);
                insn(0x10044183);
                insn(0x10410348);
                copy_rax_to_frame(width(t), tmp);
                long done_dec = jump(0xe9);
                patch(overflow, pc);
                insn(0x08418b48);
                if (alignment(t) > 8) {
                    insn(0x0fc08348);
                    insn(0xf0e08348);
                    insn(0x08418948);
                }
                insn(0x08418148);
                bytes(size, 4);
                copy_rax_to_frame(width(t), tmp);
                patch(done_dec, pc);
            } else if (complex_type(t)) {
                long cls = fp_class(t);
                insn(0xc18948);
                long tmp = reserve_frame(t, 0);
                long ptr = reserve_frame(TY_LONG, 0);
                if (cls == 3 || cls == 4) {
                    long maxoffset = cls == 4 ? 144 : 160;
                    insn(0x04418b);
                    byte(0x3d);
                    bytes(maxoffset, 4);
                    long overflow = jump(0x870f);
                    if (cls == 3) insn(0x10044183);
                    else {
                        insn(0x044181);
                        bytes(32, 4);
                    }
                    insn(0x10410348);
                    store_at(8, 1, ptr);
                    frame_operand(0x8b48, 2, ptr);
                    copy_rax_to_frame(8, tmp);
                    if (cls == 4) {
                        frame_operand(0x8b48, 2, ptr);
                        insn(0x0548);
                        bytes(16, 4);
                        copy_rax_to_frame(8, tmp + 8);
                    }
                    local_address(tmp);
                    done = jump(0xe9);
                    patch(overflow, pc);
                }
                insn(0x08418b48);
                if (alignment(t) > 8) {
                    insn(0x0fc08348);
                    insn(0xf0e08348);
                    insn(0x08418948);
                }
                insn(0x08418148);
                bytes(size, 4);
                copy_rax_to_frame(width(t), tmp);
                if (done) patch(done, pc);
            } else {
                insn(0xc18948);
                if (size <= 16 && fp_class(t) != 2 && fp_class(t) != 7) {
                    if (floating(t)) {
                        insn(0x04418b);
                        byte(0x3d);
                        bytes(160, 4);
                    } else {
                        insn(0x018b);
                        insn(0xf883);
                        byte(48 - size);
                    }
                    long overflow = jump(0x870f);
                    if (floating(t)) insn(0x10044183);
                    else {
                        insn(0x0183);
                        byte(size);
                    }
                    insn(0x10410348);
                    done = jump(0xe9);
                    patch(overflow, pc);
                }
                insn(0x08418b48);
                if (alignment(t) > 8) {
                    insn(0x0fc08348);
                    insn(0xf0e08348);
                    insn(0x08418948);
                }
                insn(0x08418148);
                bytes(size, 4);
                if (done) patch(done, pc);
                if (!aggregate(t)) load_type(t);
            }
        }
    }
    expect(')');
    result = t;
    lvalue = 0;
}
