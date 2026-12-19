"""Differential checks for decimal floating-point literals and arithmetic."""
import os
import random
import subprocess
import sys
import tempfile
from pathlib import Path

r = random.Random(77)

literals32 = [
    '0.0df', '-0.0df', '1.0df', '1.50df', '0.1df', '0.3df', '9.999999e96df',
    '1.0e-95df', '0.000001e-95df', '123456.7df', '1.2345678df', '1.234565df',
    '7.0e-101df', '7.5e-101df', '123456789012345678901234567890.0df',
]
literals64 = [
    '0.0dd', '-0.0dd', '1.0dd', '1.50dd', '0.1dd', '0.2dd', '0.3dd',
    '9.999999999999999e384dd', '1.0e-383dd', '0.000000000000001e-383dd',
    '123456789012345.6dd', '1.2345678901234567dd', '1.2345678901234565dd',
    '1.5e-398dd', '1.5e380dd',
]
literals128 = [
    '0.0dl', '-0.0dl', '1.0dl', '1.50dl', '0.1dl', '0.2dl', '0.3dl',
    '9.999999999999999999999999999999999e6144dl', '1.0e-6143dl',
    '0.000000000000000000000000000000001e-6143dl',
    '123456789012345678901234567890.1234dl',
    '1.234567890123456789012345678901234567dl',
    '1.234567890123456789012345678901234565dl',
]
for _ in range(80):
    digits = ''.join(str(r.randrange(10)) for _ in range(r.randint(1, 20)))
    digits = str(r.randrange(1, 10)) + digits[1:]
    exp = r.randint(-300, 280)
    literals64.append(f'{digits[0]}.{digits[1:] or "0"}e{exp}dd')
for _ in range(60):
    digits = ''.join(str(r.randrange(10)) for _ in range(r.randint(1, 50)))
    digits = str(r.randrange(1, 10)) + digits[1:]
    exp = r.randint(-6000, 6000)
    literals128.append(f'{digits[0]}.{digits[1:] or "0"}e{exp}dl')

source = '''int printf(const char *, ...);
union U32 { _Decimal32 d; unsigned int u; };
union U64 { _Decimal64 d; unsigned long u; };
union U128 { _Decimal128 d; unsigned long w[2]; };
void p32(const char *s, _Decimal32 x) { union U32 v; v.d = x; printf("%s %08x\\n", s, v.u); }
void p64(const char *s, _Decimal64 x) { union U64 v; v.d = x; printf("%s %016lx\\n", s, v.u); }
void p128(const char *s, _Decimal128 x) { union U128 v; v.d = x; printf("%s %016lx%016lx\\n", s, v.w[1], v.w[0]); }
int main(void) {
'''
for i, lit in enumerate(literals32):
    source += f'    p32("{i}", {lit});\n'
for i, lit in enumerate(literals64):
    source += f'    p64("{i}", {lit});\n'
for i, lit in enumerate(literals128):
    source += f'    p128("{i}", {lit});\n'
source += '''    return 0;
}
'''

# Arithmetic differential program with volatile operands.
ops = []
for _ in range(150):
    ad = r.randint(-200, 180)
    bd = r.randint(-200, 180)
    def lit(pos, exp):
        digs = str(r.randrange(1, 10)) + ''.join(str(r.randrange(10)) for _ in range(r.randint(0, 14)))
        if len(digs) == 1:
            return f'{digs}.0e{exp - pos}'
        return f'{digs[0]}.{digs[1:]}e{exp - len(digs) + 1}'
    a = lit(0, ad)
    b = lit(1, bd)
    ops.append((a + 'dd', b + 'dd'))
for _ in range(100):
    af = r.randint(-80, 70)
    bf = r.randint(-80, 70)
    def litf(exp):
        digs = str(r.randrange(1, 10)) + ''.join(str(r.randrange(10)) for _ in range(r.randint(0, 6)))
        return f'{digs[0]}.{digs[1:] or "0"}e{exp - len(digs) + 1}'
    ops.append((litf(af) + 'df', litf(bf) + 'df'))

arith = '''int printf(const char *, ...);
union D { double d; unsigned long u; };
unsigned long mix(unsigned long h, unsigned long v) { return (h ^ v) * 1099511628211UL; }
unsigned long h = 1469598103934665603UL;
void hd(double x) { union D v; v.d = x; h = mix(h, v.u); }
int main(void) {
'''
for i, (a, b) in enumerate(ops):
    t = '_Decimal64' if a.endswith('dd') else '_Decimal32'
    arith += f'''    {{
        volatile {t} a = {a};
        volatile {t} b = {b};
        {t} s = a + b, d = a - b, m = a * b, q = a / b;
        hd((double)s); hd((double)d); hd((double)m); hd((double)q);
        h = mix(h, (unsigned long)(a < b) + 2 * (unsigned long)(a <= b) + 4 * (unsigned long)(a == b) + 8 * (unsigned long)(a != b));
    }}
'''
arith += '''    printf("%lx\\n", h);
    return 0;
}
'''


def compile_run(cc, args, src, exe):
    subprocess.run([cc, *args, str(src), '-o', str(exe)], check=True)
    return subprocess.check_output([str(exe)]).decode()


with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    litsrc = tmp / 'lits.c'
    litsrc.write_text(source)
    ours = compile_run(os.environ.get('REFERENCE_CC', 'cc'), ['-std=c2x', '-O0'], litsrc, tmp / 'lits_ref')
    for mode in ('-O0', '-Oz'):
        got = compile_run(sys.argv[1], [mode, '-lc'], litsrc, tmp / 'lits_atom')
        if got != ours:
            ref = ours.splitlines()
            atom = got.splitlines()
            for a, b in zip(ref, atom):
                if a != b:
                    sys.exit(f'{mode} literal mismatch: reference {a}, atomcc {b}')
            sys.exit(f'{mode} literal line count differs')
    print(f'literals matched ({len(literals32) + len(literals64) + len(literals128)})')

    arithsrc = tmp / 'arith.c'
    arithsrc.write_text(arith)
    ref = compile_run(os.environ.get('REFERENCE_CC', 'cc'), ['-std=c2x', '-O0'], arithsrc, tmp / 'arith_ref')
    for mode in ('-O0', '-Oz'):
        got = compile_run(sys.argv[1], [mode, '-lc'], arithsrc, tmp / 'arith_atom')
        if got != ref:
            sys.exit(f'{mode} decimal arithmetic mismatch: reference {ref.strip()}, atomcc {got.strip()}')
        print(f'{mode} passed decimal arithmetic differential checks')
