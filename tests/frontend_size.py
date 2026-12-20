"""Attribute AtomCC's size using a temporary symbol-bearing ET_REL build."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile


def report(compiler, seed, includes):
    with tempfile.TemporaryDirectory(prefix='frontend-size-', dir='build') as work:
        obj = Path(work) / 'atomcc.o'
        subprocess.run([compiler, '-Oz', '-c', *('-I' + d for d in includes),
                        seed, '-o', obj], check=True)
        sections = subprocess.check_output(['size', '-A', obj], text=True)
        print(f'Native executable: {Path(compiler).stat().st_size} bytes')
        print(sections, end='')
        code_size = int(re.search(r'^\.text\s+(\d+)', sections, re.MULTILINE)[1])
        symbols = subprocess.check_output(['nm', '-n', obj], text=True)
        code = [(int(address, 16), name) for address, name in re.findall(
            r'^([0-9a-f]+) [Tt] (\S+)$', symbols, re.MULTILINE)]
        # ET_REL function symbols do not carry sizes. Next-symbol distances
        # include any inter-function padding.
        sizes = [(end - start, name) for (start, name), (end, _) in
                 zip(code, code[1:] + [(code_size, '')])]
        symbols = subprocess.check_output(['nm', '-S', obj], text=True)
        data = [(int(size, 16), name) for size, name in re.findall(
            r'^[0-9a-f]+ ([0-9a-f]+) [DdRr] (\S+)$', symbols, re.MULTILINE)]
        for title, entries in [('Code spans', sizes), ('Named initialized data', data)]:
            print(title)
            for size, name in sorted(entries, reverse=True)[:15]:
                print(f'{size:6d}  {name}')
        print(f'{sum(size for size, _ in data)} bytes of initialized data have named symbols')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('compiler')
    parser.add_argument('seed', nargs='?', default='build/seed.c')
    parser.add_argument('-I', dest='include', action='append')
    args = parser.parse_args()
    report(args.compiler, args.seed, args.include or ['src'])
