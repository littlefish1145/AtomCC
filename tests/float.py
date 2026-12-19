"""Compare rounded literals through glibc's hexadecimal output."""
import os
import random
import subprocess
import sys
import tempfile
from pathlib import Path

r = random.Random(23)
nums = [
    '0.0L', '-0.0L', '0.1L', '0x1.fffffffffffffffep16383L',
    '0x1p-16445L', '0x1p-16446L', '0x1.8p-16446L',
    '3.64519953188247460253e-4951L', '3.36210314311209350626e-4932L',
    '1.18973149535723176502e4932L', '0x1.ffffffffffffffffp0L',
    '0.0', '-0.0', '0.1', '0x1.fffffffffffffp1023', '0x1.0p-1074',
    '0x1p-1075', '0x1.8p-1075', '4.9406564584124654e-324',
    '2.2250738585072014e-308', '1.7976931348623157e308',
    '0x1p-149f', '0x1p-150f', '0x1.fffffep127f', '0x1.000001p0f', '0x1.000003p0f',
]
for _ in range(150):
    nums.append(f'{r.randrange(1,10**18)}e{r.randint(-342,290)}')
    nums.append(f'0x{r.randrange(1,2**50):x}p{r.randint(-1130,970)}')
    nums.append(f'{r.randrange(1,10**9)}e{r.randint(-54,29)}f')


for _ in range(30):
    nums.append(f'{r.randrange(1,10**23)}e{r.randint(-4970,4900)}L')
    nums.append(f'0x{r.randrange(1,2**80):x}p{r.randint(-16530,16290)}L')


def run(*cmd):
    subprocess.run([*cmd, src, '-o', exe], check=True)
    lines = subprocess.check_output([exe]).splitlines()
    if len(lines) != len(nums):
        sys.exit(f'{cmd} printed {len(lines)} lines, expected {len(nums)}')
    return lines


with tempfile.TemporaryDirectory() as tmp:
    src, exe = Path(tmp)/'fp.c', Path(tmp)/'fp'
    with src.open('w') as f:
        print('int printf(char*,...); int main(void){', file=f)
        for num in nums:
            fmt = '%La' if num.endswith('L') else '%a'
            print(f'printf("{fmt}\\n",{num});', file=f)
        print('return 0;}', file=f)
    ref = run(os.environ.get('REFERENCE_CC', 'cc'), '-w')
    for mode in ('-O0', '-Oz'):
        for n, x, y in zip(nums, ref, run(sys.argv[1], mode, '-lc')):
            if x != y:
                sys.exit(f'{mode} {n} expected {x}, got {y}')
        print(f'{mode} passed {len(nums)} floating literals')
