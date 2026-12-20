"""Check Unicode identifier admission and NFC against Python Unicode data."""
import random
import subprocess
import sys
import tempfile
import unicodedata as u
from pathlib import Path

compiler = str(Path(sys.argv[1]).resolve())
rng = random.Random(23)
valid = ['café', 'q\u0301', 'x\u0661', '\uac00', '变量', 'λ']
invalid = [('x😀', 'invalid Unicode identifier character'),
           ('\u0661x', 'invalid Unicode identifier character'),
           ('\u0301x', 'invalid Unicode identifier character'),
           ('a\u200bx', 'invalid Unicode identifier character')]
for cp in rng.sample(range(128, 0x3000), 600):
    ch = chr(cp)
    if ch.isidentifier():
        norm = u.normalize('NFC', ch)
        if norm == ch:
            valid.append('p'+ch)
        else:
            invalid.append((ch, 'identifier is not in Unicode NFC'))
        nfd = u.normalize('NFD', ch)
        if nfd != norm and nfd.isidentifier():
            invalid.append((nfd, 'identifier is not in Unicode NFC'))
for name in ['a\u0315\u0300', '\u212b', '\u1100\u1161', '\uac00\u11a8', 'e\u0301']:
    invalid.append((name, 'identifier is not in Unicode NFC'))

with tempfile.TemporaryDirectory() as directory:
    src = Path(directory)/'ident.c'
    # Each accepted spelling is a complete identifier in the same unit.
    src.write_text('\n'.join(f'int v{i}_{name};' for i, name in enumerate(valid)), encoding='utf-8')
    subprocess.run([compiler, '--tokens', str(src)], check=True, stdout=subprocess.DEVNULL)
    for name, diagnostic in invalid:
        for spelling in (name, ''.join(f'\\U{ord(c):08x}' if ord(c)>127 else c for c in name)):
            src.write_text(f'int {spelling};\n', encoding='utf-8')
            result = subprocess.run([compiler, '--tokens', str(src)], capture_output=True)
            if result.returncode != 1 or diagnostic.encode() not in result.stderr:
                sys.exit(f'{name!r} expected {diagnostic}, got {result.returncode} {result.stderr!r}')
print(f'Passed {len(valid)} NFC identifiers and {2*len(invalid)} invalid raw/UCN spellings')
