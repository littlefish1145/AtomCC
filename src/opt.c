/* Late control-flow optimization, shared by ET_EXEC and ET_REL.
 * A branch may shrink monotonically. The offset map is also used to move
 * function symbols and non-branch relocations after laying out the code.
 */
#include "atom.h"
int code_map[1048576];

long original_width(long index) {
    if (!branch_opcode[index]) return 7;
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
            if (size == 7 && width) {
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
        fix_site[index] = code_map[fix_site[index]];
        index = index + 1;
    }
    while (pc > write) {
        pc = pc - 1;
        code[pc] = 0;
    }
    branch_count = 0;
    address_end = 0;
    pending_cc = pending_sib = frame_load = 0;
}
