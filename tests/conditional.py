"""Compare conditional expression types and values with the host C compiler."""
import itertools
import os
import subprocess
import sys
import tempfile
from pathlib import Path

values = ['-3', '7U', '-4L', '5UL', '0.25f', '-0.5', '1.125L']
cases = [f'({t}?{a}:{b})' for t, a, b in itertools.product(
    ['0', '1', 'x', '!x'], values, values)]


def run(*cmd):
    subprocess.run([*cmd, src, '-o', exe], check=True)
    lines = subprocess.check_output([exe]).splitlines()
    if len(lines) != len(cases):
        sys.exit(f'{cmd} printed {len(lines)} lines, expected {len(cases)}')
    return lines


with tempfile.TemporaryDirectory() as tmp:
    src, exe = Path(tmp)/'conditional.c', Path(tmp)/'conditional'
    with src.open('w') as f:
        print('int printf(char *,...); int main(void){ int x=0;', file=f)
        print('#define TYPE(v) _Generic((v), int:1, unsigned:2, long:3, unsigned long:4,'
              'float:5, double:6, long double:7)', file=f)
        for expr in cases:
            print(f'printf("%La %lu %d\\n",(long double){expr},sizeof{expr},TYPE({expr}));', file=f)
        print('return 0;}', file=f)
    ref = run(os.environ.get('REFERENCE_CC', 'cc'))
    for mode in ('-O0', '-Oz'):
        for case, x, y in zip(cases, ref, run(sys.argv[1], mode, '-lc')):
            if x != y:
                sys.exit(f'{mode} {case} expected {x}, got {y}')
        print(f'{mode} passed {len(cases)} conditional expressions')
