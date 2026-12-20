#!/usr/bin/env python3
"""Auxiliary checks using Clang as the ISO C23 reference when available."""
import os
import shutil
import subprocess
import sys
import tempfile

compiler = sys.argv[1]

def resolve_tool(path):
    if os.path.sep in path or (os.name == 'nt' and ':' in path):
        return os.path.abspath(path)
    return shutil.which(path) or path

compiler = resolve_tool(compiler)

ACCEPT_SNIPPETS = [
    'int main(void){ int **p = 0; int * const *q = p; return 0; }',
    'int main(void){ int *p = 0; int * const *q = &p; return 0; }',
    'int main(void){ const int a[2] = {1,2}; typeof_unqual(a) b = {1,2}; b[0] = 3; return b[0]; }',
    'void f(const int (*p)[2]) { typeof_unqual(*p) a = {}; a[0]++; }',
    'int a[]; int a[3]; int main(void){ return sizeof a == 12 ? 42 : 1; }',
    'extern int a[]; extern int a[3]; int a[3]; int main(void){ return sizeof a == 12 ? 42 : 1; }',
    'int a[3]; int a[]; int main(void){ return sizeof a == 12 ? 42 : 1; }',
    'typedef int A[]; A x = {1,2,3}; int main(void){ return sizeof x == 12 ? 42 : 1; }',
    'struct S; extern struct S x; struct S { int a; }; struct S x; int main(void){ return 0; }',
    'struct S; void f(struct S); struct S { int a; }; void f(struct S s) { (void)s.a; }',
    'static int f(void); int f(void) { return 42; } int main(void){ return f(); }',
    'int main(void){ typedef int T; typedef int T; return 0; }',
    'int f(int a[3]); int f(int *a); int main(void){ return 0; }',
    'int f(int (*a)[3]); int f(int (*a)[]); int main(void){ return 0; }',
    'static_assert(1 ? 3 : (1/0));',
    'static_assert(0 ? (1/0) : 4);',
    'static_assert(1 || (1,2));',
    'static_assert((int)3.9 == 3);',
    'enum E { A = 1 ? 3 : (1/0) }; static_assert(A == 3);',
    'constexpr int n = 3; static_assert(n == 3); int a[n]; static_assert(sizeof a == 12);',
    'constexpr int *p = 0;',
    'int main(void){ constexpr int *p = nullptr; return p == nullptr ? 42 : 1; }',
    'int f [[nodiscard]] (void) { return 1; }',
    'struct S { [[maybe_unused]] int x; };',
    'void f(int x [[maybe_unused]]) {}',
    'int main(void){ [[maybe_unused]] L: return 0; }',
    'enum E { A [[deprecated]] = 1 };',
    'int main(void){ _Atomic int x = 0; atomic_thread_fence(memory_order_relaxed); return 0; }',
]

REJECT_SNIPPETS = [
    'int main(void){ int **p = 0; const int * const *q = p; return 0; }',
    'int main(void){ const int **p = 0; int **q = p; return 0; }',
    'int f(int (*restrict p)(void));',
    '_Atomic(const int) x;',
    '_Atomic(int[2]) x;',
    '_Atomic(int[]) x;',
    '_Atomic(_Atomic int) x;',
    '_Atomic(int (void)) x;',
    'int a[]; int main(void){ return sizeof a; }',
    'extern int a[]; int main(void){ return sizeof a; }',
    'int a[2]; int a[3];',
    'int a[]; static int a[3];',
    'static int x; int x;',
    'int f(void); static int f(void);',
    'int f(int x, int x);',
    'typedef int A[3]; typedef int A[];',
    'int main(void){ extern int x; int x; return 0; }',
    'int main(void){ int x; extern int x; return 0; }',
    'int main(void){ extern int f(void); int f; return 0; }',
    'struct S { int a; }; struct S { int a; };',
    'int main(void){ int a[]; return 0; }',
    '_Noreturn int x;',
    'int main(void){ extern int x = 1; return x; }',
    'int main(void){ int a[2] = {1,2,3}; return 0; }',
    'struct S { int a; }; int main(void){ struct S s; return s; }',
    'int f(void)[2];',
    'int main(void){ int x = _Generic(0, int: 1, int: 2); return x; }',
    'int main(void){ int x = _Generic(0, default: 1, default: 2); return x; }',
    'constexpr _BitInt(9) x = 511;',
    'constexpr int n;',
    'int main(void){ return (int[2]){1,2}; }',
    'int x; constexpr int *p = &x;',
    'static_assert((1,2));',
    '[[noreturn]] int x;',
    'struct S { [[noreturn]] int x; };',
    'int x [[noreturn]];',
    'int f(void) [[nodiscard]];',
    'int a[2] [[maybe_unused]];',
    '[[fallthrough]] int x;',
    'int main(void){ [[fallthrough]]; return 0; }',
    '[[deprecated(42)]] int f(void);',
    '[[maybe_unused(1)]] int f(void);',
    '[[nodiscard()]] int f(void);',
    'int main(void){ _Atomic int x = 0; atomic_load_explicit(&x, memory_order_release); return 0; }',
    'int main(void){ _Atomic int x = 0; atomic_store_explicit(&x, 1, memory_order_acquire); return 0; }',
]

