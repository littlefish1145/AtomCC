#!/usr/bin/env python3
"""Regression checks for the conformance task areas."""
import os
import shutil
import subprocess
import sys
import tempfile

compiler = sys.argv[1]
if os.path.sep in compiler:
    compiler = os.path.abspath(compiler)
else:
    compiler = shutil.which(compiler) or compiler

work = tempfile.mkdtemp(prefix='tasks-')

def write(name, text):
    path = os.path.join(work, name)
    with open(path, 'w') as f:
        f.write(text)
    return path

def run(cmd):
    return subprocess.run(cmd, cwd=work, stdout=subprocess.PIPE, stderr=subprocess.PIPE)

def fail(message, detail=b''):
    sys.stderr.write('tasks: ' + message + '\n')
    if detail:
        sys.stderr.write(detail.decode(errors='replace') + '\n')
    raise SystemExit(1)

def compile_run(name, code, modes=('-O0', '-Oz'), libc=False):
    src = write(name + '.c', code)
    for mode in modes:
        exe = os.path.join(work, name + mode.replace('-', '_'))
        cmd = [compiler, mode] + (['-lc'] if libc else []) + [src, '-o', exe]
        r = run(cmd)
        if r.returncode != 0:
            fail('compile failed %s %s' % (name, mode), r.stderr)
        r = run([exe])
        if r.returncode != 42:
            fail('runtime failed %s %s: %d' % (name, mode, r.returncode))

def reject(name, code, message=None):
    src = write(name + '.c', code)
    out = os.path.join(work, name + '.o')
    r = run([compiler, '-c', src, '-o', out])
    if r.returncode == 0:
        fail('invalid case accepted: ' + name)
    if message and message.encode() not in r.stderr:
        fail('missing diagnostic for %s: %s' % (name, message), r.stderr)

def accept(name, code):
    src = write(name + '.c', code)
    out = os.path.join(work, name + '.o')
    r = run([compiler, '-c', src, '-o', out])
    if r.returncode != 0:
        fail('valid case rejected: ' + name, r.stderr)

