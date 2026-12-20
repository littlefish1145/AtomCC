/* Machine code and initialized data. The ELF writer resolves internal calls. */
char code[1048576];
char data[1048576];
long pc;
long dc;
long bss;
long literal_count;
int literal_offsets[16384];
int literal_sizes[16384];
long depth;
long address_start;
long address_offset;
long address_end;
long constant_start;
long constant_end;
long constant_value;
long last_return_end;
long last_join;
long pending_cc;
long pending_sib;
long indexed_symbol;
long value_modrm;
/* Indexed by the layout record of the jump over the shortcut value. */
struct LogicalTail {
    int shortcut, start, cc, join, rhs, truth;
};
struct LogicalTail logical_tails[65536];
long logical_tail;
long direct_load; /* Positive width for a frame load, negative for RIP-relative. */
int optimize = 1;
/* Control-flow IR. Each record identifies a branch and its chosen encoding size. */
long branch_count;
int branch_position[65536];
int condition_next[65536];
char branch_width[65536];
char branch_opcode[65536];
int text_base = 4194304;
int data_base = 8388608;
int bss_base = 9437184;

void byte(long n) {
    address_end = 0;
    pending_cc = pending_sib = direct_load = value_modrm = logical_tail = 0;
    constant_end = 0;
    if (pc >= 1048575) fail("machine code capacity exceeded");
    code[pc] = n;
    pc = pc + 1;
}

void bytes(long n, long count) {
    while (count) {
        byte(n);
        n = n >> 8;
        count = count - 1;
    }
}

/* Fixed instruction bytes whose final byte is nonzero. The encoded value
 * carries its own length, so emission sites need only one argument. */
void insn(unsigned long encoding) {
    do {
        byte(encoding);
        encoding >>= 8;
    } while (encoding);
}

void put(char *buf, long at, long n, long count) {
    while (count) {
        buf[at] = n;
        at = at + 1;
        n = n >> 8;
        count = count - 1;
    }
}

long allocate(long n, long align, long initialized) {
    long pos;
    if (initialized) pos = dc;
    else pos = bss;
    pos = (pos + align - 1) & -align;
    long capacity = 67108864;
    if (initialized) capacity = 1048576;
    if (n > capacity - pos) fail("global storage capacity exceeded");
    if (initialized) {
        dc = pos + n;
        return data_base + pos;
    }
    bss = pos + n;
    return bss_base + pos;
}

void immediate(long n) {
    long begin = pc;
    if (optimize && !n) {
        insn(0xc031);
    } else if (optimize && n >= -128 && n <= 127) {
        byte(0x6a);
        byte(n);
        byte(0x58);
    } else if (optimize && n >= 0 && n <= 2147483647) {
        byte(0xb8);
        bytes(n, 4);
    } else if (optimize && n >= -2147483648 && n < 0) {
        insn(0xc0c748);
        bytes(n, 4);
    } else {
        insn(0xb848);
        bytes(n, 8);
    }
    constant_start = begin;
    constant_end = pc;
    constant_value = n;
}

void frame_operand(long opcode, long count, long offset) {
    bytes(opcode, count);
    /* PUSH uses /6, CMP imm8 uses /7, other operations target RAX. */
    long modrm = opcode == 0xff ? 0x75 : 0x45;
    if (opcode == 0x83 || opcode == 0x8348 || opcode == 0x81 || opcode == 0x8148) modrm = 0x7d;
    if (optimize && offset >= -128 && offset <= 127) {
        byte(modrm);
        byte(offset);
    } else {
        byte(modrm + 64);
        bytes(offset, 4);
    }
}

void local_address(long offset) {
    address_start = pc;
    address_offset = offset;
    frame_operand(0x8d48, 2, offset);
    address_end = pc;
    value_modrm = address_start + 2;
}

void push(void) {
    byte(0x50);
    depth = depth + 1;
}

void pop(long opcode) {
    byte(opcode);
    depth = depth - 1;
}

long rip_object(void);
void rip_operand(long opcode, long count, long symbol);
void relocation(long kind, long symbol, long site);
void scale_index(long reg, long size);
void erase_code(long end);
extern long fix_count;

/* A displaced operand based on RAX or a SIB byte. A symbolic base uses
 * a standalone executable's absolute disp32, with the field offset as addend. */
