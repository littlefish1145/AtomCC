"""Small LZ packet encoder for AtomCC's generated, embedded source tables."""
from collections import defaultdict, deque


def pack(text):
    window = 4096
    data = text.encode('ascii')
    out = bytearray(len(data).to_bytes(2, 'little'))
    positions = defaultdict(deque)
    literals = bytearray()

    def flush():
        if literals:
            out.append(len(literals) - 1)
            out.extend(literals)
            literals.clear()

    pos = 0
    while pos < len(data):
        key = data[pos:pos+3]
        candidates = positions[key]
        while candidates and pos - candidates[0] > window:
            candidates.popleft()
        length = 2
        maximum = min(265, len(data) - pos)
        for candidate in reversed(candidates):
            size = 3
            while size < maximum and data[candidate+size] == data[pos+size]:
                size += 1
            if size > length:
                length = size
                distance = pos - candidate - 1
            if length >= maximum:
                break
        if len(key) == 3 and length >= 3:
            flush()
            out.extend((128 | (min(length - 3, 7) << 4) | (distance >> 8), distance & 255))
            if length >= 10:
                out.append(length - 10)
        else:
            literals.append(data[pos])
            if len(literals) == 128:
                flush()
            length = 1
        for previous in range(pos, min(pos + length, len(data) - 2)):
            positions[data[previous:previous+3]].append(previous)
        pos += length
    flush()
    return out


def array(name, data):
    rows = [f'static const unsigned char {name}[] = {{']
    for i in range(0, len(data), 20):
        rows.append('    ' + ', '.join(map(str, data[i:i+20])) + ',')
    return '\n'.join(rows + ['};'])