def main():
    # Minimum translation limits.
    n = 127
    params = ','.join('long a%d' % i for i in range(n))
    expr = '+'.join('a%d' % i for i in range(n))
    args = ','.join(str(i + 1) for i in range(n))
    compile_run('limits_args',
        'long f(%s){return %s;}\n'
        'int main(void){return f(%s)==%d?42:1;}\n' %
        (params, expr, args, n * (n + 1) // 2))
    lines = ['#define M%d %d' % (i, i) for i in range(4095)]
    checks = '+'.join('(M%d==%d)' % (i, i) for i in range(0, 4095, 100))
    count = len(range(0, 4095, 100))
    lines.append('int main(void){return %s==%d?42:1;}' % (checks, count))
    compile_run('limits_macros', '\n'.join(lines) + '\n', modes=('-O0',))
    nested = 'int main(void){int x=0;\n' + '{\n' * 127 + 'x=42;\n' + '}\n' * 127 + 'return x;}\n'
    compile_run('limits_blocks', nested, modes=('-O0',))
    parens = 'int main(void){return ' + '(' * 127 + '42' + ')' * 127 + ';}\n'
    compile_run('limits_parens', parens, modes=('-Oz',))
    locals_code = '\n'.join('int v%d=%d;' % (i, i) for i in range(511))
    compile_run('limits_locals',
        'int main(void){%s\nreturn v510==510?42:1;}\n' % locals_code, modes=('-Oz',))
    externs = '\n'.join('extern int g%d;' % i for i in range(4095))
    compile_run('limits_externs', externs + '\nint main(void){return 42;}\n', modes=('-O0',))

    # Qualifiers, declarations and constant expressions.
    compile_run('quals_arrays',
        'typedef int Row[2];\n'
        'int main(void){const Row r={1,2}; typeof_unqual(r) u={3,4};\n'
        'u[1]=42; const int a[2]={5,6}; typeof_unqual(a) b={0,0}; b[0]=42;\n'
        'int *p=0; int * const *q=&p; return u[1]==42&&b[0]==42&&q?42:1;}\n')
    compile_run('decls_composite',
        'extern int a[]; int a[3]; int a[];\n'
        'int x[]; int x[2];\n'
        'struct S; extern struct S s; struct S {int v;}; struct S s={40};\n'
        'static int f(void); int f(void){return 2;}\n'
        'int main(void){int arr[]={1,2,3}; if(sizeof a!=12||sizeof x!=8) return 1;\n'
        'if(s.v+f()+arr[2]!=45) return 2; return 42;}\n')
    compile_run('const_expr',
        'static_assert((1?3:(1/0))==3);\n'
        'static_assert((0?(1/0):4)==4);\n'
        'enum E { A = 1 ? 3 : (1/0) };\n'
        'int main(void){int a[1?3:(1/0)]={1,2,3}; constexpr int *p=nullptr;\n'
        'if(sizeof a!=12||A!=3||p!=nullptr) return 1;\n'
        'switch(1L){case 1L:return 42;default:return 1;}}\n')
    reject('qual_pointer_nested', 'int main(void){int **p=0; const int **q=p; return 0;}',
           'incompatible object pointer conversion')
    reject('qual_atomic_qualified', '_Atomic(const int) x;', 'invalid atomic type')
    reject('decl_incomplete_inner', 'int a[2][] = {{1}};', 'incomplete inner array')
    reject('const_expr_comma', 'static_assert((1,2));', 'constant expression')

    # Standard attributes.
    accept('attrs_positions',
        'int f [[nodiscard]] (void);\n'
        'struct S { [[maybe_unused]] int a; int b [[deprecated]]; };\n'
        'enum E { A [[maybe_unused]] = 1 };\n'
        'int main(void){[[maybe_unused]] L: return A;}\n')
    reject('attrs_noreturn_object', '[[noreturn]] int x;', 'noreturn')
    reject('attrs_trailing_function', 'int f(void) [[nodiscard]];', 'attribute')
    reject('attrs_args', '[[deprecated(42)]] int f(void);', 'attribute argument')
    reject('attrs_statement', 'int main(void){[[maybe_unused]]; return 0;}', 'statement')

    # Atomics: non-lock-free objects and memory orders.
    compile_run('atomics_big',
        '#include <stdatomic.h>\n'
        'struct Big { long a,b,c; };\n'
        'int main(void){_Atomic struct Big s; struct Big v={1,2,3};\n'
        'atomic_init(&s,v); struct Big r=atomic_load(&s);\n'
        'if(r.a!=1||r.b!=2||r.c!=3||atomic_is_lock_free(&s)!=0) return 1;\n'
        'struct Big w={4,5,6}, old=atomic_exchange_explicit(&s,w,memory_order_acq_rel);\n'
        'if(old.a!=1||old.c!=3) return 2;\n'
        'struct Big e={4,5,6}, d={7,8,9};\n'
        'if(!atomic_compare_exchange_strong(&s,&e,d)) return 3;\n'
        'e.a=99; if(atomic_compare_exchange_weak(&s,&e,v)) return 4;\n'
        'if(e.a!=7||e.b!=8||e.c!=9) return 5;\n'
        '_Atomic long double ld; long double lv=3.25L; atomic_init(&ld,lv);\n'
        'if(atomic_load(&ld)!=3.25L) return 6;\n'
        '_Atomic _Decimal64 dd; _Decimal64 dv=1.5dd; atomic_store(&dd,dv);\n'
        'if(atomic_load(&dd)!=1.5dd) return 7;\n'
        'atomic_int x=1; atomic_store_explicit(&x,2,memory_order_release);\n'
        'if(atomic_load_explicit(&x,memory_order_acquire)!=2) return 8;\n'
        'if(atomic_fetch_add_explicit(&x,3,memory_order_relaxed)!=2) return 9;\n'
        'if(atomic_load(&x)!=5) return 10;\n'
        'atomic_thread_fence(memory_order_acquire);\n'
        'atomic_signal_fence(memory_order_relaxed);\n'
        'atomic_flag fl=ATOMIC_FLAG_INIT;\n'
        'if(atomic_flag_test_and_set_explicit(&fl,memory_order_relaxed)) return 11;\n'
        'atomic_flag_clear_explicit(&fl,memory_order_release);\n'
        'if(atomic_flag_test_and_set(&fl)) return 12;\n'
        'return 42;}\n')
    reject('atomic_load_order',
           '#include <stdatomic.h>\nvoid f(void){atomic_int x=0;atomic_load_explicit(&x,memory_order_release);}',
           'memory order')
    reject('atomic_store_order',
           '#include <stdatomic.h>\nvoid f(void){atomic_int x=0;atomic_store_explicit(&x,1,memory_order_acquire);}',
           'memory order')
    reject('atomic_cmpxchg_order',
           '#include <stdatomic.h>\nvoid f(void){atomic_int x=0,e=0;atomic_compare_exchange_strong_explicit(&x,&e,1,memory_order_relaxed,memory_order_release);}',
           'memory order')

    # Complex aggregate ABI with mixed classes and varargs.
    compile_run('abi_complex_aggregates', r'''
#include <stdarg.h>
struct CF { float _Complex z; };
struct CD { double _Complex z; };
struct Mix1 { int i; double d; };
struct Mix2 { double d; int i; };
struct Mix3 { char c; float f; };
struct Mix4 { int i; float _Complex z; };
struct F4 { float a[4]; };
struct CF cf_make(float a, float b) { struct CF r; r.z = a + b * 1.0fi; return r; }
struct CD cd_add(struct CD a, struct CD b) { struct CD r; r.z = a.z + b.z; return r; }
struct Mix1 mix1_make(int i, double d) { struct Mix1 r = {i, d}; return r; }
double mix1_sum(struct Mix1 x) { return x.i + x.d; }
struct Mix2 mix2_make(double d, int i) { struct Mix2 r = {d, i}; return r; }
double mix2_sum(struct Mix2 x) { return x.i + x.d; }
struct Mix3 mix3_make(int c, float f) { struct Mix3 r = {(char)c, f}; return r; }
float mix3_sum(struct Mix3 x) { return x.c + x.f; }
struct Mix4 mix4_make(int i, float a, float b) { struct Mix4 r; r.i=i; r.z=a+b*1.0fi; return r; }
int mix4_ok(struct Mix4 x) { return x.i == 9 && x.z == 1.5f + 2.5fi; }
struct F4 f4_make(float a, float b, float c, float d) { struct F4 r = {{a,b,c,d}}; return r; }
float f4_sum(struct F4 x) { return x.a[0]+x.a[1]+x.a[2]+x.a[3]; }
double varargs(int n, ...) {
    va_list ap; va_start(ap, n);
    struct CD c = va_arg(ap, struct CD);
    struct Mix2 m = va_arg(ap, struct Mix2);
    struct CF cf = va_arg(ap, struct CF);
    va_end(ap);
    return (c.z == 4.0 + 6.0i) + mix2_sum(m) + (cf.z == 7.0f + 8.0fi) * 10;
}
int main(void) {
    struct CF cf = cf_make(2.0f, 3.0f);
    if (cf.z != 2.0f + 3.0fi) return 1;
    struct CD a = cd_add((struct CD){1.0 + 2.0i}, (struct CD){3.0 + 4.0i});
    if (a.z != 4.0 + 6.0i) return 2;
    if (mix1_sum(mix1_make(3, 4.5)) != 7.5) return 3;
    if (mix2_sum(mix2_make(5.5, 6)) != 11.5) return 4;
    if (mix3_sum(mix3_make(7, 8.5f)) != 15.5f) return 5;
    if (!mix4_ok(mix4_make(9, 1.5f, 2.5f))) return 6;
    if (f4_sum(f4_make(1,2,3,4)) != 10.0f) return 7;
    if (varargs(0, (struct CD){4.0+6.0i}, (struct Mix2){5.5,6},
                (struct CF){7.0f+8.0fi}) != 22.5) return 8;
    return 42;
}
''')

    # Decimal floating environment exceptions.
    if os.path.exists('/lib64/ld-linux-x86-64.so.2'):
        compile_run('decimal_fenv', r'''
#include <fenv.h>
int main(void) {
    _Decimal64 one = 1.0dd, three = 3.0dd, zero = 0.0dd;
    _Decimal64 maxv = 9.9e384dd;
    feclearexcept(FE_ALL_EXCEPT);
    _Decimal64 r = one / three;
    if (r <= 0.0dd) return 1;
    int e = fetestexcept(FE_ALL_EXCEPT);
    if (!(e & FE_INEXACT) || (e & (FE_INVALID|FE_DIVBYZERO|FE_OVERFLOW|FE_UNDERFLOW)))
        return 2;
    feclearexcept(FE_ALL_EXCEPT);
    _Decimal64 inf = one / zero;
    if (!(fetestexcept(FE_ALL_EXCEPT) & FE_DIVBYZERO)) return 3;
    feclearexcept(FE_ALL_EXCEPT);
    _Decimal64 nan = zero / zero;
    if (!(fetestexcept(FE_ALL_EXCEPT) & FE_INVALID)) return 4;
    feclearexcept(FE_ALL_EXCEPT);
    _Decimal64 ov = maxv * 10.0dd;
    e = fetestexcept(FE_ALL_EXCEPT);
    if (!(e & FE_OVERFLOW) || !(e & FE_INEXACT) || ov <= maxv) return 5;
    feclearexcept(FE_ALL_EXCEPT);
    _Decimal32 tiny = 1.0e-101df;
    _Decimal32 small = tiny / 10.0df;
    e = fetestexcept(FE_ALL_EXCEPT);
    if (!(e & FE_UNDERFLOW) || !(e & FE_INEXACT) || small != 0.0df) return 6;
    feclearexcept(FE_ALL_EXCEPT);
    _Decimal64 exact = one + 2.0dd;
    if (fetestexcept(FE_ALL_EXCEPT) != 0 || exact != 3.0dd) return 7;
    feclearexcept(FE_ALL_EXCEPT);
    _Decimal64 bad = inf + (-inf);
    if (!(fetestexcept(FE_ALL_EXCEPT) & FE_INVALID)) return 8;
    fesetround(FE_DOWNWARD);
    _Decimal64 rn = one / three;
    fesetround(FE_UPWARD);
    _Decimal64 ru = one / three;
    fesetround(FE_TOWARDZERO);
    _Decimal64 rz = one / three;
    if (!(rn < ru && rz <= ru) || rn > rz) return 9;
    fesetround(FE_TONEAREST);
    return 42;
}
''', libc=True)
        compile_run('atomic_threads', r'''
#include <stdatomic.h>
struct Big { long a, b, pad[2]; };
int pthread_create(unsigned long *, const void *, void *(*)(void *), void *);
int pthread_join(unsigned long, void **);
_Atomic struct Big counter;
void *worker(void *arg) {
    long id = (long)arg;
    int i = 0;
    while (i < 2000) {
        struct Big old = atomic_load(&counter);
        struct Big next = old;
        next.a = old.a + 1;
        next.b = old.b + id;
        while (!atomic_compare_exchange_weak(&counter, &old, next)) {
            next.a = old.a + 1;
            next.b = old.b + id;
        }
        i = i + 1;
    }
    return (void *)0;
}
int main(void) {
    unsigned long th[4];
    for (long i = 0; i < 4; i++)
        if (pthread_create(&th[i], (void *)0, worker, (void *)i) != 0) return 1;
    for (long i = 0; i < 4; i++) {
        void *r = (void *)0;
        if (pthread_join(th[i], &r) != 0 || r) return 2;
    }
    struct Big v = atomic_load(&counter);
    if (v.a != 8000 || v.b != 2000L * 6) return 3;
    return 42;
}
''', libc=True)
    return 0

if __name__ == '__main__':
    try:
        sys.exit(main())
    finally:
        shutil.rmtree(work, ignore_errors=True)
