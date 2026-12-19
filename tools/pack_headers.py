#!/usr/bin/env python3
"""Pack src/headers.txt into the compressed builtin header table."""

from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def parse_entries(text, marker):
    entries = []
    name = None
    lines = []
    for line in text.splitlines(keepends=True):
        if line.startswith(marker):
            if name is not None:
                entries.append((name, "".join(lines)))
            name = line[len(marker):].strip()
            lines = []
        else:
            lines.append(line)
    if name is not None:
        entries.append((name, "".join(lines)))
    return entries


def compress(data):
    out = bytearray()
    lit = bytearray()

    def flush():
        nonlocal lit
        i = 0
        while i < len(lit):
            n = min(128, len(lit) - i)
            out.append(n - 1)
            out.extend(lit[i:i + n])
            i += n
        lit = bytearray()

    table = {}
    i = 0
    n = len(data)
    while i < n:
        best_len = 0
        best_dist = 0
        if i + 2 < n:
            key = data[i:i + 3]
            for idx in table.get(key, []):
                dist = i - idx
                if dist <= 0 or dist > 65535:
                    continue
                maxl = min(130, n - i)
                l = 3
                while l < maxl and data[idx + l] == data[i + l]:
                    l += 1
                if l > best_len:
                    best_len = l
                    best_dist = dist
                    if l == 130:
                        break
        if best_len >= 3:
            flush()
            out.append(0x80 | (best_len - 3))
            out.append(best_dist & 255)
            out.append((best_dist >> 8) & 255)
            for k in range(best_len):
                if i + k + 2 < n:
                    table.setdefault(data[i + k:i + k + 3], []).append(i + k)
            i += best_len
        else:
            lit.append(data[i])
            if i + 2 < n:
                table.setdefault(data[i:i + 3], []).append(i)
            i += 1
            if len(lit) == 128:
                flush()
    flush()
    return bytes(out)


def c_string(data):
    out = ['"']
    for b in data:
        if 32 <= b < 127 and b not in (34, 92):
            out.append(chr(b))
        elif b == 10:
            out.append("\\n")
        elif b == 9:
            out.append("\\t")
        elif b == 13:
            out.append("\\r")
        elif b == 34:
            out.append('\\"')
        elif b == 92:
            out.append("\\\\")
        else:
            out.append("\\%03o" % b)
    out.append('"')
    return "".join(out)


def main():
    headers = parse_entries((ROOT / "src/headers.txt").read_text(), "@@HEADER ")
    sources = parse_entries((ROOT / "src/runtime_sources.txt").read_text(), "@@SOURCE ")
    names = bytearray()
    name_offsets = []
    text_offsets = []
    payload = bytearray()
    for name, text in headers:
        name_offsets.append(len(names))
        names.extend(name.encode() + b"\0")
        text_offsets.append(len(payload))
        payload.extend(text.encode() + b"\0")
    source_offsets = []
    for name, text in sources:
        source_offsets.append(len(payload))
        payload.extend(text.encode() + b"\0")
    packed = compress(bytes(payload))
    lines = [
        "/* Generated from src/headers.txt and src/runtime_sources.txt by tools/pack_headers.py. */",
        "#ifndef ATOMCC_HEADER_TEXT_H",
        "#define ATOMCC_HEADER_TEXT_H",
        f"#define HEADER_COUNT {len(headers)}",
        f"#define RUNTIME_SOURCE_COUNT {len(sources)}",
        f"#define HEADER_TEXT_DECODED_CAP {len(payload) + 1}",
        f"#define HEADER_TEXT_COMPRESSED_LEN {len(packed)}",
        f"static char header_names_data[] = {c_string(bytes(names))};",
        "static unsigned short header_name_offsets[%d] = {%s};" %
        (len(headers), ",".join(str(x) for x in name_offsets)),
        "static unsigned short header_text_offsets[%d] = {%s};" %
        (len(headers), ",".join(str(x) for x in text_offsets)),
        "static unsigned short runtime_source_offsets[%d] = {%s};" %
        (len(sources), ",".join(str(x) for x in source_offsets)),
        f"static unsigned char header_text_compressed[{len(packed)}] = {{",
    ]
    for i in range(0, len(packed), 16):
        lines.append("    " + ",".join(str(b) for b in packed[i:i + 16]) + ",")
    lines.append("};")
    lines.append("static char header_text_decoded[HEADER_TEXT_DECODED_CAP];")
    lines.append("#endif")
    (ROOT / "src/header_text.h").write_text("\n".join(lines) + "\n")
    print("headers", len(headers), "sources", len(sources),
          "raw", len(payload), "compressed", len(packed))


if __name__ == "__main__":
    main()
