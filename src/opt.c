/* Late control-flow optimization, shared by ET_EXEC and ET_REL.
 * A branch may shrink monotonically. The offset map is also used to move
 * function symbols and non-branch relocations after laying out the code.
 */
int code_map[1048576];

/* A standalone ELF can dedicate callee-saved registers to the densest
 * homes of its most frequently accessed scalar objects. Count retained
 * memory operands with a 64-bit REX prefix, independently of symbol names. */
#define ANCHORED_OPERAND 1
#define ANCHORED_IMM8 2
#define TABLE_CALL 3
#define FIX_ANCHORED_OBJECT 27
#define FIX_TABLE_CALL 30
#define BSS_ANCHORS 3
#define BSS_ANCHOR_SPAN 256
long bss_anchor[BSS_ANCHORS];
int object_accesses[8192];

/* RBX is unused by the standalone code generator. A table centered on
 * that register gives each call a two- or three-byte memory operand. */
#define CALL_SLOTS 32
long call_table[CALL_SLOTS];
long call_table_count;
int call_uses[8192];

long choose_table_calls(long capacity) {
    long i = 0;
    while (i < fix_count) {
        if (fix_kind[i] == 4 && g_defined[fix_symbol[i]]) call_uses[fix_symbol[i]]++;
        i++;
    }
    while (call_table_count < CALL_SLOTS) {
        long best = 0;
        long g = 1;
        while (g <= globals) {
            if (call_uses[g] > call_uses[best]) best = g;
            g++;
        }
        if (call_uses[best] < 12 || call_uses[best] > capacity) break;
        call_table[call_table_count] = best;
        call_table_count++;
        capacity -= call_uses[best];
        call_uses[best] = -call_table_count;
    }
    long middle = call_table_count / 2;
    if (middle) {
        long hottest = call_table[0];
        call_table[0] = call_table[middle];
        call_table[middle] = hottest;
        call_uses[call_table[0]] = -1;
        call_uses[hottest] = -middle - 1;
    }
    long chosen = 0;
    i = 0;
    while (i < fix_count) {
        if (fix_kind[i] == 4 && call_uses[fix_symbol[i]] < 0) {
            long position = fix_site[i] - 1;
            long displacement = (-call_uses[fix_symbol[i]] - 1 - middle) * 8;
            code[position] = (char)0xff;
            code[position+1] = displacement ? 0x53 : 0x13;
            code[position+2] = displacement;
            fix_kind[i] = FIX_TABLE_CALL;
            chosen++;
        }
        i++;
    }
    return chosen;
}

long anchorable_object_fix(long i) {
    if (fix_kind[i] != 26 && fix_kind[i] != FIX_RIP_IMM8) return 0;
    long g = fix_symbol[i];
    long site = fix_site[i];
    if (!g_allocated[g] || g_address[g] < bss_base || site < 3 ||
        code[site-3] != 0x48 || (code[site-1] & 0xc7) != 5) return 0;
    long op = code[site-2] & 255;
    return op != 0x8d ? g : 0;
}

long choose_bss_anchors(void) {
    if (!bss) return 0;
    long i = 0;
    while (i < fix_count) {
        long g = anchorable_object_fix(i++);
        if (g) object_accesses[g]++;
    }
    long chosen = 0;
    long slot = 0;
    while (slot < BSS_ANCHORS && chosen < 65536 - branch_count &&
           bss <= 67108864 - BSS_ANCHOR_SPAN - 15) {
        /* Allocate 16-byte homes for hot scalar objects, preserving any
         * explicit alignment. Only symbolic references address these homes. */
        int homes[16];
        long count = 0;
        long hits = 0;
        while (count < 16) {
            long best = 0;
            long g = 1;
            while (g <= globals) {
                if (g_size[g] <= 8 && object_accesses[g] > object_accesses[best])
                    best = g;
                g++;
            }
            if (!best) break;
            homes[count++] = best;
            hits += object_accesses[best];
            object_accesses[best] = 0;
        }
        if (hits < 8) break;
        long start = (bss + 15) & -16;
        long base = bss_base + start + 128;
        long j = 0;
        while (j < count) {
            g_address[homes[j]] = bss_base + start + 16 * j;
            j++;
        }
        bss = start + 16 * count;
        bss_anchor[slot] = base;
        i = 0;
        while (i < fix_count && chosen < 65536 - branch_count) {
            long g = anchorable_object_fix(i);
            if (g && g_address[g] - base >= -128 && g_address[g] - base <= 127) {
                long site = fix_site[i];
                code[site-3] = 0x49;
                code[site-1] = (code[site-1] & 0x38) | (0x45 + slot);
                if (fix_kind[i] == FIX_RIP_IMM8) code[site+1] = code[site+4];
                code[site] = g_address[g] - base;
                fix_kind[i] = FIX_ANCHORED_OBJECT;
                chosen++;
            }
            i++;
        }
        slot++;
    }
    return chosen;
}

