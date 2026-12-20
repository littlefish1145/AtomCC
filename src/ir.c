#include "atom.h"

/* A streamed, typed binary IR instruction has two evaluated inputs. Its
 * left operand is saved on the machine stack until the right operand finishes.
 * Its record carries the opcode, operand types, left span, and constant facts.
 */
long dump_ir;

long comparison_op(long op) {
    return (op >= EQ && op <= GE) || op == '<' || op == '>';
}

void comparison(long op, long uns) {
    if (op == EQ) condition(0x94);
    if (op == NE) condition(0x95);
    if (op == '<') condition(0x9c - 10 * uns);
    if (op == '>') condition(0x9f - 8 * uns);
    if (op == LE) condition(0x9e - 8 * uns);
    if (op == GE) condition(0x9d - 10 * uns);
    result = TY_INT;
}

void lower_binary(long op, long lhs, long rhs) {
    if (aggregate(lhs) || aggregate(rhs)) fail("invalid aggregate operand");
    if (decimal_type(lhs) || decimal_type(rhs)) {
        decimal_binary(op, lhs, rhs);
        return;
    }
    if (complex_type(lhs) || complex_type(rhs)) {
        complex_binary(op, lhs, rhs);
        return;
    }
    if (floating(lhs) || floating(rhs)) {
        fp_binary(op, lhs, rhs);
        return;
    }
    long pointer = lhs >= TY_POINTER || rhs >= TY_POINTER;
    if ((lhs == TY_NULL || rhs == TY_NULL) && op != EQ && op != NE)
        fail("invalid operation on nullptr");
    result = integer_type(lhs, rhs);
    if (op == SHL || op == SHR) result = promote(lhs);
    long uns = unsigned_type(result) || pointer;
    if (bitint(result) && uns && op != SHL && op != SHR && lhs != rhs) {
        if (rhs != result) normalize_type(result);
        if (lhs != result) {
            insn(0x9148);
            normalize_type(result);
            insn(0x9148);
        }
    }
    long narrow = optimize && !pointer && (result == TY_INT || result == TY_UINT);
    if (result == TY_UINT && !narrow) {
        insn(0xc089);
        insn(0xc989);
    }
    if (comparison_op(op)) {
        if (!narrow) byte(0x48);
        insn(0xc139);
        comparison(op, uns);
        return;
    }
    if (pointer) {
        if (lhs >= TY_POINTER && rhs < TY_POINTER && (op == '+' || op == '-')) {
            if (!stride(lhs - TY_POINTER)) fail("arithmetic on void pointer");
            result = lhs;
            if (op == '+') {
                index_object(stride(lhs - TY_POINTER));
                return;
            }
            scale_index(0, stride(lhs - TY_POINTER));
        } else if (rhs >= TY_POINTER && lhs < TY_POINTER && op == '+') {
            if (!stride(rhs - TY_POINTER)) fail("arithmetic on void pointer");
            scale_index(1, stride(rhs - TY_POINTER));
            result = rhs;
        } else if (op == '-' && related_objects(lhs, rhs) && stride(lhs - TY_POINTER) && stride(rhs - TY_POINTER)) {
            insn(0xc12948);
            insn(0xc88948);
            long elem = stride(lhs - TY_POINTER);
            if (elem == 2 || elem == 4 || elem == 8) {
                insn(0xf8c148);
                if (elem == 8) byte(3);
                else if (elem == 4) byte(2);
                else byte(1);
            } else if (elem != 1) {
                byte(0xb9);
                bytes(elem < 0 ? 1 : elem, 4);
                if (elem < 0) scale_index(1, elem);
                insn(0x9948);
                insn(0xf9f748);
            }
            result = TY_LONG;
            return;
        } else {
            fail("invalid pointer arithmetic");
        }
    }
    unsigned long encoding = 0;
    if (op == '+') encoding = 0xc801;
    if (op == '*') encoding = 0xc1af0f;
    if (op == '&') encoding = 0xc821;
    if (op == '^') encoding = 0xc831;
    if (op == '|') encoding = 0xc809;
    if (encoding) {
        if (!narrow) byte(0x48);
        insn(encoding);
    } else if (op == '-') {
        if (!narrow) byte(0x48);
        insn(0xc129);
        if (!narrow) byte(0x48);
        insn(0xc889);
    } else if (op == '/' || op == '%' || op == SHL || op == SHR) {
        if (!narrow) byte(0x48);
        byte(0x91);
        if (op == '/' || op == '%') {
            if (uns) insn(0xd231);
            else {
                if (!narrow) byte(0x48);
                byte(0x99);
            }
            if (!narrow) byte(0x48);
            insn(uns ? 0xf1f7 : 0xf9f7);
            if (op == '%') {
                if (!narrow) byte(0x48);
                insn(0xd089);
            }
        } else {
            if (!narrow) byte(0x48);
            insn(op == SHL ? 0xe0d3 : uns ? 0xe8d3 : 0xf8d3);
        }
    }
    if (!narrow || !uns) normalize_type(result);
}