RUNTIME_PROGRAMS = [
    r'''
constexpr int N = 3;
int arr[N] = {1, 2, 3};
int len(void) {
    int a[] = {4, 5, 6, 7};
    return sizeof a / sizeof a[0];
}
static int hidden(void) { return 8; }
int main(void) {
    const int ca[2] = {10, 20};
    typeof_unqual(ca) mut = {10, 20};
    mut[1] = 42;
    int *p = arr;
    int * const *pp = &p;
    if ((*pp)[2] + len() + hidden() + mut[1] != 3 + 4 + 8 + 42) return 1;
    if (sizeof arr != 12) return 2;
    return 42;
}
''',
    r'''
int main(void) {
    const int n = 1;
    int a[1 ? 3 : (1 / 0)] = {1, 2, 3};
    int b[sizeof(int[3]) / (int)sizeof(int)];
    constexpr int *p = nullptr;
    constexpr int v = 0 ? (1 / 0) : 7;
    if (sizeof a != 12 || sizeof b != 12 || p != nullptr || v != 7) return 1;
    switch (2L) {
    case 2: return 42;
    default: return 2;
    }
}
''',
    r'''
#include <stdarg.h>
struct CF { float _Complex z; };
struct CD { double _Complex z; };
struct Mix1 { int i; double d; };
struct Mix2 { double d; int i; };
struct Mix3 { char c; float f; };
struct F4 { float a[4]; };
struct CF cf_make(float a, float b) { struct CF r; r.z = a + b * 1.0fi; return r; }
struct CD cd_add(struct CD a, struct CD b) { struct CD r; r.z = a.z + b.z; return r; }
struct Mix1 mix1_make(int i, double d) { struct Mix1 r = {i, d}; return r; }
double mix1_sum(struct Mix1 x) { return x.i + x.d; }
struct Mix2 mix2_make(double d, int i) { struct Mix2 r = {d, i}; return r; }
double mix2_sum(struct Mix2 x) { return x.i + x.d; }
struct Mix3 mix3_make(int c, float f) { struct Mix3 r = {(char)c, f}; return r; }
float mix3_sum(struct Mix3 x) { return x.c + x.f; }
struct F4 f4_make(float a, float b, float c, float d) { struct F4 r = {{a, b, c, d}}; return r; }
float f4_sum(struct F4 x) { return x.a[0] + x.a[1] + x.a[2] + x.a[3]; }
double vararg_sum(int n, ...) {
    va_list ap;
    va_start(ap, n);
    struct CD c = va_arg(ap, struct CD);
    struct Mix1 m = va_arg(ap, struct Mix1);
    struct F4 f = va_arg(ap, struct F4);
    double r = (c.z == 1.5 + 2.5i) + mix1_sum(m) + f4_sum(f);
    va_end(ap);
    return r;
}
int main(void) {
    struct CF cf = cf_make(2.0f, 3.0f);
    if (cf.z != 2.0f + 3.0fi) return 1;
    struct CD a = cd_add((struct CD){1.0 + 2.0i}, (struct CD){3.0 + 4.0i});
    if (a.z != 4.0 + 6.0i) return 2;
    if (mix1_sum(mix1_make(3, 4.5)) != 7.5) return 3;
    if (mix2_sum(mix2_make(5.5, 6)) != 11.5) return 4;
    if (mix3_sum(mix3_make(7, 8.5f)) != 15.5f) return 5;
    if (f4_sum(f4_make(1, 2, 3, 4)) != 10.0f) return 6;
    if (vararg_sum(0, (struct CD){1.5 + 2.5i}, (struct Mix1){3, 4.5},
                   (struct F4){{1, 2, 3, 4}}) != 18.5) return 7;
    return 42;
}
''',
]