void compact_standalone_operands(void) {
    if (object_mode || libc_mode) return;
    long chosen = choose_bss_anchors();
    chosen += choose_table_calls(65536 - branch_count - chosen);
    /* Merge the additional records in code order, moving the old suffix
     * backwards in place. The selected fixups are emitted in order. */
    long read = branch_count;
    long total = branch_count + chosen;
    long write = total;
    long i = fix_count;
    while (chosen && i--) {
        long is_call = fix_kind[i] == FIX_TABLE_CALL;
        if (!is_call && fix_kind[i] != FIX_ANCHORED_OBJECT) continue;
        long position = fix_site[i] - (is_call ? 1 : 3);
        while (read && branch_position[read-1] > position) {
            read--;
            write--;
            branch_position[write] = branch_position[read];
            branch_opcode[write] = branch_opcode[read];
            branch_width[write] = branch_width[read];
        }
        write--;
        branch_position[write] = position;
        if (is_call) {
            branch_opcode[write] = TABLE_CALL;
            branch_width[write] = code[position+1] == 0x13 ? 2 : 3;
        } else {
            long extra = (code[position+1] & 255) == 0x83;
            branch_opcode[write] = ANCHORED_OPERAND + extra;
            branch_width[write] = 4 + extra;
        }
        chosen--;
    }
    branch_count = total;
}

long original_width(long index) {
    if (!branch_opcode[index] || branch_opcode[index] == ANCHORED_OPERAND) return 7;
    if (branch_opcode[index] == ANCHORED_IMM8) return 8;
    if (branch_opcode[index] == TABLE_CALL) return 5;
    if ((branch_opcode[index] & 255) == 0xeb) return 5;
    return 6;
}

long branch_target(long index) {
    long end = branch_position[index] + original_width(index);
    return end + signed_word(end - 4);
}

void map_code(void) {
    long removed = 0;
    long offset = 0;
    long index = 0;
    while (offset <= pc) {
        code_map[offset] = offset - removed;
        if (index < branch_count && offset == branch_position[index]) {
            offset = offset + original_width(index);
            removed = removed + original_width(index) - branch_width[index];
            index = index + 1;
        } else offset = offset + 1;
    }
}

void relax_code(void) {
    compact_standalone_operands();
    if (!branch_count) return;
    long changed = 1;
    while (changed) {
        map_code();
        changed = 0;
        long i = 0;
        while (i < branch_count) {
            long offset = branch_position[i];
            long width = branch_width[i];
            long size = original_width(i);
            if (branch_opcode[i] > 0 && branch_opcode[i] <= TABLE_CALL) {
                i++;
                continue;
            }
            if (size == 7) {
                long amount = signed_word(offset + 3);
                long desired = 7;
                if (!amount) desired = 0;
                else if (amount <= 127) desired = 4;
                if (width != desired) {
                    branch_width[i] = desired;
                    changed = 1;
                }
            } else {
                long target = branch_target(i);
                long distance = code_map[target] - code_map[offset] - width;
                if (width && size == 5 && !distance && target > offset) {
                    branch_width[i] = 0;
                    changed = 1;
                } else if (width > 2) {
                    if (target <= offset) distance = distance + width - 2;
                    if (distance >= -128 && distance <= 127) {
                        branch_width[i] = 2;
                        changed = 1;
                    }
                }
            }
            i = i + 1;
        }
    }

    long read = 0;
    long write = 0;
    long index = 0;
    while (read < pc) {
        if (index < branch_count && read == branch_position[index]) {
            long size = original_width(index);
            long width = branch_width[index];
            long opcode = branch_opcode[index] & 255;
            if (opcode > 0 && opcode <= TABLE_CALL) {
                long j = 0;
                while (j < width) {
                    code[write+j] = code[read+j];
                    j++;
                }
            } else if (size == 7 && width) {
                long amount = signed_word(read + 3);
                code[write] = 0x48;
                code[write+2] = (char)0xec;
                if (width == 4) {
                    code[write+1] = (char)0x83;
                    code[write+3] = amount;
                } else {
                    code[write+1] = (char)0x81;
                    put(code, write + 3, amount, 4);
                }
            } else if (width) {
                long target = code_map[branch_target(index)];
                if (width == 2) {
                    code[write] = opcode;
                    code[write+1] = target - write - 2;
                } else if (width == 5) {
                    code[write] = (char)0xe9;
                    put(code, write + 1, target - write - 5, 4);
                } else {
                    code[write] = 0x0f;
                    code[write+1] = opcode + 16;
                    put(code, write + 2, target - write - 6, 4);
                }
            }
            read = read + size;
            write = write + width;
            index = index + 1;
        } else {
            code[write] = code[read];
            read = read + 1;
            write = write + 1;
        }
    }
    index = 1;
    while (index <= globals) {
        if (g_kind[index] == GLOBAL_FUNCTION && g_defined[index]) g_address[index] = code_map[g_address[index]];
        index = index + 1;
    }
    index = 0;
    while (index < fix_count) {
        if (fix_kind[index] != FIX_ANCHORED_OBJECT && fix_kind[index] != FIX_TABLE_CALL)
            fix_site[index] = code_map[fix_site[index]];
        index = index + 1;
    }
    while (pc > write) {
        pc = pc - 1;
        code[pc] = 0;
    }
    branch_count = 0;
    address_end = 0;
    pending_cc = pending_sib = direct_load = value_modrm = logical_shortcut = 0;
}
