"""Native Linux/glibc header smoke tests (AtomCC produces every test ELF)."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


CASES = {
    "assert": "void check(void) { assert(sizeof(int) == 4); }",
    "complex": "double complex z = I; double (*f)(double complex) = creal;",
    "ctype": "int (*f)(int) = isalpha;",
    "errno": "int f(void) { return EDOM + errno; }",
    "fenv": "int (*f)(fenv_t *) = fegetenv;",
    "float": "static_assert(DBL_MANT_DIG == 53);",
    "inttypes": 'const char *format = "%" PRId64; intmax_t (*f)(intmax_t) = imaxabs;',
    "iso646": "static_assert(1 and not 0);",
    "limits": "static_assert(CHAR_BIT == 8 && LONG_MAX == 9223372036854775807L);",
    "locale": "struct lconv *(*f)(void) = localeconv;",
    "math": "double (*f)(double) = sqrt; float_t x;",
    "setjmp": "jmp_buf state; void f(void) { longjmp(state, 1); }",
    "signal": "volatile sig_atomic_t flag; int (*f)(int) = raise;",
    "stdalign": "alignas(16) int x;",
    "stdarg": "int f(int n, ...) { va_list a,b; va_start(a); va_copy(b,a); "
              "int x=va_arg(b,int); va_end(b); va_end(a); return x; }",
    "stdatomic": "atomic_int x; int f(void) { return atomic_fetch_add(&x, 1); }",
    "stdbit": "static_assert(__STDC_ENDIAN_NATIVE__ == __STDC_ENDIAN_LITTLE__); "
              "unsigned int f(void) { return stdc_count_ones(3u); }",
    "stdbool": "bool x = true;",
    "stdckdint": "bool f(int a, int b, int *p) { return ckd_add(p,a,b); }",
    "stddef": "struct S { int x; }; static_assert(offsetof(struct S,x) == 0); "
              "static_assert(alignof(max_align_t) == 16 && sizeof(max_align_t) == 32);",
    "stdint": "static_assert(INT64_MAX > INT32_MAX); uint64_t x = UINT64_C(42);",
    "stdio": "FILE *(*f)(const char *restrict,const char *restrict) = fopen;",
    "stdlib": "void f(void) { free(malloc(4)); }",
    "stdnoreturn": "noreturn void f(void);",
    "string": "size_t (*f)(const char *) = strlen;",
    "tgmath": "double f(void) { return sqrt(4.0); }",
    "threads": "thrd_t (*f)(void) = thrd_current;",
    "time": "time_t (*f)(time_t *) = time; struct timespec ts;",
    "uchar": "char16_t ch; size_t (*f)(char16_t *restrict,const char *restrict,"
             "size_t,mbstate_t *restrict) = mbrtoc16;",
    "wchar": "size_t (*f)(const wchar_t *) = wcslen;",
    "wctype": "wint_t (*f)(wint_t) = towlower;",
}

OPTIONAL = {"stdbit", "stdckdint", "threads"}


def run(compiler, resource_dir, work):
    hosted = [compiler, "-fhosted"]
    if resource_dir:
        hosted += ["-resource-dir", resource_dir]

    def source(name, body):
        path = work / (name + ".c")
        path.write_text(body)
        return path

    def invoke(args, check=False):
        result = subprocess.run(args, text=True, capture_output=True, timeout=30)
        if check and result.returncode:
            raise RuntimeError(f"{args}: exit {result.returncode}\n{result.stderr}")
        return result

    for header, check in CASES.items():
        if header in OPTIONAL:
            probe = source("availability", f"#if !__has_include(<{header}.h>)\n"
                           "missing_header\n#endif\n")
            result = invoke([*hosted, "-E", probe], check=True)
            if "missing_header" in result.stdout:
                print(f"UNAVAILABLE {header}.h (libc or resource installation)")
                continue
        path = source(header, f"#include <{header}.h>\n{check}\n")
        result = invoke([*hosted, "-c", path, "-o", work / "header.o"])
        if result.returncode:
            raise RuntimeError(f"{header}.h: {result.stderr.strip()}")
        print(f"PASS {header}.h")

    first, second = work / "first", work / "second"
    target = work / "root/usr/include/x86_64-linux-gnu"
    for directory in (first, second, target):
        directory.mkdir(parents=True)
    (first / "chain.h").write_text("""
