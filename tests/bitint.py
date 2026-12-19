"""Compare all supported _BitInt widths with a C23 host compiler."""
import os
import random
import subprocess
import sys
import tempfile
from pathlib import Path

rng = random.Random(23)
expressions = [
    "sizeof(U)", "alignof(U)", "a+b", "a-b", "a*b", "a/b", "a%b", "~a",
    "a^b", "a+s", "s/b", "s>b", "s==b", "s<x", "a>x", "a+x", "s+x", "a+1",
    "a<<(N-1)", "b>>(N-1)", "(S)a", "(U)s", "(unsigned int)s", "(U)(a+10)",
    "++a", "--b", "a+=b", "b^=a",
]


def run(compiler, *args):
    subprocess.run([compiler, *args, source, "-o", binary], check=True)
    return subprocess.check_output([binary]).splitlines()


with tempfile.TemporaryDirectory() as work:
    source = Path(work) / "bit.c"
    binary = Path(work) / "bit"
    for start in range(1, 65, 8):
        with source.open("w") as out:
            print('int printf(char *, ...); int main(void){', file=out)
            for n in range(start, start + 8):
                a, b = rng.getrandbits(n), rng.getrandbits(n) | 1
                print(f'{{typedef unsigned _BitInt({n}) U; typedef _BitInt({max(2,n)}) S;', file=out)
                print(f'U a={a}ull,b={b}ull; S s=-1; unsigned int x=5;', file=out)
                for expr in expressions:
                    value = expr.replace("N", str(n))
                    print(f'printf("%llu\\n",(unsigned long long)({value}));', file=out)
                print("}", file=out)
            print("return 0;}", file=out)
        expected = run(os.getenv("REFERENCE_CC", "cc"), "-std=c2x")
        for mode in ("-O0", "-Oz"):
            actual = run(sys.argv[1], "-lc", mode)
            if len(expected) != len(actual):
                raise SystemExit("Unexpected output length")
            for i, (x, y) in enumerate(zip(expected, actual)):
                if x != y:
                    width, op = divmod(i, len(expressions))
                    raise SystemExit(f"{mode} width {start+width} {expressions[op]} expected {x}, got {y}")
print(f"Matched {64 * len(expressions)} results per mode")