void displaced_operand(long opcode, long count, long sib, long symbol, long offset) {
    bytes(opcode, count);
    long disp = 4;
    long mod = 0;
    if (!symbol) {
        if (!offset && (sib & 7) != 5) disp = 0;
        else if (offset >= -128 && offset <= 127) {
            disp = 1;
            mod = 0x40;
        } else mod = 0x80;
    }
    long operand = pc;
    byte(mod + (sib >= 0 ? 4 : 0));
    if (sib >= 0) byte(sib);
    if (symbol) relocation(FIX_INDEXED_OBJECT, symbol, pc);
    bytes(offset, disp);
    value_modrm = operand;
}

void displaced_address(long sib, long symbol, long offset) {
    address_start = pc;
    address_offset = offset;
    displaced_operand(0x8d48, 2, sib, symbol, offset);
    indexed_symbol = symbol;
    pending_sib = 257 + sib;
}

void indexed_home(long size, long symbol, long offset) {
    long shift = size == 8 ? 3 : size == 4 ? 2 : size == 2;
    if (!shift) scale_index(0, size);
    displaced_address(5 + 64 * shift, symbol, offset);
}

void offset_address(long offset) {
    if (!optimize) {
        insn(0x0548);
        bytes(offset, 4);
    } else if (address_end == pc) {
        offset += address_offset;
        erase_code(address_start);
        local_address(offset);
    } else {
        long sib = -1;
        long symbol = 0;
        if (pending_sib >= 256) {
            sib = pending_sib - 257;
            symbol = indexed_symbol;
            offset += address_offset;
            if (symbol) fix_count--;
            pc = address_start;
        } else if (pending_sib) {
            sib = pending_sib;
            pc -= sib == 1 ? 3 : 4;
        }
        displaced_address(sib, symbol, offset);
    }
}

void load(long width, long uns) {
    long opcode;
    long n;
    if (width == 1 || width == 2) {
        opcode = 0xbe0f48;
        if (uns) opcode = 0xb60f48;
        if (width == 2) opcode = opcode + 65536;
        n = 3;
    } else if (width == 4 && !uns) {
        opcode = 0x6348;
        n = 2;
    } else if (width == 4 && uns) {
        opcode = 0x8b;
        n = 1;
    } else if (width == 8) {
        opcode = 0x8b48;
        n = 2;
    } else {
        fail("cannot read void");
        return;
    }
    if (pending_sib >= 256) {
        long sib = pending_sib - 257;
        if (indexed_symbol) fix_count--;
        pc = address_start;
        displaced_operand(opcode, n, sib, indexed_symbol, address_offset);
    } else if (pending_sib) {
        /* Fold the address into the load before either register changes. */
        long sib = pending_sib;
        pc = pc - (sib == 1 ? 3 : 4);
        bytes(opcode, n);
        byte(4);
        byte(sib);
        value_modrm = pc - 2;
    } else if (optimize && address_end == pc) {
        pc = address_start;
        frame_operand(opcode, n, address_offset);
        direct_load = width >= 4 ? width : 0;
        value_modrm = address_start + n;
    } else {
        long symbol = rip_object();
        if (symbol) {
            pc -= 7;
            address_start = pc;
            address_offset = symbol;
            rip_operand(opcode, n, symbol);
            direct_load = width >= 4 ? -width : 0;
            value_modrm = pc - 5;
            return;
        }
        bytes(opcode, n);
        byte(0);
        value_modrm = pc - 1;
    }
}

/* Store rax into a frame slot or through rcx. */
void store_at(long width, long frame, long offset) {
    if (width == 2) byte(0x66);
    if (width == 8) byte(0x48);
    if (!width) fail("cannot store void");
    long op = 0x89 - (width == 1);
    if (frame) frame_operand(op, 1, offset);
    else {
        byte(op);
        byte(1);
    }
}

void store(long width) {
    store_at(width, 0, 0);
}

void normalize(long width, long uns) {
    if (width == 1 || width == 2) {
        long opcode = 0xc0be0f48;
        if (uns) opcode = 0xc0b60f48;
        if (width == 2) opcode = opcode + 65536;
        bytes(opcode, 4);
    }
    if (width == 4 && uns) insn(0xc089);
    if (width == 4 && !uns) insn(0x9848);
}

void layout_record(long opcode, long size) {
    if (!optimize) return;
    if (branch_count >= 65536) fail("code layout IR capacity exceeded");
    branch_position[branch_count] = pc;
    condition_next[branch_count] = 0;
    branch_width[branch_count] = size;
    branch_opcode[branch_count] = opcode;
    branch_count = branch_count + 1;
}

long jump(long opcode) {
    if (opcode > 255) layout_record((opcode >> 8) - 16, 6);
    else if (opcode != 0xe8) layout_record(0xeb, 5);
    if (opcode > 255) bytes(opcode, 2);
    else byte(opcode);
    long at = pc;
    bytes(0, 4);
    return at;
}