long fold_binary(long op, long a, long b, long type, long *out) {
    long uns = unsigned_type(type);
    unsigned long x = a;
    unsigned long y = b;
    unsigned long value;
    long bits = precision(type);
    long shift = op == SHL || op == SHR;
    if (shift && (b < 0 || b >= bits)) return 0;
    if (!uns && (op == '+' || op == '-' || op == '*')) {
        unsigned long magnitude_limit = (1ul << (bits - 1)) - 1;
        long high = magnitude_limit;
        long low = -high - 1;
        if (op == '+' && ((b > 0 && a > high - b) || (b < 0 && a < low - b))) return 0;
        if (op == '-' && ((b < 0 && a > high + b) || (b > 0 && a < low + b))) return 0;
        if (op == '*') {
            unsigned long ax = a < 0 ? 0ul - x : x;
            unsigned long by = b < 0 ? 0ul - y : y;
            if ((a < 0) != (b < 0)) magnitude_limit = magnitude_limit + 1;
            if (by && ax > magnitude_limit / by) return 0;
        }
    }
    if (uns && bits < 64) {
        x = narrow_bits(type, a);
        if (!shift) y = narrow_bits(type, b);
    }

    if (op == EQ) value = x == y;
    else if (op == NE) value = x != y;
    else if (op == LE) value = uns ? x <= y : a <= b;
    else if (op == GE) value = uns ? x >= y : a >= b;
    else if (op == '<') value = uns ? x < y : a < b;
    else if (op == '>') value = uns ? x > y : a > b;
    else if (op == '&') value = x & y;
    else if (op == '|') value = x | y;
    else if (op == '^') value = x ^ y;
    else if (op == SHR) {
        if (uns) value = x >> y;
        else value = a >> b;
    } else if (op == SHL) {
        if (!uns) {
            long max = 9223372036854775807 >> (64 - bits);
            if (a < 0 || a > (max >> b)) return 0;
        }
        value = x << y;
    } else {
        /* Add/subtract/multiply use unsigned intermediates. Guard idiv. */
        if (!uns && (op == '/' || op == '%') && b == -1 && x == (~0ul << (bits - 1)))
            return 0;
        if (op == '+') value = x + y;
        else if (op == '-') value = x - y;
        else if (op == '*') value = x * y;
        else if (op == '/' && y) {
            if (uns) value = x / y;
            else value = a / b;
        } else if (op == '%' && y) {
            if (uns) value = x % y;
            else value = a % b;
        } else return 0;
    }
    if (uns && bits < 64) value = narrow_bits(type, value);
    long signed_value = (long)value;
    if (type == TY_INT && (signed_value < -2147483648 || signed_value > 2147483647))
        return 0;
    if (bitint(type) && !uns && narrow_bits(type, signed_value) != signed_value) return 0;
    *out = signed_value;
    return 1;
}

void ir_record(struct BinaryIR *inst, char *action) {
    if (!dump_ir || auto_pos < 0) return;
    say(1, "bin ");
    long op = inst->op;
    if (op >= EQ && op <= SHR) {
        char *operators = "==!=<=>=<<>>";
        write_all(1, operators + (op - EQ) * 2, 2);
    } else {
        char spelling[1];
        spelling[0] = op;
        write_all(1, spelling, 1);
    }
    say(1, " : ");
    decimal(1, inst->lhs);
    say(1, ",");
    decimal(1, inst->rhs);
    say(1, " -> ");
    say(1, action);
    say(1, "\n");
}