def run(cmd, cwd):
    return subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)

def main():
    clang = shutil.which('clang')
    if not clang:
        return 0
    work = tempfile.mkdtemp(prefix='clang-aux-')
    try:
        for i, code in enumerate(ACCEPT_SNIPPETS):
            path = os.path.join(work, 'ok%d.c' % i)
            with open(path, 'w') as f:
                f.write('#include <stdatomic.h>\n' if 'atomic_' in code or 'memory_order' in code else '')
                f.write(code + '\n')
            ref = run([clang, '-std=c23', '-pedantic-errors', '-fsyntax-only', path], work)
            if ref.returncode != 0:
                sys.stderr.write('clang_aux: reference unexpectedly rejects: %s\n%s\n' %
                                 (code, ref.stderr.decode(errors='replace')))
                return 1
            got = run([compiler, '-c', path, '-o', path + '.o'], work)
            if got.returncode != 0:
                sys.stderr.write('clang_aux: compiler rejects valid ISO case: %s\n%s\n' %
                                 (code, got.stderr.decode(errors='replace')))
                return 1
        for i, code in enumerate(REJECT_SNIPPETS):
            path = os.path.join(work, 'bad%d.c' % i)
            with open(path, 'w') as f:
                f.write('#include <stdatomic.h>\n' if 'atomic_' in code or 'memory_order' in code else '')
                f.write(code + '\n')
            ref = run([clang, '-std=c23', '-pedantic-errors',
                       '-Werror=atomic-memory-ordering', '-fsyntax-only', path], work)
            if ref.returncode == 0:
                sys.stderr.write('clang_aux: reference unexpectedly accepts: %s\n' % code)
                return 1
            got = run([compiler, '-c', path, '-o', path + '.o'], work)
            if got.returncode == 0:
                sys.stderr.write('clang_aux: compiler accepts invalid case: %s\n' % code)
                return 1
        for i, code in enumerate(RUNTIME_PROGRAMS):
            path = os.path.join(work, 'run%d.c' % i)
            with open(path, 'w') as f:
                f.write(code)
            ref_exe = os.path.join(work, 'ref%d' % i)
            got_exe = os.path.join(work, 'got%d' % i)
            ref = run([clang, '-std=c23', '-Wno-pedantic', path, '-o', ref_exe], work)
            if ref.returncode != 0:
                sys.stderr.write('clang_aux: cannot build reference runtime case %d\n%s\n' %
                                 (i, ref.stderr.decode(errors='replace')))
                return 1
            got = run([compiler, path, '-o', got_exe], work)
            if got.returncode != 0:
                sys.stderr.write('clang_aux: cannot build runtime case %d\n%s\n' %
                                 (i, got.stderr.decode(errors='replace')))
                return 1
            r1 = run([ref_exe], work)
            r2 = run([got_exe], work)
            if r1.returncode != 42 or r2.returncode != 42:
                sys.stderr.write('clang_aux: runtime mismatch case %d: clang=%d atomcc=%d\n' %
                                 (i, r1.returncode, r2.returncode))
                return 1
        return 0
    finally:
        shutil.rmtree(work, ignore_errors=True)

if __name__ == '__main__':
    sys.exit(main())