long signed_word(long pos) {
    return (code[pos] & 255) + ((code[pos+1] & 255) << 8)
           + ((code[pos+2] & 255) << 16) + ((long)code[pos+3] * 16777216);
}

void patch(long at, long target) {
    /* Optimized conditions return a negative layout index, so one target
     * can patch the exits from both operands of a short-circuit expression. */
    long condition = at < 0 ? -at : 0;
    if (condition) at = branch_position[condition - 1] + 2;
    if (target == pc && target >= at + 4) {
        last_join = target;
        constant_end = 0;
        address_end = 0;
        pending_cc = pending_sib = direct_load = value_modrm = logical_tail = 0;
    }
    put(code, at, target - at - 4, 4);
    while (condition && condition_next[condition - 1]) {
        condition = condition_next[condition - 1];
        at = branch_position[condition - 1] + 2;
        put(code, at, target - at - 4, 4);
    }
}

long condition_jump(long opcode) {
    long site = jump(opcode);
    return optimize ? -branch_count : site;
}

long branch(long nonzero) {
    if (logical_tail) {
        struct LogicalTail *tail = &logical_tails[logical_tail - 1];
        long shortcut = tail->shortcut;
        long taken = tail->truth == nonzero;
        /* Rewind the jump over the shortcut value, exposing the RHS. */
        erase_code(tail->start);
        branch_count--;
        last_join = tail->join;
        pending_cc = tail->cc;
        logical_tail = tail->rhs;
        long target = branch(nonzero);
        if (taken) {
            long i = -target - 1;
            while (condition_next[i]) i = condition_next[i] - 1;
            condition_next[i] = -shortcut;
        } else patch(shortcut, pc);
        return target;
    }
    /* Branch on the flags directly when SETcc has no other consumer. */
    if (optimize && pending_cc) {
        long cc = pending_cc ^ (!nonzero);
        pc = pc - 6;
        return condition_jump((cc - 16) * 256 + 15);
    }
    if (direct_load > 0) {
        long width = direct_load;
        pc = address_start;
        frame_operand(width == 8 ? 0x8348 : 0x83, width == 8 ? 2 : 1, address_offset);
        byte(0);
    } else insn(0xc08548);
    return condition_jump(nonzero ? 0x850f : 0x840f);
}

void condition(long opcode) {
    bytes(0xc0000f + opcode * 256, 3);
    insn(0xc0b60f);
    pending_cc = opcode;
}

void boolean_value(void) {
    if (optimize && pending_cc) return;
    insn(0xc08548);
    condition(0x95);
}

void scale(long reg, long amount) {
    if (amount > 127) {
        bytes(0xc06948 + reg * 0x90000, 3);
        bytes(amount, 4);
    } else if (amount > 1) {
        bytes(0xc06b48 + reg * 0x90000, 3);
        byte(amount);
    }
}

/* RCX + RAX * stride. Use a single scaled address when possible. */
void indexed_address(long stride) {
    if (optimize && (stride == 2 || stride == 4 || stride == 8)) {
        insn(0x048d48);
        long sib = stride == 8 ? 193 : stride * 32 + 1;
        byte(sib);
        pending_sib = sib;
    } else {
        scale(0, stride);
        insn(0xc80148);
        if (optimize) pending_sib = 1;
    }
}

/* Copy an aggregate from RAX to RCX, leaving its destination in RAX. */
void copy_object(long size) {
    insn(0xc68948);
    insn(0xcf8948);
    insn(0xc88948);
    byte(0xb9);
    bytes(size, 4);
    insn(0xa4f3);
}

void ret(void) {
    insn(0xc3c9);
    last_return_end = pc;
}

/* C string literals may share storage, including strings with embedded NULs. */
long merge_literal(long offset) {
    if (!optimize) return offset;
    long size = dc - offset;
    long i = 0;
    while (i < literal_count) {
        long old_size = literal_sizes[i];
        if (old_size >= size) {
            long old = literal_offsets[i] + old_size - size;
            long j = 0;
            while (j < size && data[old+j] == data[offset+j]) j = j + 1;
            if (j == size) {
                dc = offset;
                return old;
            }
        }
        i = i + 1;
    }
    if (literal_count < 16384) {
        literal_offsets[literal_count] = offset;
        literal_sizes[literal_count] = size;
        literal_count = literal_count + 1;
    }
    return offset;
}

void erase_code(long end) {
    while (pc > end) {
        pc = pc - 1;
        code[pc] = 0;
    }
    address_end = 0;
    pending_cc = pending_sib = direct_load = value_modrm = logical_tail = 0;
    constant_end = 0;
}