long fold_real(long op, long type, double a, double b) {
    result = TY_INT;
    if (op == EQ) return a == b;
    if (op == NE) return a != b;
    if (op == '<') return a < b;
    if (op == '>') return a > b;
    if (op == LE) return a <= b;
    if (op == GE) return a >= b;
    result = type;
    if (op == '+') return fp_pack(type, a + b);
    if (op == '-') return fp_pack(type, a - b);
    if (op == '*') return fp_pack(type, a * b);
    if (op != '/') fail("invalid floating operator");
    return fp_pack(type, a / b);
}

long fold_extended(long op, long double a, long double b) {
    result = TY_INT;
    if (op == EQ) return a == b;
    if (op == NE) return a != b;
    if (op == '<') return a < b;
    if (op == '>') return a > b;
    if (op == LE) return a <= b;
    if (op == GE) return a >= b;
    result = TY_EXT;
    if (op == '+') return ext_pack(a + b);
    if (op == '-') return ext_pack(a - b);
    if (op == '*') return ext_pack(a * b);
    if (op != '/') fail("invalid floating operator");
    return ext_pack(a / b);
}

void binary_ir(struct BinaryIR *inst) {
    long op = inst->op;
    long lhs = inst->lhs;
    long rhs = inst->rhs;
    long a = inst->left_value;
    long b = inst->right_value;
    long flags = inst->flags;
    if (decimal_type(lhs) || decimal_type(rhs)) {
        if (flags == 3 && constant_context) {
            long out_type = 0;
            long value = decimal_fold_binary(op, lhs, a, rhs, b, &out_type);
            ir_record(inst, "constant");
            depth = depth - 1;
            erase_code(inst->left_start);
            immediate(value);
            result = out_type;
            return;
        }
        decimal_validate(lhs, rhs);
        if (op != '+' && op != '-' && op != '*' && op != '/' &&
            op != EQ && op != NE && op != '<' && op != '>' && op != LE && op != GE)
            fail("invalid decimal operator");
        ir_record(inst, "decimal");
        pop(0x59);
        decimal_binary(op, lhs, rhs);
        return;
    }
    if (complex_type(lhs) || complex_type(rhs)) {
        if (flags == 3 && constant_context) {
            long out_type = 0;
            long value = complex_fold_binary(op, lhs, a, rhs, b, &out_type);
            ir_record(inst, "constant");
            depth = depth - 1;
            erase_code(inst->left_start);
            immediate(value);
            result = out_type;
            return;
        }
        ir_record(inst, "complex");
        pop(0x59);
        complex_binary(op, lhs, rhs);
        return;
    }
    if (floating(lhs) || floating(rhs)) {
        if (flags == 3 && constant_context) {
            long value;
            if (lhs == TY_EXT || rhs == TY_EXT) {
                value = fold_extended(op, ext_value(lhs, a), ext_value(rhs, b));
            } else {
                long type = lhs == TY_DOUBLE || rhs == TY_DOUBLE ? TY_DOUBLE : TY_FLOAT;
                long x = fp_pack(type, fp_value(lhs, a));
                long y = fp_pack(type, fp_value(rhs, b));
                value = fold_real(op, type, fp_value(type, x), fp_value(type, y));
            }
            depth = depth - 1;
            erase_code(inst->left_start);
            immediate(value);
            return;
        }
        ir_record(inst, lhs == TY_EXT || rhs == TY_EXT ? "x87" : "sse");
        pop(0x59);
        fp_binary(op, lhs, rhs);
        return;
    }
    if ((lhs == TY_NULL && rhs < TY_POINTER && rhs != TY_NULL && (!(flags & 2) || b)) ||
        (rhs == TY_NULL && lhs < TY_POINTER && lhs != TY_NULL && (!(flags & 1) || a)))
        fail("nullptr comparison requires a null pointer constant or pointer");
    if ((lhs >= TY_POINTER || rhs >= TY_POINTER) &&
        (comparison_op(op))) {
        if (op == EQ || op == NE) {
            /* A zero cast to void * can also match a function pointer. */
            if (!(lhs == TY_NULL || rhs == TY_NULL ||
                ((flags & 8) && lhs >= TY_POINTER && rhs >= TY_POINTER) || ((flags & 1) && !a) ||
                ((flags & 2) && !b) || pointer_common(lhs, rhs)))
                fail("invalid pointer comparison");
        } else if (!related_objects(lhs, rhs))
            fail("invalid relational pointer comparison");
    }
    long common = integer_type(lhs, rhs);
    if (op == SHL || op == SHR) common = promote(lhs);
    long output;
    if (inst->flags == 3 &&
        fold_binary(op, a, b, common, &output)) {
        ir_record(inst, "constant");
        depth = depth - 1;
        erase_code(inst->left_start);
        immediate(output);
        if (comparison_op(op)) result = TY_INT;
        else result = common;
        return;
    }

    if (optimize && !constant_context && (inst->flags & 2) && lhs < TY_POINTER && lhs != TY_NULL &&
        ((!b && (op == '+' || op == '-' || op == '|' || op == '^')) ||
         (b == 1 && (op == '*' || op == '/')))) {
        ir_record(inst, "left");
        depth = depth - 1;
        erase_code(inst->left_end);
        if (unsigned_type(lhs) != unsigned_type(common)) normalize_type(common);
        result = common;
        return;
    }

    /* Group 1 ALU extensions in x86 encoding order. */
    char *ops = "+|  &-^";
    long ext = 0;
    while (ext < 7 && ops[ext] != op) ext = ext + 1;
    long wide = width(common) == 8;
    long small = b >= -128 && b <= 127;
    long imm32 = b == (int)b || (!wide && b >= 0 && b <= 4294967295L);
    long shift = (op == SHL || op == SHR) && b >= 0 && b < width(common) * 8;
    if (optimize && !bitint(common) && (flags & 2) &&
        lhs < TY_POINTER && lhs != TY_NULL && !aggregate(lhs) &&
        ((imm32 && (ext < 7 || comparison_op(op) || op == '*')) || shift)) {
        ir_record(inst, small ? "imm8" : "imm32");
        depth = depth - 1;
        long direct = comparison_op(op) && (flags & 4) && (wide != !!(flags & 16));
        if (direct) {
            erase_code(inst->left_start);
            long opcode = small ? 0x83 : 0x81;
            frame_operand(wide ? (opcode << 8) | 0x48 : opcode, wide ? 2 : 1, a);
        } else {
            erase_code(inst->left_end);
            if (wide) byte(0x48);
            if (shift) {
                byte(b == 1 ? 0xd1 : 0xc1);
                byte(op == SHL ? 0xe0 : unsigned_type(common) ? 0xe8 : 0xf8);
            } else if (op == '*') {
                byte(small ? 0x6b : 0x69);
                byte(0xc0);
            } else if (small) {
                byte(0x83);
                byte(0xc0 + ext * 8);
            } else byte(5 + ext * 8);
        }
        if (small) {
            if (!shift || b != 1) byte(b);
        } else bytes(b, 4);
        result = common;
        if (comparison_op(op)) comparison(op, unsigned_type(common));
        else if (common == TY_INT) normalize_type(common);
        return;
    }
    /* When the entire right side is a direct load, keep the left value
     * in RAX and let the ALU instruction perform that same read. */
    long pointer = lhs >= TY_POINTER || rhs >= TY_POINTER;
    if (inst->right_load && (inst->right_load == width(common) || inst->right_load == -width(common)) &&
        (!pointer || (wide && comparison_op(op))) &&
        lhs != TY_NULL && rhs != TY_NULL && !bitint(common)) {
        long opcode = 0;
        if (comparison_op(op)) opcode = 0x3b;
        else if (op == '+') opcode = 0x03;
        else if (op == '-') opcode = 0x2b;
        else if (op == '&') opcode = 0x23;
        else if (op == '|') opcode = 0x0b;
        else if (op == '^') opcode = 0x33;
        else if (op == '*') opcode = 0xaf0f;
        if (opcode) {
            ir_record(inst, inst->right_load < 0 ? "rip" : "frame");
            depth--;
            erase_code(inst->left_end);
            long count = opcode > 255 ? 2 : 1;
            if (wide) {
                opcode = (opcode << 8) | 0x48;
                count++;
            }
            if (inst->right_load < 0) {
                fix_count--;
                rip_operand(opcode, count, b);
            } else frame_operand(opcode, count, b);
            result = common;
            if (comparison_op(op)) comparison(op, pointer || unsigned_type(common));
            else if (common == TY_INT) normalize_type(common);
            return;
        }
    }
    ir_record(inst, "x64");
    pop(0x59);
    lower_binary(op, lhs, rhs);
}