#pragma once
#if !__has_include_next(<chain.h>)
#error next search entry was lost
#endif
#include_next <chain.h>
enum { first = 2 };
""")
    (first / "alias.h").symlink_to("chain.h")
    (second / "chain.h").write_text("enum { second = 3 };\n")
    (target / "target.h").write_text("enum { target = 37 };\n")
    (work / "local.h").write_text("enum { local = 0 };\n")
    search = source("search", """
#include "local.h"
#include <chain.h>
#include <alias.h>
#include <target.h>
#if !__STDC_HOSTED__ || !defined(__x86_64__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error incorrect target macros
#endif
#if defined(__clang__) || defined(__GNUC__) || !__has_builtin(__builtin_va_arg)
#error incorrect compiler identity or capability
#endif
#if __has_feature(modules) || __has_extension(blocks) || __has_attribute(packed)
#error unsupported features advertised
#endif
#if !__is_identifier(ordinary_name) || __is_identifier(int) || !__has_c_attribute(nodiscard)
#error incorrect identifier or attribute probe
#endif
int main(void) { return first + second + target + local == 42 ? 0 : 1; }
""")
    for version in (9, 19):
        directory = work / f"root/usr/lib/clang/{version}/include"
        directory.mkdir(parents=True)
        (directory / "stddef.h").write_text(f"enum {{ resource = {version} }};\n")
    discovered = source("discovered", """
#include <stddef.h>
static_assert(resource == 19);
""")
    invoke([compiler, "-fhosted", f"--sysroot={work / 'root'}",
            "-c", discovered, "-o", work / "discovered.o"], check=True)
    output = work / "run"
    invoke([*hosted, f"--sysroot={work / 'root'}", "-I", first, "-I", second,
            search, "-o", output], check=True)
    invoke([output], check=True)
    isolated = source("isolated", """
#if __STDC_HOSTED__ || __has_include(<target.h>) || !__has_include(<stddef.h>)
#error freestanding search paths are incorrect
#endif
#include <stddef.h>
static_assert(sizeof(size_t) == 8);
""")
    hidden = source("hidden", """
#if !__STDC_HOSTED__ || __has_include(<target.h>)
#error automatic system directories were not disabled
#endif
#include <stddef.h>
size_t z;
""")
    invoke([compiler, "-fhosted", "-nostdinc", f"--sysroot={work / 'root'}",
            "-c", hidden, "-o", work / "hidden.o"], check=True)
    invoke([compiler, "-fhosted", "-ffreestanding", "-nostdinc",
            f"--sysroot={work / 'root'}", "-c", isolated, "-o", work / "isolated.o"],
           check=True)

    (first / "tgmath.h").write_text("enum { user_tgmath = 1 };\n")
    override = source("override", "#include <tgmath.h>\nstatic_assert(user_tgmath == 1);\n")
    invoke([*hosted, "-I", first, "-c", override, "-o", work / "override.o"], check=True)

    rejected = source("tgmath-invalid", "#include <tgmath.h>\n"
                      "double f(void) { return ceil(1.0i); }\n")
    result = invoke([*hosted, "-c", rejected, "-o", work / "invalid.o"])
    if result.returncode != 1 or "no matching generic type" not in result.stderr:
        raise RuntimeError(f"tgmath real-only overload must reject complex: {result.stderr}")

    fixtures = Path(__file__).parent / "hosted"
    for opt in ("-O0", "-Oz"):
        for files, expected in (
            (["library.c"], "Hello, AtomCC 42\n"),
            (["math.c", "sort.c"], "sorted 3 values\n"),
            (["tgmath.c"], ""),
        ):
            compile_result = invoke([*hosted, opt, "-lm", "-o", output,
                                     *(fixtures / filename for filename in files)])
            if compile_result.returncode:
                raise RuntimeError(compile_result.stderr.strip())
            result = invoke([output])
            if result.returncode or result.stdout != expected:
                raise RuntimeError(f"{files} {opt}: exit {result.returncode}, "
                                   f"output {result.stdout!r}, stderr {result.stderr!r}")
    print("PASS hosted executables, search order and probes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler")
    parser.add_argument("--resource-dir")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="headers-", dir="build") as directory:
        run(os.path.abspath(args.compiler), args.resource_dir, Path(directory))
