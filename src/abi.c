#include "atom.h"

/* Slots 0..5 are integer registers, 6..13 are XMM0..XMM7.
 * fp class 1 uses XMM registers, class 2 is stack-only x87. */
#define CL_NO 0
#define CL_INTEGER 1
#define CL_SSE 2
#define CL_X87 3
#define CL_X87UP 4
#define CL_COMPLEX_X87 5
#define CL_MEMORY 6

struct Argument {
    int words, staged, reg, stack, align, fp, bytes;
    int agg, memclass, ncls;
    int cls[2], gp[2], xm[2];
};

/* Classes: 0 integer, 1 SSE, 2 x87, 3 SSE complex float,
 * 4 two-register SSE complex double, 5 memory/return-ST complex long double,
 * 6 decimal floating in one XMM register. */
long fp_class(long t) {
    t = plain(t);
    if (decimal_type(t)) return 6;
    if (complex_type(t)) {
        if (t == TY_CFLOAT) return 3;
        if (t == TY_CDOUBLE) return 4;
        return 5;
    }
    if (floating(t)) return t == TY_EXT ? 2 : 1;
    while (aggregate(t) && width(t) == 16) {
        long m = aggregate_first[t - TY_AGGREGATE];
        if (!m || member_next[m]) return 0;
        t = plain(element_type(member_type[m]));
        if (t == TY_EXT) return 2;
    }
    return 0;
}

int merge_class(int a, int b) {
    if (a == CL_NO) return b;
    if (b == CL_NO) return a;
    if (a == b) return a;
    if (a == CL_MEMORY || b == CL_MEMORY) return CL_MEMORY;
    if (a == CL_INTEGER || b == CL_INTEGER) return CL_INTEGER;
    if (a == CL_SSE && b == CL_SSE) return CL_SSE;
    return CL_MEMORY;
}

void mark_class(int *out, long start, long length, int cls) {
    if (length <= 0) return;
    long first = start / 8;
    long last = (start + length - 1) / 8;
    long e = first;
    while (e <= last) {
        if (e >= 2) {
            out[0] = CL_MEMORY;
            return;
        }
        out[e] = merge_class(out[e], cls);
        e = e + 1;
    }
}

void classify_type(long t, long offset, int *out) {
    t = plain(t);
    if (offset >= 16) return;
    if (array_type(t)) {
        long n = bound[t - TY_ARRAY];
        if (n <= 0) return;
        long el = element[t - TY_ARRAY];
        long es = width(el);
        if (!es) return;
        long i = 0;
        while (i < n) {
            classify_type(el, offset + i * es, out);
            i = i + 1;
        }
        return;
    }
    if (aggregate(t)) {
        long m = aggregate_first[t - TY_AGGREGATE];
        while (m) {
            long mt = member_type[m];
            if (member_bits[m]) {
                long sz = width(mt);
                if (!sz) sz = 1;
                mark_class(out, offset + member_offset[m], sz, CL_INTEGER);
            } else if (member_array[m] > 0) {
                long count = member_array[m];
                long es = width(mt);
                long i = 0;
                while (i < count) {
                    classify_type(mt, offset + member_offset[m] + i * es, out);
                    i = i + 1;
                }
            } else if (member_array[m] == 0) {
                classify_type(mt, offset + member_offset[m], out);
            }
            m = member_next[m];
        }
        return;
    }
    if (t == TY_EXT) {
        long first = offset / 8;
        if ((offset & 15) || first + 1 >= 2) {
            out[0] = CL_MEMORY;
            return;
        }
        out[first] = merge_class(out[first], CL_X87);
        out[first + 1] = merge_class(out[first + 1], CL_X87UP);
        return;
    }
    if (complex_type(t)) {
        if (t == TY_CEXT) {
            out[0] = CL_MEMORY;
            return;
        }
        mark_class(out, offset, width(t), CL_SSE);
        return;
    }
    if (decimal_type(t) || floating(t)) {
        mark_class(out, offset, width(t), CL_SSE);
        return;
    }
    if (t < TY_POINTER || t == TY_NULL) {
        mark_class(out, offset, width(t), CL_INTEGER);
        return;
    }
    mark_class(out, offset, 8, CL_INTEGER);
}

