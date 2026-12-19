"""Differential checks for complex arithmetic against the host compiler."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

SOURCE = r'''#include <complex.h>
int printf(const char *, ...);
union D { double f; unsigned long u; };
union F { float f; unsigned int u; };
union L { long double f; unsigned long w[2]; };
unsigned long state = 0x123456789abcdefUL;
unsigned long rnd(void) { state = state * 6364136223846793005UL + 1442695040888963407UL; return state; }
double canon_d(double x) { union D v; v.f = x; if (v.u != v.u) return 0.0; return v.f; }
float canon_f(float x) { union F v; v.f = x; if (v.u != v.u) return 0.0F; return v.f; }
long double canon_l(long double x) { if (x != x) return 0.0L; return x; }
double rand_d(void) {
    unsigned long x = rnd();
    union D v;
    v.u = (x & 0x800fffffffffffffUL) | ((((x >> 12) & 0x7ffUL) % 1900 + 60) << 52);
    return v.f;
}
float rand_f(void) {
    unsigned long x = rnd();
    union F v;
    v.u = ((unsigned int)x & 0x807fffffU) | (((((unsigned int)(x >> 10) & 0xffU) % 220) + 15) << 23);
    return v.f;
}
long double rand_l(void) {
    unsigned long x = rnd(), y = rnd();
    union L v;
    v.w[0] = (y & 0x7fffffffffffffffUL) | 0x8000000000000000UL;
    v.w[1] = (x & 0x8000UL) | ((((x >> 15) & 0x7ffeUL) % 30000) + 1000);
    return v.f;
}
unsigned long mix(unsigned long h, unsigned long v) { return (h ^ v) * 1099511628211UL; }
int main(void) {
    unsigned long hm_d = 1469598103934665603UL, hq_d = hm_d, hm_f = hm_d, hq_f = hm_d, hm_l = hm_d, hq_l = hm_d;
    int i = 0;
    while (i < 1500) {
        volatile double _Complex ad = __builtin_complex(rand_d(), rand_d());
        volatile double _Complex bd = __builtin_complex(rand_d(), rand_d());
        double _Complex md = ad * bd, qd = ad / bd;
        union D t;
        t.f = canon_d(creal(md)); hm_d = mix(hm_d, t.u); t.f = canon_d(cimag(md)); hm_d = mix(hm_d, t.u);
        t.f = canon_d(creal(qd)); hq_d = mix(hq_d, t.u); t.f = canon_d(cimag(qd)); hq_d = mix(hq_d, t.u);
        volatile float _Complex af = __builtin_complex(rand_f(), rand_f());
        volatile float _Complex bf = __builtin_complex(rand_f(), rand_f());
        float _Complex mf = af * bf, qf = af / bf;
        union F u;
        u.f = canon_f(crealf(mf)); hm_f = mix(hm_f, u.u); u.f = canon_f(cimagf(mf)); hm_f = mix(hm_f, u.u);
        u.f = canon_f(crealf(qf)); hq_f = mix(hq_f, u.u); u.f = canon_f(cimagf(qf)); hq_f = mix(hq_f, u.u);
        volatile long double _Complex al = __builtin_complex(rand_l(), rand_l());
        volatile long double _Complex bl = __builtin_complex(rand_l(), rand_l());
        long double _Complex ml = al * bl, ql = al / bl;
        union L z;
        z.f = canon_l(creall(ml)); hm_l = mix(hm_l, z.w[0]); hm_l = mix(hm_l, z.w[1]);
        z.f = canon_l(cimagl(ml)); hm_l = mix(hm_l, z.w[0]); hm_l = mix(hm_l, z.w[1]);
        z.f = canon_l(creall(ql)); hq_l = mix(hq_l, z.w[0]); hq_l = mix(hq_l, z.w[1]);
        z.f = canon_l(cimagl(ql)); hq_l = mix(hq_l, z.w[0]); hq_l = mix(hq_l, z.w[1]);
        i++;
    }
    double zero = 0.0, inf = 1.0 / zero, nan = zero / zero;
    double vals[9] = {0.0, -0.0, 1.0, -1.0, 2.0, inf, -inf, nan, -nan};
    unsigned long hs = hm_d;
    for (i = 0; i < 9; i++) {
        int j = 0;
        while (j < 9) {
            volatile double _Complex a = __builtin_complex(vals[i], vals[j]);
            volatile double _Complex b = __builtin_complex(vals[j], vals[i]);
            double _Complex s = a + b, m = a * b, q = a / b;
            int eq = a == b, ne = a != b;
            union D t;
            t.f = canon_d(creal(s)); hs = mix(hs, t.u); t.f = canon_d(cimag(s)); hs = mix(hs, t.u);
            t.f = canon_d(creal(m)); hs = mix(hs, t.u); t.f = canon_d(cimag(m)); hs = mix(hs, t.u);
            t.f = canon_d(creal(q)); hs = mix(hs, t.u); t.f = canon_d(cimag(q)); hs = mix(hs, t.u);
            hs = mix(hs, (unsigned long)eq * 2 + (unsigned long)ne);
            j++;
        }
    }
    printf("%lx %lx %x %x %lx %lx %lx\n", hm_d, hq_d, (unsigned int)hm_f, (unsigned int)hq_f, hm_l, hq_l, hs);
    return 0;
}
'''


def run(*cmd):
    subprocess.run([*cmd, src, '-o', exe], check=True)
    return subprocess.check_output([exe]).decode().strip()


with tempfile.TemporaryDirectory() as tmp:
    src, exe = Path(tmp) / 'cx.c', Path(tmp) / 'cx'
    src.write_text(SOURCE)
    ref = run(os.environ.get('REFERENCE_CC', 'cc'), '-std=c2x', '-O0', '-lm')
    for mode in ('-O0', '-Oz'):
        got = run(sys.argv[1], mode, '-lc')
        if got != ref:
            sys.exit(f'{mode} mismatch:\nreference: {ref}\natomcc:    {got}')
        print(f'{mode} passed complex differential checks')