long classify_aggregate(long t, int *out) {
    out[0] = CL_NO;
    out[1] = CL_NO;
    if (!aggregate(t)) return 1;
    if (!width(t) || width(t) > 16) return 1;
    classify_type(t, 0, out);
    long i = 0;
    while (i < 2) {
        if (out[i] == CL_X87 || out[i] == CL_X87UP ||
            out[i] == CL_COMPLEX_X87 || out[i] == CL_MEMORY)
            return 1;
        i = i + 1;
    }
    return 0;
}

long aggregate_hidden_return(long t) {
    if (!aggregate(t)) return 0;
    if (fp_class(t) == 2) return 0;
    int cls[2];
    return classify_aggregate(t, cls);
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

void xmm_load_frame(long reg, long t, long offset) {
    byte(fp_prefix(t));
    byte(15);
    abi_mem(0x10, reg, 4, 0, offset);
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
        bytes(0x8348, 2);
        byte(opcode);
        byte(amount);
    } else {
        bytes(0x8148, 2);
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
        if (args[i].agg) {
            long placed = 0;
            if (!args[i].memclass) {
                long need_gp = 0;
                long need_sse = 0;
                long e = 0;
                while (e < args[i].ncls) {
                    if (args[i].cls[e] == CL_INTEGER) need_gp = need_gp + 1;
                    else if (args[i].cls[e] == CL_SSE) need_sse = need_sse + 1;
                    e = e + 1;
                }
                if (reg + need_gp <= 6 && xmm_count + need_sse <= 8) {
                    e = 0;
                    while (e < args[i].ncls) {
                        if (args[i].cls[e] == CL_INTEGER) {
                            args[i].gp[e] = reg;
                            reg = reg + 1;
                        } else if (args[i].cls[e] == CL_SSE) {
                            args[i].xm[e] = xmm_count;
                            xmm_count = xmm_count + 1;
                        }
                        e = e + 1;
                    }
                    args[i].reg = 100;
                    placed = 1;
                }
            }
            if (!placed) {
                args[i].reg = -1;
                if (args[i].align > 8) stack = (stack + 1) & -2;
                args[i].stack = stack;
                stack = stack + words;
            }
            i = i + 1;
            continue;
        }
        if ((args[i].fp == 1 || args[i].fp == 3 || args[i].fp == 6) && xmm_count < 8) {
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
        if (size == 16) bytes(0x0870ff, 3);
        bytes(0x30ff, 2);
        depth = depth + words;
        return;
    }
    if (optimize && (size == 1 || size == 2 || size == 4)) {
        load(size, 1);
        push();
        return;
    }
    change_stack(words * 8);
    bytes(0xc68948, 3);
    bytes(0xe78948, 3);
    byte(0xb9);
    bytes(size, 4);
    bytes(0xa4f3, 2);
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
    } else if (frame_load) {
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
    if (token != ')') {
        do {
            if (argc == MAX_ARGS) fail("too many arguments");
            expression(1);
            long t = result;
            if (system_call) {
                convert_value(TY_LONG, 1);
                t = TY_LONG;
            } else if (argc < expected) {
                t = signature_args[signature * MAX_ARGS + argc];
                if (aggregate(t)) {
                    if (!compatible_type(plain(result), plain(t)))
                        fail("incompatible aggregate argument");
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
            if (aggregate(t) || t == TY_EXT || complex_type(t) || decimal_type(t)) {
                has_aggregate = 1;
                words = arg_words(t);
                stage_object(width(t), words);
            } else stage_scalar();
            args[argc].agg = 0;
            args[argc].memclass = 0;
            args[argc].ncls = 0;
            args[argc].gp[0] = args[argc].gp[1] = -1;
            args[argc].xm[0] = args[argc].xm[1] = -1;
            args[argc].cls[0] = args[argc].cls[1] = CL_NO;
            long cls = fp_class(t);
            if (aggregate(t) && cls != 2) {
                int ac[2];
                args[argc].agg = 1;
                args[argc].fp = 0;
                args[argc].memclass = (int)classify_aggregate(t, ac);
                args[argc].ncls = width(t) <= 8 ? 1 : 2;
                args[argc].cls[0] = ac[0];
                args[argc].cls[1] = ac[1];
                has_aggregate = 1;
            } else {
                args[argc].fp = cls;
                if (args[argc].fp) has_aggregate = 1;
            }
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
        bytes(0x050f, 2);
        result = TY_LONG;
        return;
    }
    if (argc < expected || (argc != expected && !variadic))
        fail("wrong number of arguments");

    long t = signature_result[signature];
    long hidden = aggregate_hidden_return(t);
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
        long i = argc;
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
                bytes(0xa548f3, 3);
            }
            i = i + 1;
        }
        i = 0;
        while (i < argc) {
            long from = (out + staged - args[i].staged) * 8;
            if (args[i].agg) {
                if (args[i].reg >= 0) {
                    long e = 0;
                    while (e < args[i].ncls) {
                        if (args[i].gp[e] >= 0) {
                            abi_mem(0x8b, arg_reg(args[i].gp[e]), 8, 1, from + e * 8);
                        } else if (args[i].xm[e] >= 0) {
                            xmm_mem(args[i].xm[e], TY_DOUBLE, 1, from + e * 8);
                        }
                        e = e + 1;
                    }
                }
                i = i + 1;
                continue;
            }
            long slot = args[i].reg;
            if (slot >= 6) {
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
        bytes(0xd3ff41, 3);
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
        if (!hidden) {
            int cls[2];
            classify_aggregate(t, cls);
            long ncls = width(t) <= 8 ? 1 : 2;
            long gp_ret = 0;
            long sse_ret = 0;
            long e = 0;
            while (e < ncls) {
                if (cls[e] == CL_INTEGER) {
                    abi_mem(0x89, gp_ret ? 2 : 0, 8, 0, temporary + e * 8);
                    gp_ret = gp_ret + 1;
                } else if (cls[e] == CL_SSE) {
                    xmm_mem(sse_ret, TY_DOUBLE, 0, temporary + e * 8);
                    sse_ret = sse_ret + 1;
                }
                e = e + 1;
            }
        }
        local_address(temporary);
    } else if (floating(t)) fp_bits(t, 1, 0xc0);
    else normalize_type(result);
}

void call(long symbol, long system_call) {
    long signature = 0;
    if (!system_call) signature = g_signature[symbol] - TY_FUNCTION;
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
        args[i].agg = 0;
        args[i].memclass = 0;
        args[i].ncls = 0;
        args[i].gp[0] = args[i].gp[1] = -1;
        args[i].xm[0] = args[i].xm[1] = -1;
        args[i].cls[0] = args[i].cls[1] = CL_NO;
        long cls = fp_class(t);
        if (aggregate(t) && cls != 2) {
            int ac[2];
            args[i].agg = 1;
            args[i].fp = 0;
            args[i].memclass = (int)classify_aggregate(t, ac);
            args[i].ncls = width(t) <= 8 ? 1 : 2;
            args[i].cls[0] = ac[0];
            args[i].cls[1] = ac[1];
        } else {
            args[i].fp = cls;
        }
        args[i].align = alignment(plain(l_type[i + 1]));
        args[i].words = arg_words(plain(l_type[i + 1]));
        args[i].bytes = (int)width(t);
        i = i + 1;
    }
    long hidden = aggregate_hidden_return(return_type);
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
        if (args[i].agg) {
            if (slot >= 0) {
                long e = 0;
                while (e < args[i].ncls) {
                    if (args[i].gp[e] >= 0)
                        abi_mem(0x89, arg_reg(args[i].gp[e]), 8, 0, offset + e * 8);
                    else if (args[i].xm[e] >= 0)
                        xmm_mem(args[i].xm[e], TY_DOUBLE, 0, offset + e * 8);
                    e = e + 1;
                }
            }
            i = i + 1;
            continue;
        }
        if (slot >= 6) {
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
                bytes(0xa4f3, 2);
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
    if (!compatible_type(plain(result), plain(return_type))) fail("incompatible aggregate return");
    rvalue();
    long size = width(return_type);
    if (fp_class(return_type) == 2) ext_load(TY_EXT, 0);
    else if (aggregate_hidden_return(return_type)) {
        abi_mem(0x8b, 1, 8, 0, return_slot);
        copy_object(size);
    } else {
        abi_mem(0x8d, 1, 8, 0, return_slot);
        copy_object(size);
        int cls[2];
        classify_aggregate(return_type, cls);
        long ncls = size <= 8 ? 1 : 2;
        long gp = 0;
        long sse = 0;
        long e = 0;
        while (e < ncls) {
            if (cls[e] == CL_INTEGER) {
                abi_mem(0x8b, gp ? 2 : 0, 8, 0, return_slot + e * 8);
                gp = gp + 1;
            } else if (cls[e] == CL_SSE) {
                xmm_load_frame(sse, TY_DOUBLE, return_slot + e * 8);
                sse = sse + 1;
            }
            e = e + 1;
        }
    }
}

void va_operand(void) {
    expression(1);
    rvalue();
    if (result != TY_VA + TY_POINTER) fail("expected va_list");
}

/* SysV va_list: gp_offset, fp_offset, overflow_arg_area, reg_save_area. */
void va_builtin(long op) {
    expect('(');
    va_operand();
    long t = TY_VOID;
    if (!op) {
        if (!active_function || !va_save) fail("va_start requires a variadic function");
        bytes(0xc18948, 3);
        bytes(0x01c7, 2);
        bytes(va_gp, 4);
        bytes(0x0441c7, 3);
        bytes(va_fp, 4);
        local_address(va_stack);
        bytes(0x08418948, 4);
        local_address(va_save);
        bytes(0x10418948, 4);
    } else {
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
            if (decimal_type(t)) {
                bytes(0xc18948, 3);
                long tmp = reserve_frame(t, 0);
                bytes(0x04418b, 3);
                byte(0x3d);
                bytes(160, 4);
                long overflow = jump(0x870f);
                bytes(0x10044183, 4);
                bytes(0x10410348, 4);
                copy_rax_to_frame(width(t), tmp);
                long done_dec = jump(0xe9);
                patch(overflow, pc);
                bytes(0x08418b48, 4);
                if (alignment(t) > 8) {
                    bytes(0x0fc08348, 4);
                    bytes(0xf0e08348, 4);
                    bytes(0x08418948, 4);
                }
                bytes(0x08418148, 4);
                bytes(size, 4);
                copy_rax_to_frame(width(t), tmp);
                patch(done_dec, pc);
            } else if (complex_type(t)) {
                long cls = fp_class(t);
                bytes(0xc18948, 3);
                long tmp = reserve_frame(t, 0);
                long ptr = reserve_frame(TY_LONG, 0);
                if (cls == 3 || cls == 4) {
                    long maxoffset = cls == 4 ? 144 : 160;
                    bytes(0x04418b, 3);
                    byte(0x3d);
                    bytes(maxoffset, 4);
                    long overflow = jump(0x870f);
                    if (cls == 3) bytes(0x10044183, 4);
                    else {
                        bytes(0x044181, 3);
                        bytes(32, 4);
                    }
                    bytes(0x10410348, 4);
                    store_at(8, 1, ptr);
                    frame_operand(0x8b48, 2, ptr);
                    copy_rax_to_frame(8, tmp);
                    if (cls == 4) {
                        frame_operand(0x8b48, 2, ptr);
                        bytes(0x0548, 2);
                        bytes(16, 4);
                        copy_rax_to_frame(8, tmp + 8);
                    }
                    local_address(tmp);
                    done = jump(0xe9);
                    patch(overflow, pc);
                }
                bytes(0x08418b48, 4);
                if (alignment(t) > 8) {
                    bytes(0x0fc08348, 4);
                    bytes(0xf0e08348, 4);
                    bytes(0x08418948, 4);
                }
                bytes(0x08418148, 4);
                bytes(size, 4);
                copy_rax_to_frame(width(t), tmp);
                if (done) patch(done, pc);
            } else if (aggregate(t)) {
                bytes(0xc18948, 3);
                int cls[2];
                long mem = classify_aggregate(t, cls);
                if (fp_class(t) == 2) mem = 1;
                long words = arg_words(t);
                long tmp = reserve_frame(TY_LONG, words);
                if (alignment(t) > 8) {
                    frame = (frame + 15) & -16;
                    tmp = -frame;
                }
                long reg_done = 0;
                long ov_gp = 0;
                long ov_sse = 0;
                if (!mem) {
                    long need_gp = 0;
                    long need_sse = 0;
                    long ncls = width(t) <= 8 ? 1 : 2;
                    long e = 0;
                    while (e < ncls) {
                        if (cls[e] == CL_INTEGER) need_gp = need_gp + 1;
                        else if (cls[e] == CL_SSE) need_sse = need_sse + 1;
                        e = e + 1;
                    }
                    if (need_gp) {
                        bytes(0x018b, 2);
                        bytes(0xf883, 2);
                        byte(48 - need_gp * 8);
                        ov_gp = jump(0x870f);
                    }
                    if (need_sse) {
                        bytes(0x04418b, 3);
                        byte(0x3d);
                        bytes(176 - need_sse * 16, 4);
                        ov_sse = jump(0x870f);
                    }
                    /* Both checks must jump to the overflow path. */
                    long gpslot = 0;
                    long fpslot = 0;
                    long rssslot = reserve_frame(TY_LONG, 0);
                    if (need_gp) {
                        gpslot = reserve_frame(TY_LONG, 0);
                        bytes(0x018b, 2);
                        store_at(8, 1, gpslot);
                        bytes(0x0183, 2);
                        byte(need_gp * 8);
                    }
                    if (need_sse) {
                        fpslot = reserve_frame(TY_LONG, 0);
                        bytes(0x04418b, 3);
                        store_at(8, 1, fpslot);
                        bytes(0x044183, 3);
                        byte(need_sse * 16);
                    }
                    bytes(0x10418b48, 4);
                    store_at(8, 1, rssslot);
                    long e_gp = 0;
                    long e_sse = 0;
                    e = 0;
                    while (e < ncls) {
                        if (cls[e] == CL_INTEGER) {
                            frame_operand(0x8b48, 2, rssslot);
                            mov_rcx_rax();
                            frame_operand(0x8b48, 2, gpslot);
                            if (e_gp) {
                                bytes(0x0548, 2);
                                bytes(e_gp * 8, 4);
                            }
                            bytes(0xc80148, 3);
                            copy_rax_to_frame(8, tmp + e * 8);
                            e_gp = e_gp + 1;
                        } else if (cls[e] == CL_SSE) {
                            frame_operand(0x8b48, 2, rssslot);
                            mov_rcx_rax();
                            frame_operand(0x8b48, 2, fpslot);
                            if (e_sse) {
                                bytes(0x0548, 2);
                                bytes(e_sse * 16, 4);
                            }
                            bytes(0xc80148, 3);
                            copy_rax_to_frame(8, tmp + e * 8);
                            e_sse = e_sse + 1;
                        }
                        e = e + 1;
                    }
                    reg_done = jump(0xe9);
                }
                /* Overflow path: RCX still points at the va_list. */
                long overflow_at = pc;
                if (ov_gp) patch(ov_gp, overflow_at);
                if (ov_sse) patch(ov_sse, overflow_at);
                bytes(0x08418b48, 4);
                if (alignment(t) > 8) {
                    bytes(0x0fc08348, 4);
                    bytes(0xf0e08348, 4);
                    bytes(0x08418948, 4);
                }
                bytes(0x08418148, 4);
                bytes(words * 8, 4);
                copy_rax_to_frame(width(t), tmp);
                if (reg_done) patch(reg_done, pc);
                local_address(tmp);
            } else {
                bytes(0xc18948, 3);
                if (size <= 16 && fp_class(t) != 2) {
                    if (floating(t)) {
                        bytes(0x04418b, 3);
                        byte(0x3d);
                        bytes(160, 4);
                    } else {
                        bytes(0x018b, 2);
                        bytes(0xf883, 2);
                        byte(48 - size);
                    }
                    long overflow = jump(0x870f);
                    if (floating(t)) bytes(0x10044183, 4);
                    else {
                        bytes(0x0183, 2);
                        byte(size);
                    }
                    bytes(0x10410348, 4);
                    done = jump(0xe9);
                    patch(overflow, pc);
                }
                bytes(0x08418b48, 4);
                if (alignment(t) > 8) {
                    bytes(0x0fc08348, 4);
                    bytes(0xf0e08348, 4);
                    bytes(0x08418948, 4);
                }
                bytes(0x08418148, 4);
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
