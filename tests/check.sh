#!/bin/sh
set -eu

compiler=$1
work=$(mktemp -d build/check.XXXXXX)
trap 'rm -rf "$work"' EXIT HUP INT TERM

status_is() {
    expected=$1
    shift
    actual=0
    "$@" || actual=$?
    if [ "$actual" -ne "$expected" ]; then
        echo "Expected exit $expected, got $actual from $*" >&2
        exit 1
    fi
}

reject() {
    diagnostic=$1
    shift
    status_is 1 "$compiler" "$@" -o "$work/rejected" 2>"$work/error"
    grep -F "$diagnostic" "$work/error" >/dev/null
    test ! -e "$work/rejected"
}

echo 'inline int x;' >"$work/broken.c"
reject 'function specifier requires a function declaration' "$work/broken.c"
echo '_Noreturn int x;' >"$work/broken.c"
reject 'function specifier requires a function declaration' "$work/broken.c"
echo 'inline int f(void) { static int x; return x++; }' >"$work/broken.c"
reject 'external inline definition uses internal linkage' "$work/broken.c"
echo 'static const int x=42; inline int f(void) { return x; }' >"$work/broken.c"
reject 'external inline definition uses internal linkage' "$work/broken.c"
cat >"$work/inline.c" <<'SRC'
inline int const_local(void) { static const int x = 21; return x; }
extern int const_local(void);
static inline int private_fn(void) { static int x = 20; return x++; }
inline int public_fn(void) { static int x = 1; return x; }
extern int public_fn(void);
int main(void) { return const_local() + private_fn() + public_fn(); }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/inline.c" -o "$work/inline"
    status_is 42 "$work/inline"
done

cat > "$work/conditional.c" <<'SRC'
int external(void);
constexpr int a=1 ? 42 : external();
constexpr int b=0 ? 1/0 : a;
constexpr unsigned c=1 ? -1 : 1U;
constexpr double d=0 ? .5 : 42;
constexpr long double e=1 ? 42 : .5L;
constexpr _Decimal64 f=1 ? 42 : .5dd;
static_assert(a==42 && b==42 && c==4294967295U);
static_assert(d==42 && e==42 && f==42);
static_assert((-0.0 ? 1 : 2)==2);
static_assert((0.0 || .5) && (1.0 && .25f));
static_assert((1 ? (0 ? 3 : 4) : 5)==4);
static_assert((0 ? external() : 2) + (1 ? 3 : external())==5);
static_assert(!-0.0f && !0.0 && !!1.0L);
static_assert((0 ? 3 : 1 ? 4 : 5)==4);
static_assert((1 ? 42 : 1/0)==42);
int calls;
int step(void) { calls++; return 42; }
int main(void) {
    int fixed[1 ? 2 : step()] = {40,2};
    if (fixed[0]+fixed[1]!=42 || calls) return 4;
    int x=1;
    if ((x ? step() : 0.5)!=42 || calls!=1) return 1;
    if ((!x ? step() : 42.0L)!=42 || calls!=1) return 2;
    if ((x ? -1 : 0U)!=4294967295U) return 3;
    return x ? d : 0;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/conditional.c" -o "$work/conditional"
    status_is 42 "$work/conditional"
done
echo 'int f(void); constexpr int n = 1 ? f() : 2;' > "$work/broken.c"
reject 'expected a supported integer constant expression' "$work/broken.c"

cat >"$work/logical-branches.c" <<'SRC'
volatile int calls;
int step(int x) { calls++; return x; }
int main(void) {
    int x = 0;
    if ((step(x) && step(1)) || !(step(2) || step(0))) return 1;
    if (calls != 2) return 2;
    if (step(3) && (step(0) || step(4))) x = 1;
    if (calls != 5 || x != 1) return 3;
    do { x++; } while (x < 4 && step(x));
    if (calls != 7 || (x && 0) || (step(0) || step(7)) != 1) return 4;
    if ((step(x) && (step(0) && step(9))) || (step(0) || (step(0) || step(0)))) return 5;
    if (calls != 14 || !(step(0) || (step(1) && step(2)))) return 6;
    return (step(x) && step(5)) ? 42 : 7;
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/logical-branches.c" -o "$work/logical-branches"
    status_is 42 "$work/logical-branches"
done

echo 'constexpr int n = 0 ? missing : 2;' > "$work/broken.c"
reject 'undeclared object' "$work/broken.c"
echo 'constexpr int n = 0 ? 2 : 1/0;' > "$work/broken.c"
reject 'expected a supported integer constant expression' "$work/broken.c"

# Constant arithmetic must respect the result type, including 64-bit ranks.
for expr in '9223372036854775807L + 1' '(-9223372036854775807L-1) - 1' '9223372036854775807L * 2' '(-9223372036854775807L-1) * -1' '-((_BitInt(9))-256)' '255wb + 1wb' '(-2147483647-1) % -1' '((_BitInt(9))-256) % ((_BitInt(9))-1)'; do
    printf 'constexpr long x = %s;\n' "$expr" >"$work/broken.c"
    reject 'expected a supported integer constant expression' "$work/broken.c"
done
for expr in '9223372036854775807L + 1' '-(-9223372036854775807L-1)' '9223372036854775807L * 2'; do
    printf '#if %s\n#endif\n' "$expr" >"$work/broken.c"
    reject 'invalid arithmetic in #if' "$work/broken.c"
done
cat >"$work/constant-bounds.c" <<'SRC'
constexpr long max = 9223372036854775807L;
constexpr long min = -max-1;
static_assert(min * 1 == min);
static_assert(min / 2 * 2 == min);
static_assert(max + min == -1);
static_assert(-(-2147483649L) == 2147483649L);
static_assert(18446744073709551615UL + 1 == 0);
static_assert(0 && (max + 1) || 1);
static_assert(1 || (max * 2));
#if 0 && (9223372036854775807L + 1)
#error skipped overflow
#endif
int main(void) { return 42; }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/constant-bounds.c" -o "$work/constant-bounds"
    status_is 42 "$work/constant-bounds"
done

# Typedef names and enumeration constants have no linkage.
cat >"$work/types-left.c" <<'SRC'
typedef int Local;
enum Left { TOKEN = 20 };
Local left_type(void) { return TOKEN; }
SRC
cat >"$work/types-right.c" <<'SRC'
typedef long Local;
enum Right { TOKEN = 22 };
int left_type(void);
int main(void) { return left_type() + TOKEN + (sizeof(Local) != 8); }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/types-left.c" "$work/types-right.c" -o "$work/types"
    status_is 42 "$work/types"
done
echo 'int main(void) { return TOKEN; }' >"$work/type-leak.c"
reject 'undeclared object' "$work/types-left.c" "$work/type-leak.c"
echo 'Local x; int main(void) { return 0; }' >"$work/type-leak.c"
reject 'expected a supported type' "$work/types-left.c" "$work/type-leak.c"

# C23 allows compatible definitions of a named type in the same scope.
cat > "$work/repeated-tags.c" <<'SRC'
struct Node { struct Node *next; int x; };
typedef struct Node Node;
struct Node { struct Node *next; int x; };
union Box { long l; int i; };
union Box { long l; int i; };
enum E { A=20, B=A+2 };
enum E { B=22, A=20 };
enum F : unsigned char { C=42 };
enum F : unsigned char { C=42 };
int get(Node a) {
 typedef int Value;
 typedef int Value;
 typedef int (*Callback)(Value);
 typedef int (*Callback)(int);
 struct Node { struct Node *next; int x; };
 struct Node b = a;
 Node *p = &b;
 enum E {A=20,B=22};
 enum E {B=22,A=20};
 return (a.x ? *p : b).x + B;
}
int main(void) { Node a = {0,A}; return get(a); }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/repeated-tags.c" -o "$work/repeated-tags"
    status_is 42 "$work/repeated-tags"
done
for source in \
    'struct T { int x; }; struct T { int y; };' \
    'struct T { int x; }; struct T { const int x; };' \
    'struct T { int a[2]; }; struct T { int a[3]; };' \
    'struct T { unsigned x:2; }; struct T { unsigned x:3; };' \
    'struct T { int x; long y; }; struct T { alignas(8) int x; long y; };' \
    'struct T { struct T *p; int x; }; struct T { struct T *p; long x; };' \
    'union T { int x; long y; }; union T { long y; int x; };'
do
    echo "$source" > "$work/broken.c"
    reject 'incompatible struct or union redefinition' "$work/broken.c"
done
echo 'enum E { A=1, B=2 }; enum E { A=1, B=3 };' > "$work/broken.c"
reject 'duplicate enum definition' "$work/broken.c"
echo 'enum E { A=1, B=1 }; enum E { A=1, A=1 };' > "$work/broken.c"
reject 'duplicate enumerator name' "$work/broken.c"
echo 'int main(void){ struct {int x;} a; struct {int x;} b; a=b; }' > "$work/broken.c"
reject 'incompatible aggregate assignment' "$work/broken.c"

echo 'typedef int Row[]; typedef int Row[3];' > "$work/broken.c"
reject 'conflicting typedef declaration' "$work/broken.c"
echo 'typedef enum E : unsigned { A } E; typedef unsigned E;' > "$work/broken.c"
reject 'conflicting typedef declaration' "$work/broken.c"
echo 'int f(int n){typedef int V[n]; typedef V V; return 0;}' > "$work/broken.c"
reject 'conflicting typedef declaration' "$work/broken.c"

cat >"$work/tag-left.c" <<'SRC'
struct Node { struct Node *next; int value; };
struct Local { int value; };
enum LocalCode { CODE = 20 };
struct Node transfer(struct Node x) { return x; }
int left_layout(void) { return sizeof(struct Local) + CODE; }
SRC
cat >"$work/tag-right.c" <<'SRC'
struct Node { struct Node *next; int value; };
struct Local { long values[2]; };
enum LocalCode { CODE = 18 };
struct Node transfer(struct Node);
int left_layout(void);
int main(void) {
    struct Node n = {nullptr, CODE};
    return transfer(n).value + left_layout() + (sizeof(struct Local) != 16);
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/tag-left.c" "$work/tag-right.c" -o "$work/tags"
    status_is 42 "$work/tags"
    "$compiler" "$mode" "$work/tag-right.c" "$work/tag-left.c" -o "$work/tags"
    status_is 42 "$work/tags"
done
echo 'struct Private { int x; }; int left(void){return 1;}' >"$work/tag-hidden.c"
echo 'struct Private x; int main(void){return 0;}' >"$work/tag-use.c"
reject 'invalid global declaration' "$work/tag-hidden.c" "$work/tag-use.c"
echo 'struct Node { struct Node *next; long value; }; struct Node transfer(struct Node); int main(void){return 0;}' >"$work/tag-use.c"
reject 'conflicting global type' "$work/tag-left.c" "$work/tag-use.c"

cat >"$work/compatible-left.c" <<'SRC'
enum Choice : unsigned int { A = 20, B = 22 };
union Payload { int number; long wide; };
enum Choice pick(enum Choice x) { return x; }
union Payload echo_union(union Payload x) { return x; }
SRC
cat >"$work/compatible-right.c" <<'SRC'
enum Choice : unsigned int { B = 22, A = 20 };
union Payload { long wide; int number; };
enum Choice pick(enum Choice);
union Payload echo_union(union Payload);
int main(void) {
    union Payload x = {.wide = 22};
    return pick(A) + echo_union(x).wide;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/compatible-left.c" "$work/compatible-right.c" -o "$work/compatible"
    status_is 42 "$work/compatible"
    "$compiler" "$mode" "$work/compatible-right.c" "$work/compatible-left.c" -o "$work/compatible"
    status_is 42 "$work/compatible"
done
echo 'enum Choice : unsigned int { A=20, B=23 }; enum Choice pick(enum Choice); int main(void){return 0;}' >"$work/type-conflict.c"
reject 'conflicting global type' "$work/compatible-left.c" "$work/type-conflict.c"
echo 'union Payload { long wide; char number; }; union Payload echo_union(union Payload); int main(void){return 0;}' >"$work/type-conflict.c"
reject 'conflicting global type' "$work/compatible-left.c" "$work/type-conflict.c"

cat >"$work/visible-left.c" <<'SRC'
int shared_value = 40;
int shared_function(void) { return 2; }
SRC
echo 'int main(void){return shared_value;}' >"$work/visible-use.c"
reject 'undeclared object' "$work/visible-left.c" "$work/visible-use.c"
echo 'int main(void){return shared_function();}' >"$work/visible-use.c"
reject 'undeclared object' "$work/visible-left.c" "$work/visible-use.c"
cat >"$work/visible-use.c" <<'SRC'
extern int shared_value;
int shared_function(void);
int main(void) { return shared_value + shared_function(); }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/visible-left.c" "$work/visible-use.c" -o "$work/visible"
    status_is 42 "$work/visible"
    "$compiler" "$mode" "$work/visible-use.c" "$work/visible-left.c" -o "$work/visible"
    status_is 42 "$work/visible"
done

echo 'int f(void){extern int x; return 0;} int main(void){return x;}' >"$work/broken.c"
reject 'undeclared object' "$work/broken.c"
echo 'int main(void){{extern int x;} return x;}' >"$work/broken.c"
reject 'undeclared object' "$work/broken.c"
echo 'int main(void){{int hidden(void);} return hidden();}' >"$work/broken.c"
reject 'undeclared object' "$work/broken.c"
echo 'int main(void){int x; extern int x; return 0;}' >"$work/broken.c"
reject 'conflicting block-scope extern declaration' "$work/broken.c"
cat >"$work/block-extern.c" <<'SRC'
int total(void) {
    extern int value;
    extern int value;
    int add(int);
    int add(int);
    return add(value);
}
int value = 20;
int add(int n) { return n + 2; }
int main(void) {
    int value = 20;
    int result = value;
    {
        extern int value;
        extern int value;
        result += value;
    }
    return result + (total() == 22 ? 2 : 0);
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/block-extern.c" -o "$work/block-extern"
    status_is 42 "$work/block-extern"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/block-extern.c" -o "$work/block-reference"
    status_is 42 "$work/block-reference"
fi

# Exercise the minimum 127 parameters, including the variadic declarator encoding.
awk 'BEGIN {
    for (v=0; v<2; v++) {
        printf "%s %s(", (v ? "double" : "long"), (v ? "many_fp" : "many");
        for (i=1;i<=127;i++) printf "%s%s p%d", (i>1 ? "," : ""), (v ? "double" : "long"), i;
        printf "%s) { return p1+p7+p127; }\n", (v ? ",..." : "");
    }
}' >"$work/arity-lib.c"
awk 'BEGIN {
    for (v=0; v<2; v++) {
        printf "%s %s(", (v ? "double" : "long"), (v ? "many_fp" : "many");
        for (i=1;i<=127;i++) printf "%s%s", (i>1 ? "," : ""), (v ? "double" : "long");
        printf "%s);\n", (v ? ",..." : "");
    }
    print "int main(void) {";
    for (v=0;v<2;v++) {
        printf "if (%s(", (v ? "many_fp" : "many");
        for (i=1;i<=127;i++) printf "%s%d", (i>1 ? "," : ""), (i==1 ? 10 : i==7 ? 12 : i==127 ? 20 : 0);
        printf ") != 42) return %d;\n",v+1;
    }
    print "return 42; }";
}' >"$work/arity-main.c"
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/arity-lib.c" "$work/arity-main.c" -o "$work/arity"
    status_is 42 "$work/arity"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/arity-lib.c" -o "$work/arity-lib.o"
    "${REFERENCE_CC:-cc}" "$work/arity-main.c" "$work/arity-lib.o" -o "$work/arity"
    status_is 42 "$work/arity"
    "$compiler" -c "$work/arity-main.c" -o "$work/arity-main.o"
    "${REFERENCE_CC:-cc}" "$work/arity-lib.c" "$work/arity-main.o" -o "$work/arity"
    status_is 42 "$work/arity"
fi

awk 'BEGIN {
    printf "int oversized(";
    for(i=1;i<=128;i++) printf "%sint p%d",(i>1 ? "," : ""),i;
    print ");";
}' >"$work/broken.c"
reject 'invalid parameter list' "$work/broken.c"
awk 'BEGIN {
    printf "int many(...); int main(void) { return many(";
    for(i=1;i<=128;i++) printf "%s0",(i>1 ? "," : "");
    print "); }";
}' >"$work/broken.c"
reject 'too many arguments' "$work/broken.c"

echo 'int sizes[3] = {40,2,0};' >"$work/bounds-left.c"
echo 'extern int sizes[]; int main(void){return sizeof sizes;}' >"$work/bounds-right.c"
reject 'sizeof requires a complete object type' "$work/bounds-left.c" "$work/bounds-right.c"

cat >"$work/index-data.c" <<'SRC'
volatile long indexed[4] = {1, 2, 3, 4};
char indexed_bss[4];
struct Padded { char pad[140]; struct { signed char value; } inner; };
struct Padded indexed_structs[2] = {{.inner = {-7}}, {.inner = {-3}}};
SRC
cat >"$work/index-user.c" <<'SRC'
extern volatile long indexed[];
extern char indexed_bss[];
struct Row { char a[3]; };
struct Padded { char pad[140]; struct { signed char value; } inner; };
extern struct Padded indexed_structs[2];
long next_index(long *n) { return (*n)++; }
int main(void) {
    struct Row rows[64] = {};
    int small[2] = {11, 22};
    long i = 1;
    long row = next_index(&i);
    long col = next_index(&i);
    rows[row].a[2] = indexed[col];
    indexed_bss[i] = rows[1].a[2];
    volatile long *p = &indexed[0];
    if (i != 3 || p[2] != 3 || indexed_bss[i] != 3 || small[1] != 22)
        return 1;
    if ((i == 3 ? small : (int *)0)[1] != 22 || 1[small] != 22)
        return 2;
    struct Padded local[2] = {};
    struct Padded *alias = indexed_structs;
    local[i - 2].inner.value = indexed_structs[i - 2].inner.value;
    if (local[i - 2].inner.value != -3 || alias[i - 3].inner.value != -7)
        return 3;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/index-data.c" "$work/index-user.c" -o "$work/index"
    status_is 42 "$work/index"
done
if [ -x /lib64/ld-linux-x86-64.so.2 ]; then
    "$compiler" -Oz -lc "$work/index-data.c" "$work/index-user.c" -o "$work/index"
    status_is 42 "$work/index"
fi
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -Oz -c "$work/index-data.c" -o "$work/index-data.o"
    "$compiler" -Oz -c "$work/index-user.c" -o "$work/index-user.o"
    "${REFERENCE_CC:-cc}" "$work/index-data.o" "$work/index-user.o" -o "$work/index"
    status_is 42 "$work/index"
fi

cat >"$work/direct-alu.c" <<'SRC'
volatile long signed_value = 5;
unsigned int high = 0xffffffffu;
_Atomic long counter;
long cells[4];
long *bound = cells + 2;

long left(void) {
    signed_value = -7;
    return 12;
}

int main(void) {
    long n = left() - signed_value;
    unsigned int low = 1;
    long *p = cells + 1;
    counter = 3;
    if (n != 19 || !(low < high) || !(p < bound) || n * counter != 57)
        return 1;
    return 42;
}
SRC
"$compiler" -Oz "$work/direct-alu.c" -o "$work/direct-alu"
status_is 42 "$work/direct-alu"
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -Oz -c "$work/direct-alu.c" -o "$work/direct-alu.o"
    "${REFERENCE_CC:-cc}" "$work/direct-alu.o" -o "$work/direct-alu"
    status_is 42 "$work/direct-alu"
fi

cat >"$work/call-table-callee.c" <<'SRC'
#include <stdarg.h>
long first(long n) { return n + 1; }
long second(long n) { return n + 2; }
long third(int n, ...) {
    va_list ap;
    va_start(ap, n);
    double x = va_arg(ap, double);
    va_end(ap);
    return n + (long)x;
}
SRC
cat >"$work/call-table-main.c" <<'SRC'
long first(long);
long second(long);
long third(int, ...);
#define SIX(f, x) ((f(x)) + (f(x)) + (f(x)) + (f(x)) + (f(x)) + (f(x)))
#define TWELVE(f, x) (SIX(f, x) + SIX(f, x))
#define VAR(x) third(x, 4.0)
int main(int argc, char **argv) {
    long (*callback)(long) = second;
    if (argc != 1 || !argv[0] || callback(5) != 7) return 1;
    if (TWELVE(first, 1) != 24 || TWELVE(second, 2) != 48 ||
        TWELVE(VAR, 3) != 84) return 2;
    return 42;
}
SRC
"$compiler" -Oz "$work/call-table-callee.c" "$work/call-table-main.c" -o "$work/call-table"
status_is 42 "$work/call-table"

cat >"$work/register-tail-argument.c" <<'SRC'
#include <stdarg.h>
struct Pair { long a, b; };
volatile struct Pair values[2] = {{1, 2}, {3, 4}};
long checks;
long change(void) { values[1].b = 9; return ++checks; }
long combine(long a, long b, long c, long d) { return a + 2*b + 3*c + 4*d; }
long take(volatile long *p) { return *p; }
long variadic(int n, ...) {
    va_list ap;
    va_start(ap, n);
    long value = va_arg(ap, long);
    va_end(ap);
    return n + value;
}
int main(void) {
    long i = 1;
    long slots[2] = {7, 8};
    if (combine(change(), 2, 3, values[i].b) != 50) return 1;
    if (take(&values[i].b) != 9 || checks != 1) return 2;
    if (variadic(4, slots[i]) != 12 || combine(1, 2, 3, 0) != 14) return 3;
    return 42;
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/register-tail-argument.c" -o "$work/register-tail-argument"
    status_is 42 "$work/register-tail-argument"
done

echo 'extern int sizes[]; int main(void){return sizes[0]+sizes[1];}' >"$work/bounds-right.c"
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/bounds-left.c" "$work/bounds-right.c" -o "$work/bounds"
    status_is 42 "$work/bounds"
done
cat >"$work/block-bounds.c" <<'SRC'
extern int sizes[];
int test(void) {
    { extern int sizes[3]; if(sizeof sizes != 12) return 1; }
    return sizes[0]+sizes[1];
}
int sizes[3] = {40,2,0};
int main(void) { return test(); }
SRC
"$compiler" "$work/block-bounds.c" -o "$work/bounds"
status_is 42 "$work/bounds"
echo 'extern int sizes[]; int f(void){{extern int sizes[3];} return sizeof sizes;}' >"$work/broken.c"
reject 'sizeof requires a complete object type' "$work/broken.c"
echo 'extern int sizes[3]; int main(void){{extern int sizes[]; return sizeof sizes + 30;}}' >"$work/bounds-right.c"
"$compiler" "$work/bounds-left.c" "$work/bounds-right.c" -o "$work/bounds"
status_is 42 "$work/bounds"

echo 'int a[3]; int (*p)[3] = &a;' >"$work/view-left.c"
echo 'extern int (*p)[]; int main(void){return sizeof *p;}' >"$work/view-right.c"
reject 'sizeof requires a complete object type' "$work/view-left.c" "$work/view-right.c"
echo 'extern int (*p)[]; int f(void){{extern int (*p)[3];} return sizeof *p;}' >"$work/broken.c"
reject 'sizeof requires a complete object type' "$work/broken.c"
cat >"$work/view-right.c" <<'SRC'
extern int (*p)[];
int main(void) {
    extern int (*p)[3];
    extern int (*p)[];
    return sizeof *p + 30;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/view-left.c" "$work/view-right.c" -o "$work/view"
    status_is 42 "$work/view"
done
cat >"$work/view-file.c" <<'SRC'
extern int (*p)[];
extern int (*p)[3];
extern int (*p)[];
int a[3];
int (*p)[3] = &a;
int main(void) { return sizeof *p + 30; }
SRC
"$compiler" "$work/view-file.c" -o "$work/view"
status_is 42 "$work/view"
cat >"$work/view-function.c" <<'SRC'
int identity(int);
int main(void) { int identity(int); int identity(int); return identity(42); }
int identity(int x) { return x; }
SRC
"$compiler" "$work/view-function.c" -o "$work/view"
status_is 42 "$work/view"

cat >"$work/fnview-left.c" <<'SRC'
int data[3] = {40, 2};
int (*rows(void))[3] { return &data; }
SRC
echo 'int (*rows(void))[]; int main(void){return sizeof *rows();}' >"$work/fnview-right.c"
reject 'sizeof requires a complete object type' "$work/fnview-left.c" "$work/fnview-right.c"
echo 'int (*rows(void))[]; int f(void){{int (*rows(void))[3];} return sizeof *rows();}' >"$work/broken.c"
reject 'sizeof requires a complete object type' "$work/broken.c"
cat >"$work/fnview-right.c" <<'SRC'
int (*rows(void))[];
int main(void) {
    int (*rows(void))[3];
    int (*rows(void))[];
    typeof(rows) *fn = &rows;
    if (sizeof *fn() != 12 || sizeof *rows() != 12) return 1;
    return (*rows())[0] + (*fn())[1];
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/fnview-left.c" "$work/fnview-right.c" -o "$work/fnview"
    status_is 42 "$work/fnview"
done
cat >"$work/fnview-file.c" <<'SRC'
int (*rows(void))[];
int (*rows(void))[3];
int (*rows(void))[];
int data[3];
int (*rows(void))[3] { return &data; }
int main(void) { return sizeof *rows() + 30; }
SRC
"$compiler" "$work/fnview-file.c" -o "$work/fnview"
status_is 42 "$work/fnview"

echo 'inline int step(int n) { return n + 1; }' >"$work/inlink.h"
cat >"$work/inlink-left.c" <<'SRC'
#include "inlink.h"
int left(void) { return step(20); }
SRC
cat >"$work/inlink-right.c" <<'SRC'
#include "inlink.h"
int left(void);
int main(void) { return left() + step(20); }
SRC
cat >"$work/inlink-definition.c" <<'SRC'
#include "inlink.h"
extern int step(int);
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/inlink-left.c" "$work/inlink-right.c" "$work/inlink-definition.c" -o "$work/inlink"
    status_is 42 "$work/inlink"
    "$compiler" "$mode" "$work/inlink-definition.c" "$work/inlink-left.c" "$work/inlink-right.c" -o "$work/inlink"
    status_is 42 "$work/inlink"
done
"$compiler" -c "$work/inlink-left.c" -o "$work/inlink-left.o"
if command -v nm >/dev/null; then
    nm "$work/inlink-left.o" | grep -E ' U step$' >/dev/null
fi
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/inlink-right.c" "$work/inlink-definition.c" "$work/inlink-left.o" -o "$work/inlink"
    status_is 42 "$work/inlink"
    "$compiler" -c "$work/inlink-definition.c" -o "$work/inlink-definition.o"
    "${REFERENCE_CC:-cc}" -std=c2x "$work/inlink-left.c" "$work/inlink-right.c" "$work/inlink-definition.o" -o "$work/inlink"
    status_is 42 "$work/inlink"
fi
reject 'undefined function: step' "$work/inlink-left.c" "$work/inlink-right.c"
echo 'int step(int n){return n;} int main(void){return step(42);}' >"$work/inlink-duplicate.c"
reject 'duplicate external function definition' "$work/inlink-definition.c" "$work/inlink-duplicate.c"
echo 'extern inline int explicit_inline(int n){return n;} int main(void){return explicit_inline(42);}' >"$work/inlink-explicit.c"
"$compiler" "$work/inlink-explicit.c" -o "$work/inlink"
status_is 42 "$work/inlink"

cat >"$work/va-array.c" <<'SRC'
#include <stdarg.h>
static_assert(sizeof(va_list)==24 && _Alignof(va_list)==8);
long take_pointer(va_list *p) { return va_arg(*p,long); }
long take_parameter(va_list ap) { return va_arg(ap,long); }
long inspect(int n, ...) {
    va_list ap, cp;
    va_start(ap,n);
    va_copy(cp,ap);
    cp[0] = ap[0];
    if (sizeof ap != 24 || sizeof &ap != 8) return 1;
    if (!_Generic(&ap, va_list *:1, default:0)) return 2;
    if (_Generic(ap, va_list:1, default:0)) return 3;
    long sum = take_pointer(&ap);
    sum += take_parameter(ap);
    if (take_parameter(cp) != 20) return 4;
    va_end(cp);
    va_end(ap);
    return sum;
}
int main(void) { return inspect(2,20L,22L); }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/va-array.c" -o "$work/va-array"
    status_is 42 "$work/va-array"
done
echo '#include <stdarg.h>
void f(void){va_list a,b; a=b;}' >"$work/broken.c"
reject 'assignment requires a modifiable lvalue' "$work/broken.c"
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/va-array.c" -o "$work/va-reference"
    status_is 42 "$work/va-reference"
fi

cat >"$work/mix-lib.c" <<'SRC'
struct Mix { double x; int y; };
struct Reverse { int y; double x; };
struct Pair { float a,b,c; };
struct Mix bump(struct Mix x) { x.x+=1; x.y+=2; return x; }
struct Reverse back(struct Reverse x) { x.x+=1; return x; }
struct Pair floats(struct Pair x) { x.c+=3; return x; }
double exhausted(long a,long b,long c,long d,long e,long f,struct Mix x,double next) { return x.x+x.y+next+a+f; }
double exhausted_fp(double a,double b,double c,double d,double e,double f,double g,double h,struct Mix x,long next) { return x.x+x.y+next+a+h; }
SRC
cat >"$work/mix-main.c" <<'SRC'
struct Mix { double x; int y; };
struct Reverse { int y; double x; };
struct Pair { float a,b,c; };
struct Mix bump(struct Mix);
struct Reverse back(struct Reverse);
struct Pair floats(struct Pair);
double exhausted(long,long,long,long,long,long,struct Mix,double);
double exhausted_fp(double,double,double,double,double,double,double,double,struct Mix,long);
int main(void) {
    struct Mix x={20,20}; x=bump(x);
    if(x.x!=21 || x.y!=22) return 1;
    struct Reverse r={1,2}; r=back(r); if(r.x!=3 || r.y!=1)return 2;
    struct Pair p={1,2,3}; p=floats(p); if(p.a!=1||p.b!=2||p.c!=6)return 3;
    if(exhausted(1,2,3,4,5,6,x,2)!=52)return 4;
    if(exhausted_fp(1,2,3,4,5,6,7,8,x,2)!=54)return 5;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/mix-lib.c" "$work/mix-main.c" -o "$work/mix"
    status_is 42 "$work/mix"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/mix-lib.c" -o "$work/mix-lib.o"
    "${REFERENCE_CC:-cc}" "$work/mix-main.c" "$work/mix-lib.o" -o "$work/mix"
    status_is 42 "$work/mix"
    "$compiler" -c "$work/mix-main.c" -o "$work/mix-main.o"
    "${REFERENCE_CC:-cc}" "$work/mix-lib.c" "$work/mix-main.o" -o "$work/mix"
    status_is 42 "$work/mix"
fi

cat >"$work/vamix-lib.c" <<'SRC'
#include <stdarg.h>
struct Mix { double x; int y; };
struct Reverse { int y; double x; };
struct Pair { float a,b,c; };
long probe(int mode, ...) {
    va_list ap; va_start(ap,mode);
    int i=0;
    if(mode==1) { while(i<5) { (void)va_arg(ap,long); i++; } }
    if(mode==2) { while(i<8) { (void)va_arg(ap,double); i++; } }
    struct Mix m=va_arg(ap,struct Mix);
    long tail;
    if(mode==2) tail=va_arg(ap,long);
    else tail=(long)va_arg(ap,double);
    va_end(ap);
    return (long)m.x+m.y+tail;
}
long pair_probe(int unused,...) {
    va_list ap;va_start(ap,unused);
    struct Pair p=va_arg(ap,struct Pair);
    struct Reverse r=va_arg(ap,struct Reverse);
    va_end(ap);
    return (long)(p.a+p.b+p.c+r.x)+r.y;
}
SRC
cat >"$work/vamix-main.c" <<'SRC'
struct Mix { double x; int y; };
struct Reverse { int y; double x; };
struct Pair { float a,b,c; };
long probe(int,...);
long pair_probe(int,...);
int main(void) {
    struct Mix m={20,20};
    if(probe(0,m,2.0)!=42) return 1;
    if(probe(1,1L,2L,3L,4L,5L,m,2.0)!=42) return 2;
    if(probe(2,1.0,2.0,3.0,4.0,5.0,6.0,7.0,8.0,m,2L)!=42) return 3;
    struct Pair p={1,2,3};
    struct Reverse r={30,6};
    if(pair_probe(0,p,r)!=42)return 4;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/vamix-lib.c" "$work/vamix-main.c" -o "$work/vamix"
    status_is 42 "$work/vamix"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/vamix-lib.c" -o "$work/vamix-lib.o"
    "${REFERENCE_CC:-cc}" "$work/vamix-main.c" "$work/vamix-lib.o" -o "$work/vamix"
    status_is 42 "$work/vamix"
    "$compiler" -c "$work/vamix-main.c" -o "$work/vamix-main.o"
    "${REFERENCE_CC:-cc}" "$work/vamix-lib.c" "$work/vamix-main.o" -o "$work/vamix"
    status_is 42 "$work/vamix"
fi

cat >"$work/x87agg-lib.c" <<'SRC'
#include <stdarg.h>
union Memory { long double real; long integer; };
union Extended { long double a,b; };
struct Zero { float x; int :0; };
union Memory memory_step(union Memory v) { v.real+=1; return v; }
union Extended extended_step(union Extended v) { v.a+=1; return v; }
struct Zero zero_step(struct Zero v) { v.x+=1; return v; }
long read_memory(int n,...) {
    va_list ap; va_start(ap,n);
    union Memory v=va_arg(ap,union Memory);
    long tail=va_arg(ap,long);va_end(ap);
    return (long)v.real+tail;
}
SRC
cat >"$work/x87agg-main.c" <<'SRC'
union Memory { long double real; long integer; };
union Extended { long double a,b; };
struct Zero { float x; int :0; };
union Memory memory_step(union Memory);
union Extended extended_step(union Extended);
struct Zero zero_step(struct Zero);
long read_memory(int,...);
int main(void) {
    union Memory v={.real=40}; v=memory_step(v);
    if(v.real!=41)return 1;
    if(read_memory(1,v,1L)!=42)return 2;
    union Extended x={.a=41};x=extended_step(x);
    if(x.a!=42)return 3;
    struct Zero z={41};z=zero_step(z);
    if(z.x!=42)return 4;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/x87agg-lib.c" "$work/x87agg-main.c" -o "$work/x87agg"
    status_is 42 "$work/x87agg"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/x87agg-lib.c" -o "$work/x87agg-lib.o"
    "${REFERENCE_CC:-cc}" "$work/x87agg-main.c" "$work/x87agg-lib.o" -o "$work/x87agg"
    status_is 42 "$work/x87agg"
    "$compiler" -c "$work/x87agg-main.c" -o "$work/x87agg-main.o"
    "${REFERENCE_CC:-cc}" "$work/x87agg-lib.c" "$work/x87agg-main.o" -o "$work/x87agg"
    status_is 42 "$work/x87agg"
fi

cat >"$work/sseup-lib.c" <<'SRC'
#include <stdarg.h>
struct Wide { _Decimal128 x; };
union Overlap { _Decimal128 x; long integer; };
union Two { _Decimal128 x; double parts[2]; };
struct Wide wide_step(struct Wide v) { v.x+=1.0DL; return v; }
union Overlap overlap_step(union Overlap v) { v.x+=1.0DL; return v; }
union Two two_step(union Two v) { v.x+=1.0DL; return v; }
int take_wide(int mode,...) {
    va_list ap;va_start(ap,mode);
    int i=0;
    if(mode) while(i++<8) (void)va_arg(ap,double);
    struct Wide v=va_arg(ap,struct Wide);
    int tail=va_arg(ap,int);va_end(ap);
    return (int)v.x+tail;
}
SRC
cat >"$work/sseup-main.c" <<'SRC'
struct Wide { _Decimal128 x; };
union Overlap { _Decimal128 x; long integer; };
union Two { _Decimal128 x; double parts[2]; };
struct Wide wide_step(struct Wide);
union Overlap overlap_step(union Overlap);
union Two two_step(union Two);
int take_wide(int,...);
int main(void) {
    struct Wide v={40.0DL}; v=wide_step(v); if(v.x!=41.0DL)return 1;
    union Overlap u={.x=41.0DL};u=overlap_step(u);if(u.x!=42.0DL)return 2;
    union Two t={.x=41.0DL};t=two_step(t);if(t.x!=42.0DL)return 3;
    if(take_wide(0,v,1)!=42)return 4;
    if(take_wide(1,1.0,2.0,3.0,4.0,5.0,6.0,7.0,8.0,v,1)!=42)return 5;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/sseup-lib.c" "$work/sseup-main.c" -o "$work/sseup"
    status_is 42 "$work/sseup"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/sseup-lib.c" -o "$work/sseup-lib.o"
    "${REFERENCE_CC:-cc}" -std=c2x "$work/sseup-main.c" "$work/sseup-lib.o" -o "$work/sseup"
    status_is 42 "$work/sseup"
    "$compiler" -c "$work/sseup-main.c" -o "$work/sseup-main.o"
    "${REFERENCE_CC:-cc}" -std=c2x "$work/sseup-lib.c" "$work/sseup-main.o" -o "$work/sseup"
    status_is 42 "$work/sseup"
fi

cat >"$work/nfc.c" <<'SRC'
int café = 20;
#define 变量 22
int main(void) {
    int q́ = 变量;
    return caf\u00E9 + q\u0301;
}
SRC
"$compiler" "$work/nfc.c" -o "$work/nfc"
status_is 42 "$work/nfc"
for name in 'e\u0301' '\u0301name' '\u0661name' 'a\u200B'; do
    printf 'int %s;\n' "$name" >"$work/broken.c"
    if [ "$name" = 'e\u0301' ]; then
        reject 'identifier is not in Unicode NFC' "$work/broken.c"
    else
        reject 'invalid Unicode identifier character' "$work/broken.c"
    fi
done

cat >"$work/rounding.c" <<'SRC'
#include <fenv.h>
int main(void) {
    volatile float f=1.0f, fh=0x1p-24f;
    volatile double d=1.0, dh=0x1p-53;
    volatile long double x=1.0L, xh=0x1p-64L;
    int modes[4]={FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
    int i=0;
    while(i<4) {
        int mode=modes[i++];
        if(fesetround(mode) || fegetround()!=mode)return 1;
        float fs=f+fh, fn=-f-fh;
        double ds=d+dh, dn=-d-dh;
        long double xs=x+xh, xn=-x-xh;
        if(mode==FE_UPWARD) {
            if(fs!=0x1.000002p0f || ds!=0x1.0000000000001p0 || xs!=0x1.0000000000000002p0L)return 2;
        } else if(fs!=1.0f || ds!=1.0 || xs!=1.0L)return 3;
        if(mode==FE_DOWNWARD) {
            if(fn!=-0x1.000002p0f || dn!=-0x1.0000000000001p0 || xn!=-0x1.0000000000000002p0L)return 4;
        } else if(fn!=-1.0f || dn!=-1.0 || xn!=-1.0L)return 5;
        volatile long double negative=-1.75L;
        if((int)negative!=-1 || fegetround()!=mode)return 6;
        if(fesetround(123)==0 || fegetround()!=mode)return 7;
    }
    if(fesetround(FE_TONEAREST)!=0)return 8;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/rounding.c" -o "$work/rounding"
    status_is 42 "$work/rounding"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x -frounding-math "$work/rounding.c" -lm -o "$work/rounding-reference"
    status_is 42 "$work/rounding-reference"
fi

cat >"$work/environment.c" <<'SRC'
#include <fenv.h>
static_assert(sizeof(fenv_t)==32);
int main(void) {
    fenv_t original, raised, held, current;
    if(fegetenv(&original))return 1;
    if(fesetround(FE_UPWARD) || fegetenv(&raised))return 2;
    if(fesetround(FE_DOWNWARD) || fesetenv(&raised) || fegetround()!=FE_UPWARD)return 3;
    if(feholdexcept(&held) || fegetround()!=FE_UPWARD)return 4;
    if(fesetround(FE_TOWARDZERO) || fesetenv(&held) || fegetround()!=FE_UPWARD)return 5;
    if(fesetenv(FE_DFL_ENV) || fegetround()!=FE_TONEAREST)return 6;
    if(fegetenv(&current) || fesetenv(&original))return 7;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/environment.c" -o "$work/environment"
    status_is 42 "$work/environment"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/environment.c" -lm -o "$work/environment-reference"
    status_is 42 "$work/environment-reference"
fi
echo '#include <fenv.h>
int main(void){const fenv_t e={};return fegetenv(&e);}' >"$work/broken.c"
reject 'floating environment destination is const' "$work/broken.c"
echo '#include <fenv.h>
int main(void){int e;return fesetenv(&e);}' >"$work/broken.c"
reject 'expected a pointer to fenv_t' "$work/broken.c"

cat > "$work/flags.c" <<'SRC'
#include <fenv.h>
#pragma STDC FENV_ACCESS ON
int main(void) {
    fenv_t env;
    femode_t mode;
    fexcept_t flags;
    int all=FE_ALL_EXCEPT;
    if (fesetenv(FE_DFL_ENV) || fetestexcept(all)) return 1;
    if (feraiseexcept(FE_DIVBYZERO|FE_INEXACT)) return 2;
    if (fetestexcept(all)!=(FE_DIVBYZERO|FE_INEXACT)) return 3;
    if (fegetexceptflag(&flags,all)||fetestexceptflag(&flags,FE_INEXACT)!=FE_INEXACT) return 4;
    if (feclearexcept(FE_INEXACT)||fetestexcept(all)!=FE_DIVBYZERO) return 5;
    if (fesetexcept(FE_INVALID)||fetestexcept(all)!=(FE_INVALID|FE_DIVBYZERO)) return 6;
    if (fesetexceptflag(&flags,FE_INVALID|FE_INEXACT)||fetestexcept(all)!=(FE_DIVBYZERO|FE_INEXACT)) return 7;
    if (feholdexcept(&env)||fetestexcept(all)) return 8;
    volatile double d=0, one=1;
    volatile long double x=0, y=1;
    volatile double a=d/d;
    volatile long double b=y/x;
    if (fetestexcept(all)!=(FE_INVALID|FE_DIVBYZERO)) return 9;
    if (feupdateenv(&env)||fetestexcept(all)!=(FE_INVALID|FE_DIVBYZERO|FE_INEXACT)) return 10;
    if (fesetround(FE_UPWARD)||fegetmode(&mode)||fesetmode(FE_DFL_MODE)||fegetround()!=FE_TONEAREST) return 11;
    if (fetestexcept(all)!=(FE_INVALID|FE_DIVBYZERO|FE_INEXACT)) return 12;
    if (feclearexcept(all)||fesetmode(&mode)||fegetround()!=FE_UPWARD||fetestexcept(all)) return 13;
    a=one/d;
    if (fetestexcept(all)!=FE_DIVBYZERO) return 14;
    if (feupdateenv(FE_DFL_ENV)||fegetround()!=FE_TONEAREST||fetestexcept(all)!=FE_DIVBYZERO) return 15;
    if (feclearexcept(all)) return 16;
    volatile double high=0x1.fffffffffffffp1023, low=0x1p-1022;
    a=high*high;
    b=low*low;
    if (fetestexcept(all)!=(FE_OVERFLOW|FE_UNDERFLOW|FE_INEXACT)) return 17;
    return 42;
}
SRC
cat > "$work/fmatrix.c" <<'SRC'
#include <fenv.h>
int main(void) {
 int all=FE_ALL_EXCEPT;
 fexcept_t f;
 for(int a=0;a<=all;a++) if(!(a&~all)) {
    if(feclearexcept(all)||fesetexcept(a)||fegetexceptflag(&f,all))return 1;
    for(int b=0;b<=all;b++) if(!(b&~all)) {
        if(feclearexcept(all)||feraiseexcept(b)||fetestexcept(all)!=b)return 2;
        if(fetestexceptflag(&f,b)!=(a&b))return 3;
        if(fesetexceptflag(&f,b)||fetestexcept(all)!=(a&b))return 4;
        if(fesetexcept(a)||feclearexcept(b)||fetestexcept(all)!=(a&~b))return 5;
    }
 }
 return 42;
}
SRC
cat > "$work/finterop.c" <<'SRC'
#include <fenv.h>
int atom_check(fenv_t *e,femode_t *m,fexcept_t *f){
 if(fesetenv(e)||fetestexcept(FE_ALL_EXCEPT)!=FE_DIVBYZERO)return 1;
 if(fesetmode(m)||fegetround()!=FE_UPWARD)return 2;
 if(fesetexceptflag(f,FE_ALL_EXCEPT)||fetestexcept(FE_ALL_EXCEPT)!=FE_INVALID)return 3;
 if(feraiseexcept(FE_INEXACT)||fegetenv(e)||fegetexceptflag(f,FE_ALL_EXCEPT))return 4;
 return fesetround(FE_DOWNWARD)||fegetmode(m);
}
SRC
cat > "$work/fdriver.c" <<'SRC'
#define _GNU_SOURCE
#include <fenv.h>
int atom_check(fenv_t *,femode_t *,fexcept_t *);
int main(void) {
 fenv_t e;femode_t m;fexcept_t f;
 if(feraiseexcept(FE_DIVBYZERO)||fegetenv(&e)||fesetround(FE_UPWARD)||fegetmode(&m))return 1;
 if(feraiseexcept(FE_INVALID)||fegetexceptflag(&f,FE_INVALID))return 2;
 if(atom_check(&e,&m,&f))return 3;
 if(fesetenv(&e)||fetestexcept(FE_ALL_EXCEPT)!=(FE_INVALID|FE_INEXACT))return 4;
 if(fesetmode(&m)||fegetround()!=FE_DOWNWARD)return 5;
 if(fetestexceptflag(&f,FE_ALL_EXCEPT)!=(FE_INVALID|FE_INEXACT))return 6;
 return 42;
}
SRC
cat > "$work/flt-rounds.c" <<'SRC'
#include <float.h>
#include <fenv.h>
#pragma STDC FENV_ACCESS ON
_Pragma("STDC FP_CONTRACT OFF")
int main(void) {
    int modes[4]={FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
    int expected[4]={1,3,2,0};
    for(int i=0;i<4;i++)
        if(fesetround(modes[i]) || FLT_ROUNDS!=expected[i]) return 1;
    return 42;
}
#pragma STDC FP_CONTRACT DEFAULT
SRC
for mode in -O0 -Oz; do
    for src in flags fmatrix flt-rounds; do
        "$compiler" "$mode" "$work/$src.c" -o "$work/fptest"
        status_is 42 "$work/fptest"
    done
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    for src in flags fmatrix; do
        "${REFERENCE_CC:-cc}" -std=c2x -frounding-math "$work/$src.c" -lm -o "$work/refenv"
        status_is 42 "$work/refenv"
    done
    "$compiler" -c "$work/finterop.c" -o "$work/finterop.o"
    "${REFERENCE_CC:-cc}" -std=c2x "$work/fdriver.c" "$work/finterop.o" -lm -o "$work/refenv"
    status_is 42 "$work/refenv"
fi
echo '#include <fenv.h>
int main(void){const fexcept_t f=0;return fegetexceptflag(&f,FE_INVALID);}' > "$work/broken.c"
reject 'floating exception destination is const' "$work/broken.c"
echo '#include <fenv.h>
int main(void){long x=0;return fegetmode(&x);}' > "$work/broken.c"
reject 'expected a pointer to femode_t' "$work/broken.c"
echo '#pragma STDC FENV_ACCESS BAD' > "$work/broken.c"
reject 'expected ON, OFF or DEFAULT' "$work/broken.c"
echo '_Pragma("STDC FP_CONTRACT OFF extra")' > "$work/broken.c"
reject 'expected ON, OFF or DEFAULT' "$work/broken.c"

cat >"$work/memory.c" <<'SRC'
#include <string.h>
#include <stdlib.h>
int main(void) {
    unsigned char a[96], b[96], expected[96];
    size_t n=0;
    while(n<=48) {
        int delta=-16;
        while(delta<=16) {
            size_t i=0;
            while(i<96) { a[i]=(unsigned char)(i*7);expected[i]=a[i];i++; }
            unsigned char snapshot[48];
            i=0;while(i<n){snapshot[i]=expected[24+i];i++;}
            i=0;while(i<n){expected[24+delta+i]=snapshot[i];i++;}
            if(memmove(a+24+delta,a+24,n)!=a+24+delta)return 1;
            if(memcmp(a,expected,96)!=0)return 2;
            delta++;
        }
        if(memset(b,0x1ff,96)!=b)return 3;
        if(memcpy(b,a,n)!=b || memcmp(b,a,n))return 4;
        if(n<96 && b[n]!=255)return 5;
        n++;
    }
    unsigned char hi[2]={0x80,0},lo[2]={0x7f,255};
    if(memcmp(hi,lo,1)<=0 || memcmp(lo,hi,1)>=0)return 6;
    if(memchr(hi,0x180,2)!=hi || memchr(hi,1,2)!=nullptr)return 7;
    const unsigned char constant[2]={0x80,0};
    if(!_Generic(memchr(constant,0x80,2),const void *:1,default:0))return 10;
    if(!_Generic(memchr(hi,0x80,2),void *:1,default:0))return 11;
    int count=0;
    if(memchr((count++,hi),0x80,2)!=hi || count!=1)return 12;
    void *(*fp)(void *,const void *,size_t)=memcpy;
    if(fp(b,hi,2)!=b || b[0]!=0x80)return 8;
    if(memcmp(a,b,0)!=0 || memchr(a,0,0)!=nullptr)return 9;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    PATH=/nonexistent "$compiler" "$mode" "$work/memory.c" -o "$work/memory"
    status_is 42 "$work/memory"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/memory.c" -o "$work/memory.o"
    "${REFERENCE_CC:-cc}" "$work/memory.o" -o "$work/memory-linked"
    status_is 42 "$work/memory-linked"
fi
cat >"$work/memory-override.c" <<'SRC'
#include <string.h>
int used;
void *memcpy(void *restrict d,const void *restrict s,size_t n) { used=42;return d; }
int main(void) { char a,b;memcpy(&a,&b,1);return used; }
SRC
"$compiler" "$work/memory-override.c" -o "$work/memory-override"
status_is 42 "$work/memory-override"

cat >"$work/wide-lib.c" <<'SRC'
#include <stdatomic.h>
struct Big { long a,b,c; };
struct Odd { unsigned char v[3]; };
_Atomic(struct Big) shared;
int atomic_addresses, atomic_values;
_Atomic(struct Big) *target(void){atomic_addresses++;return &shared;}
struct Big desired(void){atomic_values++;return (struct Big){20,22,99};}
int read_shared(void){struct Big v=shared;return v.a+v.b;}
int run_wide(void){
    struct Big value={1,2,3};
    atomic_init(&shared,value);
    if(atomic_is_lock_free(&shared))return 1;
    atomic_store_explicit(target(),desired(),memory_order_release);
    if(atomic_addresses!=1||atomic_values!=1)return 2;
    value=atomic_load_explicit(&shared,memory_order_acquire);
    if(value.a!=20||value.b!=22||value.c!=99)return 3;
    struct Big next={4,5,6};
    value=atomic_exchange(&shared,next);
    if(value.a!=20||value.b!=22||value.c!=99)return 4;
    struct Big expected={0,0,0};
    if(atomic_compare_exchange_strong(&shared,&expected,value))return 5;
    if(expected.a!=4||expected.b!=5||expected.c!=6)return 6;
    if(!atomic_compare_exchange_weak_explicit(&shared,&expected,value,memory_order_acq_rel,memory_order_acquire))return 7;
    value=shared;
    if(value.a!=20||value.b!=22)return 8;
    value=shared=(struct Big){10,32,4};
    if(value.a!=10||value.b!=32)return 9;
    _Atomic(struct Odd) odd;
    struct Odd a={{1,2,3}}, b={{4,5,6}};
    atomic_init(&odd,a);
    a=atomic_exchange(&odd,b);
    if(a.v[0]!=1||a.v[2]!=3)return 10;
    a=odd;
    if(a.v[0]!=4||a.v[2]!=6)return 11;
    _Atomic long double real=1.25L;
    if(atomic_exchange(&real,2.5L)!=1.25L||atomic_load(&real)!=2.5L)return 12;
    return 42;
}
SRC
cat >"$work/wide-main.c" <<'SRC'
#include <stdatomic.h>
struct Big {long a,b,c;};
extern _Atomic(struct Big) shared;
int run_wide(void);
int read_shared(void);
int main(void) {
    int code=run_wide();if(code!=42)return code;
    struct Big x={20,22,1};
    atomic_store(&shared,x);
    if(read_shared()!=42)return 13;
    x=atomic_load(&shared);
    return x.a+x.b;
}
SRC
for mode in -O0 -Oz; do
    PATH=/nonexistent "$compiler" "$mode" "$work/wide-lib.c" "$work/wide-main.c" -o "$work/wide"
    status_is 42 "$work/wide"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/wide-lib.c" -o "$work/wide-lib.o"
    "${REFERENCE_CC:-cc}" -std=c2x "$work/wide-main.c" "$work/wide-lib.o" -latomic -o "$work/wide"
    status_is 42 "$work/wide"
    "$compiler" -c "$work/wide-main.c" -o "$work/wide-main.o"
    "${REFERENCE_CC:-cc}" -std=c2x "$work/wide-lib.c" "$work/wide-main.o" -latomic -o "$work/wide"
    status_is 42 "$work/wide"
fi
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
cat >"$work/wide-threads.c" <<'SRC'
#include <stdatomic.h>
typedef unsigned long thread_t;
int pthread_create(thread_t *,void *,void *(*)(void *),void *);
int pthread_join(thread_t,void **);
struct Pair {long a,b,c;};
_Atomic(struct Pair) state;
void *writer(void *unused) {
    int i=0;while(i<10000){struct Pair next={i,-i,42};atomic_store(&state,next);i++;}
    return (void *)0;
}
int main(void) {
    thread_t thread;
    struct Pair initial={0,0,42};atomic_init(&state,initial);
    if(pthread_create(&thread,(void *)0,writer,(void *)0))return 1;
    int ok=1,i=0;
    while(i<10000){struct Pair snapshot=atomic_load(&state);if(snapshot.a+snapshot.b!=0||snapshot.c!=42)ok=0;i++;}
    if(pthread_join(thread,(void *)0))return 2;
    return ok?42:3;
}
SRC
    "$compiler" -lc "$work/wide-threads.c" -o "$work/wide-threads"
    status_is 42 "$work/wide-threads"
fi

cat >"$work/padding-lib.c" <<'SRC'
#include <stdatomic.h>
struct Large {long x;char y;};
struct Small {short x;char y;};
struct Bits {unsigned int a:3,b:5;};
struct Holes {unsigned int a:3;unsigned int :5;unsigned int b:4;};
bool compare_large(_Atomic(struct Large) *p,struct Large *expected,struct Large desired) {
    return atomic_compare_exchange_strong(p,expected,desired);
}
int padding_checks(void) {
    struct Small a={1,2},e={1,2},d={20,22};
    ((unsigned char *)&a)[3]=1;((unsigned char *)&e)[3]=2;
    _Atomic(struct Small) small;atomic_init(&small,a);
    if(!atomic_compare_exchange_strong(&small,&e,d))return 1;
    if(((unsigned char *)&e)[3]!=2)return 2;
    e=(struct Small){3,4};
    if(atomic_compare_exchange_strong(&small,&e,a)||e.x!=20||e.y!=22)return 3;
    struct Bits b={5,17},be={5,17},bd={2,20};
    int i=1;while(i<4){((unsigned char *)&b)[i]=1;((unsigned char *)&be)[i]=2;i++;}
    _Atomic(struct Bits) bits;atomic_init(&bits,b);
    if(!atomic_compare_exchange_strong(&bits,&be,bd))return 4;
    struct Holes h={.a=1,.b=2},he={.a=1,.b=2},hd={.a=3,.b=4};
    ((unsigned char *)&h)[0]|=8;((unsigned char *)&he)[0]|=16;
    _Atomic(struct Holes) holes;atomic_init(&holes,h);
    if(!atomic_compare_exchange_strong(&holes,&he,hd))return 8;
    long double x=1.25L,expected=1.25L;
    i=10;while(i<16){((unsigned char *)&x)[i]=1;((unsigned char *)&expected)[i]=2;i++;}
    _Atomic long double real;atomic_init(&real,x);
    if(!atomic_compare_exchange_strong(&real,&expected,2.5L))return 5;
    expected=3.0L;
    if(atomic_compare_exchange_strong(&real,&expected,4.0L)||expected!=2.5L)return 6;
    atomic_store(&real,0.0L);expected=-0.0L;
    if(atomic_compare_exchange_strong(&real,&expected,1.0L))return 7;
    union {long double x;unsigned long w[2];} nan;
    nan.w[0]=0xc000000000000001ul;nan.w[1]=0x7ffful;
    atomic_store(&real,nan.x);expected=nan.x;
    i=10;while(i<16){((unsigned char *)&expected)[i]=3;i++;}
    if(!atomic_compare_exchange_strong(&real,&expected,1.0L))return 9;
    return 42;
}
SRC
cat >"$work/padding-main.c" <<'SRC'
#include <stdatomic.h>
struct Large {long x;char y;};
bool compare_large(_Atomic(struct Large) *,struct Large *,struct Large);
int padding_checks(void);
int main(void){
    struct Large a={1,2},e={1,2},d={20,22};
    int i=9;while(i<16){((unsigned char *)&a)[i]=1;((unsigned char *)&e)[i]=2;i++;}
    _Atomic(struct Large) obj;atomic_init(&obj,a);
    if(!compare_large(&obj,&e,d))return 1;
    a=atomic_load(&obj);if(a.x!=20||a.y!=22)return 2;
    return padding_checks();
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/padding-lib.c" "$work/padding-main.c" -o "$work/padding"
    status_is 42 "$work/padding"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/padding-lib.c" -o "$work/padding-lib.o"
    "${REFERENCE_CC:-cc}" -std=c2x "$work/padding-main.c" "$work/padding-lib.o" -latomic -o "$work/padding-linked"
    status_is 42 "$work/padding-linked"
fi

# Floating RMW evaluates operands once and preserves only successful exceptions.
cat >"$work/floating-update.c" <<'SRC'
#include <fenv.h>
#include <complex.h>
_Atomic long double x=1.0L;
int addresses,values;
_Atomic long double *address(void){addresses++;return &x;}
long double value(void){values++;return 2.0L;}
int main(void){
if((*address()+=value())!=3.0L||addresses!=1||values!=1)return 1;
if(x++!=3.0L||++x!=5.0L||x--!=5.0L||--x!=3.0L)return 2;
x*=4.0L;x/=2.0L;x-=1.0L;
if(x!=5.0L)return 3;
x+=CMPLX(2,7);if(x!=7.0L)return 6;
feclearexcept(FE_ALL_EXCEPT);feraiseexcept(FE_DIVBYZERO);fesetround(FE_UPWARD);
x=1.0L;x/=3.0L;
if(fegetround()!=FE_UPWARD)return 4;
if((fetestexcept(FE_ALL_EXCEPT)&(FE_DIVBYZERO|FE_INEXACT))!=(FE_DIVBYZERO|FE_INEXACT))return 5;
return 42;
}
SRC
for type in 'long double' double float; do
    sed "s/long double/$type/g;s/\([0-9]\.[0-9]*\)L/\1/g" "$work/floating-update.c" >"$work/floating-type.c"
    for mode in -O0 -Oz; do
        "$compiler" "$mode" "$work/floating-type.c" -o "$work/floating-update"
        status_is 42 "$work/floating-update"
    done
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
cat >"$work/floating-retry.c" <<'SRC'
#include <fenv.h>
#include <float.h>
_Atomic long double x=LDBL_MAX;
int addresses,values;
_Atomic long double *address(void){addresses++;return &x;}
long double value(void){values++;return 2.0L;}
int main(void){
feclearexcept(FE_ALL_EXCEPT);feraiseexcept(FE_DIVBYZERO);fesetround(FE_UPWARD);
long double v=(*address()*=value());
if(v!=2.0L||x!=2.0L||addresses!=1||values!=1)return 1;
if(fetestexcept(FE_ALL_EXCEPT)!=FE_DIVBYZERO)return 2;
if(fegetround()!=FE_UPWARD)return 3;
return 42;
}
SRC
cat >"$work/floating-shim.c" <<'SRC'
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
static int attempts;
bool retry(size_t,void*,void*,void*,int,int) __asm__("__atomic_compare_exchange");
bool retry(size_t n,void *p,void *expected,void *desired,int success,int failure){
(void)success;(void)failure;
if(!attempts++){long double v=1.0L;memcpy(p,&v,n);memcpy(expected,&v,n);return false;}
memcpy(p,desired,n);return true;
}
SRC
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -c "$work/floating-retry.c" -o "$work/floating-retry.o"
        "${REFERENCE_CC:-cc}" "$work/floating-retry.o" "$work/floating-shim.c" -latomic -o "$work/floating-retry"
        status_is 42 "$work/floating-retry"
    done
fi

cat >"$work/floating-threads.c" <<'SRC'
typedef unsigned long pthread_t;
int pthread_create(pthread_t *, const void *, void *(*)(void *), void *);
int pthread_join(pthread_t,void **);
_Atomic float single;
_Atomic double binary;
_Atomic long double extended;
void *worker(void *p){int i=0;while(i<2000){single++;binary+=1;extended+=1.0L;i++;}return p;}
int main(void){pthread_t a,b;if(pthread_create(&a,0,worker,0)||pthread_create(&b,0,worker,0))return 1;
if(pthread_join(a,0)||pthread_join(b,0))return 2;
return single==4000&&binary==4000&&extended==4000?42:3;}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/floating-threads.c" -lc -o "$work/floating-threads"
    status_is 42 "$work/floating-threads"
done

# Complex and decimal RMW share the floating retry and representation paths.
cat >"$work/numeric-update.c" <<'SRC'
#include <complex.h>
#include <fenv.h>
#define COMPLEX_TEST(T,M,N) \
_Atomic(T) c##N; int ca##N,cv##N; \
_Atomic(T) *cp##N(void){ca##N++;return &c##N;} \
T cr##N(void){cv##N++;return M(2,3);} \
int cc##N(void){c##N=M(1,2);T v=(*cp##N()+=cr##N()); \
if(v!=M(3,5)||ca##N!=1||cv##N!=1)return 1; \
c##N-=M(1,2);c##N*=M(2,1);c##N/=M(2,1); \
if(c##N!=M(2,3))return 2; \
c##N+=2;if(c##N!=M(4,3))return 3;return 0;}
COMPLEX_TEST(float _Complex,CMPLXF,0)
COMPLEX_TEST(double _Complex,CMPLX,1)
COMPLEX_TEST(long double _Complex,CMPLXL,2)
#define DECIMAL_TEST(T,N) \
_Atomic(T) d##N; int da##N,dv##N; \
_Atomic(T) *dp##N(void){da##N++;return &d##N;} \
T dr##N(void){dv##N++;return 2;} \
int dc##N(void){d##N=1;T v=(*dp##N()+=dr##N()); \
if(v!=3||da##N!=1||dv##N!=1)return 1; \
d##N*=4;d##N/=2;d##N-=1; \
if(d##N!=5||d##N++!=5||++d##N!=7||d##N--!=7||--d##N!=5)return 2;return 0;}
DECIMAL_TEST(_Decimal32,0)
DECIMAL_TEST(_Decimal64,1)
DECIMAL_TEST(_Decimal128,2)
int main(void){
feclearexcept(FE_ALL_EXCEPT);feraiseexcept(FE_DIVBYZERO);fesetround(FE_DOWNWARD);
if(cc0()||cc1()||cc2())return 1;
if(dc0()||dc1()||dc2())return 2;
if(fetestexcept(FE_ALL_EXCEPT)!=FE_DIVBYZERO||fegetround()!=FE_DOWNWARD)return 3;
return 42;
}
SRC
cat >"$work/numeric-threads.c" <<'SRC'
typedef unsigned long pthread_t;
int pthread_create(pthread_t*,const void*,void*(*)(void*),void*);
int pthread_join(pthread_t,void**);
_Atomic int mixed;
_Atomic float _Complex cf;
_Atomic double _Complex cd;
_Atomic long double _Complex cl;
_Atomic _Decimal32 df;
_Atomic _Decimal64 dd;
_Atomic _Decimal128 dl;
void *worker(void *p){int i=0;while(i<200){mixed+=1.0;cf+=1;cd+=1;cl+=1;df+=1;dd+=1;dl+=1;i++;}return p;}
int main(void){pthread_t a,b;if(pthread_create(&a,0,worker,0)||pthread_create(&b,0,worker,0))return 1;
if(pthread_join(a,0)||pthread_join(b,0))return 2;
return mixed==400&&cf==400&&cd==400&&cl==400&&df==400&&dd==400&&dl==400?42:3;}
SRC
cat >"$work/atomic-alignment.c" <<'SRC'
#include <stdint.h>
struct P {long a,b;};
char pad;
_Atomic(struct P) pair;
char ip=1;
_Atomic double _Complex initialized=2;
thread_local char tp;
thread_local _Atomic(struct P) tls_pair;
_Atomic(struct P) inferred[]={{1,2},{3,4}};
struct S {char c;_Atomic(struct P) p;};
int main(void){
static char sp;
static _Atomic(struct P) local_pair={1,2};
_Atomic(struct P) automatic={3,4};
struct S s;
if((uintptr_t)&pair%alignof(_Atomic(struct P)))return 1;
if((uintptr_t)&initialized%alignof(_Atomic double _Complex))return 2;
if((uintptr_t)&tls_pair%alignof(_Atomic(struct P)))return 3;
if((uintptr_t)&local_pair%alignof(_Atomic(struct P)))return 4;
if((uintptr_t)&automatic%alignof(_Atomic(struct P)))return 5;
if((uintptr_t)&inferred[1]%alignof(_Atomic(struct P)))return 6;
if((uintptr_t)&s.p%alignof(_Atomic(struct P)))return 7;
return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/numeric-update.c" -o "$work/numeric-update"
    status_is 42 "$work/numeric-update"
    "$compiler" "$mode" "$work/numeric-threads.c" -lc -o "$work/numeric-threads"
    status_is 42 "$work/numeric-threads"
    "$compiler" "$mode" "$work/atomic-alignment.c" -o "$work/atomic-alignment"
    status_is 42 "$work/atomic-alignment"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
cat >"$work/numeric-lib.c" <<'SRC'
typedef unsigned long pthread_t;
int pthread_create(pthread_t*,const void*,void*(*)(void*),void*);
int pthread_join(pthread_t,void**);
_Atomic int mixed;
_Atomic float _Complex cf;
_Atomic double _Complex cd;
_Atomic long double _Complex cl;
_Atomic _Decimal32 df;
_Atomic _Decimal64 dd;
_Atomic _Decimal128 dl;
void *worker(void *p){int i=0;while(i<200){mixed+=1.0;cf+=1;cd+=1;cl+=1;df+=1;dd+=1;dl+=1;i++;}return p;}
SRC
cat >"$work/numeric-gcc.c" <<'SRC'
#include <pthread.h>
extern _Atomic int mixed;
extern _Atomic float _Complex cf;
extern _Atomic double _Complex cd;
extern _Atomic long double _Complex cl;
extern _Atomic _Decimal32 df;
extern _Atomic _Decimal64 dd;
extern _Atomic _Decimal128 dl;
void *worker(void*);
void *other(void *p){for(int i=0;i<200;i++){mixed+=1.0;cf+=1;cd+=1;cl+=1;df+=1;dd+=1;dl+=1;}return p;}
int main(void){pthread_t a,b;if(pthread_create(&a,0,worker,0)||pthread_create(&b,0,other,0))return 1;
if(pthread_join(a,0)||pthread_join(b,0))return 2;
return mixed==400&&cf==400&&cd==400&&cl==400&&df==400&&dd==400&&dl==400?42:3;}
SRC
cat >"$work/numeric-retry.c" <<'SRC'
#include <complex.h>
#include <float.h>
#include <fenv.h>
_Atomic double _Complex z=CMPLX(DBL_MAX,0);
_Atomic _Decimal128 d=9.999999999999999999999999999999999E6144DL;
int addresses,values;
_Atomic double _Complex *zt(void){addresses++;return &z;}
double _Complex zv(void){values++;feraiseexcept(FE_UNDERFLOW);return CMPLX(2,0);}
_Atomic _Decimal128 *dt(void){addresses++;return &d;}
_Decimal128 dv(void){values++;feraiseexcept(FE_INVALID);return 2.0DL;}
int main(void){
feclearexcept(FE_ALL_EXCEPT);feraiseexcept(FE_DIVBYZERO);fesetround(FE_UPWARD);
if((*zt()*=zv())!=CMPLX(2,0)||z!=CMPLX(2,0)||addresses!=1||values!=1)return 1;
if(fetestexcept(FE_ALL_EXCEPT)!=(FE_DIVBYZERO|FE_UNDERFLOW)||fegetround()!=FE_UPWARD)return 2;
if((*dt()*=dv())!=2.0DL||d!=2.0DL||addresses!=2||values!=2)return 3;
if(fetestexcept(FE_ALL_EXCEPT)!=(FE_DIVBYZERO|FE_UNDERFLOW|FE_INVALID)||fegetround()!=FE_UPWARD)return 4;
return 42;
}
SRC
cat >"$work/numeric-shim.c" <<'SRC'
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <complex.h>
extern _Atomic double _Complex z;
extern _Atomic _Decimal128 d;
static int zcalls,dcalls;
bool retry(size_t,void*,void*,void*,int,int) __asm__("__atomic_compare_exchange");
bool retry(size_t n,void *p,void *expected,void *desired,int success,int failure){
(void)success;(void)failure;
if(p==&z&&!zcalls++){double _Complex v=CMPLX(1,0);memcpy(p,&v,n);memcpy(expected,&v,n);return false;}
if(p==&d&&!dcalls++){_Decimal128 v=1.0DL;memcpy(p,&v,n);memcpy(expected,&v,n);return false;}
memcpy(p,desired,n);return true;
}
SRC
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -c "$work/numeric-lib.c" -o "$work/numeric-lib.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/numeric-gcc.c" "$work/numeric-lib.o" -pthread -latomic -lm -o "$work/numeric-gcc"
        status_is 42 "$work/numeric-gcc"
        "$compiler" "$mode" -c "$work/numeric-retry.c" -o "$work/numeric-retry.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/numeric-retry.o" "$work/numeric-shim.c" -latomic -lm -o "$work/numeric-retry"
        status_is 42 "$work/numeric-retry"
    done
fi
for type in '_Atomic double _Complex' '_Atomic _Decimal128'; do
    echo "int main(void){$type x=1;x|=1;}" >"$work/broken.c"
    reject 'invalid' "$work/broken.c"
done
for expr in '_Atomic _Decimal128 x=1;x+=1.0;' '_Atomic double x=1;x+=1.0DL;'; do
    echo "int main(void){$expr}" >"$work/broken.c"
    reject 'cannot mix decimal and binary floating operands' "$work/broken.c"
done

cat >"$work/numeric-flags.c" <<'SRC'
#include <complex.h>
#include <float.h>
#include <fenv.h>
#define DEC_FLAGS(T,N) int dec##N(void){_Atomic(T) x=1;feclearexcept(FE_ALL_EXCEPT);x/=3;if(!(fetestexcept(FE_ALL_EXCEPT)&FE_INEXACT))return 1;x=1;feclearexcept(FE_ALL_EXCEPT);x/=0;if(fetestexcept(FE_ALL_EXCEPT)!=FE_DIVBYZERO)return 2;x=0;feclearexcept(FE_ALL_EXCEPT);x/=0;if(fetestexcept(FE_ALL_EXCEPT)!=FE_INVALID)return 3;return 0;}
DEC_FLAGS(_Decimal32,0)
DEC_FLAGS(_Decimal64,1)
DEC_FLAGS(_Decimal128,2)
int main(void){
if(dec0()||dec1()||dec2())return 1;
_Atomic double _Complex z=CMPLX(DBL_MAX,0);
feclearexcept(FE_ALL_EXCEPT);z*=CMPLX(2,0);
if((fetestexcept(FE_ALL_EXCEPT)&(FE_OVERFLOW|FE_INEXACT))!=(FE_OVERFLOW|FE_INEXACT))return 2;
return 42;
}
SRC
cat >"$work/integer-floating.c" <<'SRC'
#include <fenv.h>
#include <complex.h>
_Atomic int x=1;
_Atomic signed char small=-2;
_Atomic _BitInt(9) bits=-3;
_Atomic _Bool flag=0;
int addresses,values;
_Atomic int *target(void){addresses++;return &x;}
double value(void){values++;return 2.5;}
int main(void){
feclearexcept(FE_ALL_EXCEPT);
if((*target()+=value())!=3||addresses!=1||values!=1)return 1;
if(!(fetestexcept(FE_ALL_EXCEPT)&FE_INEXACT))return 2;
small+=3.75L;bits+=4.5DL;flag+=1.5f;
if(small!=1||bits!=1||flag!=1)return 3;
x+=CMPLX(2.5,7);if(x!=5)return 4;
return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/numeric-flags.c" -o "$work/numeric-flags"
    status_is 42 "$work/numeric-flags"
    "$compiler" "$mode" "$work/integer-floating.c" -o "$work/integer-floating"
    status_is 42 "$work/integer-floating"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
cat >"$work/integer-retry.c" <<'SRC'
#include <fenv.h>
int addresses,values;
_Atomic int *target(_Atomic int *p){addresses++;return p;}
double right(void){values++;return 3.0;}
int run_integer_retry(_Atomic int *p){
feclearexcept(FE_ALL_EXCEPT);feraiseexcept(FE_DIVBYZERO);fesetround(FE_UPWARD);
int v=(*target(p)/=right());
if(v!=1||*p!=1||addresses!=1||values!=1)return 1;
if(fetestexcept(FE_ALL_EXCEPT)!=FE_DIVBYZERO||fegetround()!=FE_UPWARD)return 2;
return 42;
}
SRC
cat >"$work/integer-shim.c" <<'SRC'
#define _DEFAULT_SOURCE
#include <signal.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
static _Atomic int *object;
static size_t page_size;
static volatile sig_atomic_t faults;
int run_integer_retry(_Atomic int *);
static void interfere(int sig,siginfo_t *info,void *context){
(void)sig;(void)context;
if(info->si_addr!=(void*)object||faults++)_Exit(10);
if(mprotect((void*)object,page_size,PROT_READ|PROT_WRITE))_Exit(11);
atomic_store_explicit(object,3,memory_order_relaxed);
}
int main(void){
page_size=(size_t)sysconf(_SC_PAGESIZE);
object=mmap(0,page_size,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
if(object==MAP_FAILED)return 12;
atomic_init(object,2);
struct sigaction action={0};action.sa_sigaction=interfere;action.sa_flags=SA_SIGINFO;sigemptyset(&action.sa_mask);
if(sigaction(SIGSEGV,&action,0)||mprotect((void*)object,page_size,PROT_READ))return 13;
int code=run_integer_retry(object);
if(faults!=1)return 14;
munmap((void*)object,page_size);
return code;
}
SRC
    # A protected page forces one hardware CAS failure after arithmetic.
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -c "$work/integer-retry.c" -o "$work/integer-retry.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/integer-retry.o" "$work/integer-shim.c" -lm -o "$work/integer-retry"
        status_is 42 "$work/integer-retry"
    done
fi

# Same internal names may have different types in separate inputs.
cat >"$work/unit-left.c" <<'SRC'
static int value = 20;
static int same(void) { static int calls; return value + calls++; }
static thread_local int tls = 1;
int left(void) { return same() + tls; }
SRC
cat >"$work/unit-right.c" <<'SRC'
static long value = 20;
static int same(void) { static int calls; return value + calls++; }
static thread_local long tls = 1;
int left(void);
int main(void) { return left() + same() + tls; }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/unit-left.c" "$work/unit-right.c" -o "$work/units"
    status_is 42 "$work/units"
    "$compiler" "$mode" "$work/unit-right.c" "$work/unit-left.c" -o "$work/units"
    status_is 42 "$work/units"
done
cat >"$work/unit-private.c" <<'SRC'
static int hidden = 42;
static int private_call(void) { return hidden; }
int other(void) { return private_call(); }
SRC
echo 'int main(void) { return hidden; }' >"$work/unit-use.c"
reject 'undeclared object' "$work/unit-private.c" "$work/unit-use.c"
echo 'int value = 3; int other(void) { return value; }' >"$work/unit-public.c"
echo 'static long value = 42; int main(void) { return value; }' >"$work/unit-local.c"
"$compiler" "$work/unit-public.c" "$work/unit-local.c" -o "$work/units"
status_is 42 "$work/units"

printf 'int main(void) { return 42; }\n' >"$work/answer.c"
"$compiler" "$work/answer.c" -o "$work/answer"
status_is 42 "$work/answer"
test "$(wc -c <"$work/answer")" -lt 512
cp "$work/answer.c" "$work/original.c"
ln "$work/answer.c" "$work/alias"
status_is 1 "$compiler" "$work/answer.c" -o "$work/alias" 2>"$work/error"
grep -F 'output path matches an input' "$work/error" >/dev/null
cmp "$work/answer.c" "$work/original.c"
mkdir "$work/directory"
status_is 1 "$compiler" "$work/answer.c" -o "$work/directory" 2>"$work/error"
grep -F 'cannot finish output' "$work/error" >/dev/null
test -d "$work/directory"
test -z "$(find "$work" -name '*.atomcc-*' -print)"
"$compiler" --tokens "$work/answer.c" >"$work/tokens"
printf '1\tint\n1\tmain\n1\t(\n1\tvoid\n1\t)\n1\t{\n1\treturn\n1\t42\n1\t;\n1\t}\n' >"$work/expected-tokens"
cmp "$work/expected-tokens" "$work/tokens"

mkdir "$work/include"
cat >"$work/include/api.h" <<'SRC'
#include "types.h"
long six(long a, long b, long c, long d, long e, long f);
int fib(int n);
SRC
cat >"$work/include/types.h" <<'SRC'
bool ready = true;
SRC
cat >"$work/functions.c" <<'SRC'
long six(long a, long b, long c, long d, long e, long f) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f;
}
int fib(int n) {
    if (n < 2) return n;
    return fib(n - 1) + fib(n - 2);
}
SRC
cat >"$work/main.c" <<'SRC'
#include "include/api.h"
long global[4];
int counter;
int side(void) {
    counter++;
    return counter;
}
int main(int argc, char **argv) {
    if (argc != 2 || argv[1][0] != 'x') return 1;
    if (!ready || false || sizeof(ready) != 1) return 2;
    bool b = -5;
    if (b != 1) return 3;
    long local[4];
    long *p = local;
    long *q = 2 + p;
    *q = six(1, 2, 3, 4, 5, 6);
    if (q - p != 2 || local[2] != 91) return 4;
    *q++ = -17;
    if (q - p != 3 || local[2] != -17 || --q != p + 2) return 5;
    if (sizeof(side()) != 4 || sizeof(local) != 32 || sizeof global != 32
        || sizeof("ab" "c") != 4 || sizeof (local)[0] != 8
        || sizeof(int[3]) != 12 || counter != 0) return 6;
    if ((0 && side()) || !(1 || side()) || counter != 0) return 7;
    int selected = 0 ? side() : 1 ? 0b1010 : side();
    if (selected != 10 || counter != 0) return 8;
    char *str = "a\n" "b";
    if (str[0] != 'a' || str[1] != '\n' || str[2] != 'b' || str[3]) return 9;
    int sum = 0;
    for (int i = 0; i < 9; i++) {
        if (i == 2) continue;
        if (i == 6) break;
        sum = sum + i;
    }
    if (sum != 13) return 10;
    int j = 0;
    do {
        j++;
        if (j < 5) continue;
        break;
    } while (j < 7);
    while (j > 1) j--;
    if (j != 1 || fib(10) != 55 || 100 - fib(7) != 87) return 11;
    if (-17 / 3 != -5 || -17 % 3 != -2 || (-4 >> 1) != -2) return 12;
    if ((1 << 8) != 256 || (-2 + 4) != 2 || (0x35 ^ 7) != 50) return 13;
    { int sum = 123; if (sum != 123) return 14; }
    if (sum != 13 || global[2] != 0) return 15;
    global[2] = 29;
    return global[2] + sum;
}
SRC

for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/main.c" "$work/functions.c" -o "$work/program"
    status_is 42 "$work/program" xyz
done

# A GCC reference checks the observable behavior of the shared C subset.
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x -O0 "$work/main.c" "$work/functions.c" -o "$work/reference"
    status_is 42 "$work/reference" xyz
fi

printf 'int missing(void); int main(void) { return missing(); }\n' >"$work/broken.c"
reject 'undefined function: missing' "$work/broken.c"
printf 'int main(void) { break; }\n' >"$work/broken.c"
reject 'break outside a loop' "$work/broken.c"
printf 'int main(void) { return 0x; }\n' >"$work/broken.c"
reject 'expected a digit after base prefix' "$work/broken.c"
printf 'int main(void) { return sizeof(void); }\n' >"$work/broken.c"
reject 'sizeof requires a complete object type' "$work/broken.c"
printf '#include "recursive.h"\n' >"$work/recursive.h"
reject 'include nesting exceeds' "$work/recursive.h"
printf '#define F(x) #nope\nint main(void) { return F(1); }\n' >"$work/broken.c"
reject 'expected macro parameter after #' "$work/broken.c"
printf '#define F(x,y) x ## y\nint main(void) { return F(+,*); }\n' >"$work/broken.c"
reject 'token paste does not form one preprocessing token' "$work/broken.c"
printf '#define F(x) x ##\nint main(void) { return F(1); }\n' >"$work/broken.c"
reject 'misplaced macro token paste' "$work/broken.c"
printf 'int main(void) { /*\n' >"$work/broken.c"
reject 'unterminated comment' "$work/broken.c"

cat >"$work/include/guarded.h" <<'SRC'
#ifndef TEST_HEADER
#define TEST_HEADER
#define PICK_FIRST(x,y) ((x) + (y))
typedef long wide;
#endif
SRC
cat >"$work/features.c" <<'SRC'
#include "include/guarded.h"
#include "include/guarded.h"
#define TEN 1'0L
#if 0
#error skipped
#elifdef TEST_HEADER
#define TOTAL PICK_FIRST(TEN, (3 * (7 + 3)))
#elifndef TEST_HEADER
#error unexpected alternative
#endif
#define DISABLED 100
#undef DISABLED
#if defined(DISABLED)
#error undef failed
#endif
#define TWICE(n) ((n) * 2)
#if !defined TEN || defined(DISABLED) || MISSING || false
#error identifier conversion
#elif TWICE(TEN + 11) == 42 && (1 || 1 / 0)
#if (0 && 1 / 0) || (true ? 0 : (1 / 0))
#error short circuit
#endif
#else
#error macro expression
#endif
#if (0xffffffff + 1 != (1LL << 32)) || (-1 < 1u) || ((1 ? -1 : 0u) < 1)
#error preprocessing integer conversions
#endif
#if ((~0u >> 63) != 1) || (('A' ^ 1) != 64) || ((7 & 3) | 4) != 7
#error bitwise expression
#endif
static_assert(sizeof(wide) == 8);
int main(void) {
    static_assert(6 * 7 == 42, "integer constants");
    wide value = TOTAL;
    typeof(value++) copy = 2L;
    typedef typeof_unqual(copy) result_type;
    result_type result = value + copy;
    return result;
}
SRC
"$compiler" -E "$work/features.c" >"$work/preprocessed.c"
"$compiler" "$work/preprocessed.c" -o "$work/reparsed"
status_is 42 "$work/reparsed"
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/features.c" -o "$work/features"
    status_is 42 "$work/features"
done
printf '#ifdef UNDEFINED\n' >"$work/broken.c"
reject 'unterminated preprocessing conditional' "$work/broken.c"
printf 'static_assert(2 + 2 == 5);\n' >"$work/broken.c"
reject 'static assertion failed' "$work/broken.c"
printf 'int f(void); static_assert(f() == 0);\n' >"$work/broken.c"
reject 'expected a supported integer constant expression' "$work/broken.c"

cat >"$work/c23.c" <<'SRC'
constexpr long answer = 6 * 7;
constexpr int zero = {};
int table[2] = {};
static_assert(answer == 42);
int main(void) {
    constexpr int offset = -3;
    constexpr auto adjustment = offset + 4;
    auto value = answer + offset;
    typeof(nullptr) null_value = nullptr;
    long *pointer = null_value;
    int scalar = {};
    int local[4] = {};
    bool missing = nullptr;
    if (pointer != nullptr || nullptr != 0 || *&answer != 42 || zero || scalar ||
        table[1] || local[3] || missing)
        return 1;
    return (value + adjustment + 2) * 1;
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/c23.c" -o "$work/c23"
    status_is 42 "$work/c23"
done
"$compiler" --emit-ir "$work/c23.c" >"$work/ir"
grep -F 'bin * : 2,2 -> constant' "$work/ir" >/dev/null
grep -F 'bin * : 3,2 -> left' "$work/ir" >/dev/null
grep -F 'bin + : 3,2 -> imm8' "$work/ir" >/dev/null
"$compiler" -O0 --emit-ir "$work/c23.c" >"$work/ir-o0"
grep -F 'bin * : 3,2 -> x64' "$work/ir-o0" >/dev/null
printf 'constexpr int n = 7; int main(void) { n = 8; return n; }\n' >"$work/broken.c"
reject 'assignment requires a modifiable lvalue' "$work/broken.c"
printf 'constexpr char n = 256; int main(void) { return n; }\n' >"$work/broken.c"
reject 'constexpr initializer is out of range' "$work/broken.c"
printf 'int main(void) { return nullptr; }\n' >"$work/broken.c"
reject 'nullptr requires a pointer or bool destination' "$work/broken.c"
printf 'int main(void) { return nullptr == 5; }\n' >"$work/broken.c"
reject 'nullptr comparison requires a null pointer constant or pointer' "$work/broken.c"

cat >"$work/integers.c" <<'SRC'
static_assert(sizeof(short) == 2);
static_assert(sizeof(unsigned long long int) == 8);
static_assert(0xffffffff + 1u == 0u);
static_assert(0x8000000000000000ul >> 63 == 1ul);
static_assert((1ul << 63) > 0ul);
static_assert((-16 >> 2) == -4);
constexpr unsigned long long all_bits = 18446744073709551615ULL;
unsigned short read_arg(unsigned short value) { return value; }
short read_signed(short value) { return value; }
unsigned int divide(unsigned int value, int amount) { return value / amount; }
long long signed_compare(long long value, unsigned int next) { return value < next; }
long long unsigned_compare(long long value, unsigned long next) { return value > next; }
unsigned long long high_shift(unsigned long long value, unsigned char amount) {
    return value >> amount;
}
int check_promotion(unsigned short u, short s) { return u + s; }
int main(void) {
    unsigned long maximum = all_bits;
    if (maximum / 2ul != 9223372036854775807ul || maximum % 3ul != 0ul) return 1;
    if (divide(0xffffffffu, 2) != 2147483647u || divide(0xffffffffu, -1) != 1u) return 2;
    if (signed_compare(-1ll, 0u) != 1 || unsigned_compare(-1ll, 0ul) != 1) return 3;
    if (read_arg(65535u) != 65535 || read_signed(-32768) != -32768 ||
        check_promotion(65535u, -1) != 65534) return 4;
    unsigned char byte = 255;
    byte++;
    if (byte || (unsigned char)-1 != 255 || high_shift(maximum, 63) != 1ull) return 5;
    short storage[4] = {};
    short *end = storage + 3;
    end[-1] = -8;
    if (end - storage != 3 || storage[2] != -8) return 6;
    unsigned int not_negative = 0xffffffffu;
    int negative = -1;
    signed long signed_wider = negative;
    if (negative < not_negative || !(negative < 1ll) || signed_wider + not_negative != 4294967294L)
        return 7;
    if ((byte ? -1 : 1u) != 1u || (!byte ? -1 : 1u) != not_negative) return 8;
    int index = 0;
    storage[index++] += 5;
    storage[index++] -= 4;
    end -= 2;
    maximum >>= 63;
    maximum <<= 3;
    maximum ^= 2u;
    maximum /= 2;
    maximum %= 3;
    maximum |= 8;
    maximum &= 10;
    if (index != 2 || storage[0] != 5 || *end != -4 || maximum != 10) return 9;
    int j = 0;
    for (index = 0, j = 3; index < 3; index++, j--) storage[index] = j;
    if (j || storage[0] != 3 || storage[1] != 2 || storage[2] != 1) return 10;
    return (index += 2, index * 8 + 2);
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/integers.c" -o "$work/integers"
    status_is 42 "$work/integers"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/integers.c" -o "$work/reference-integers"
    status_is 42 "$work/reference-integers"
fi
printf 'constexpr unsigned int n = -1; int main(void) { return 0; }\n' >"$work/broken.c"
reject 'constexpr initializer is out of range' "$work/broken.c"
printf 'int main(void) { return 18446744073709551616ul; }\n' >"$work/broken.c"
reject 'integer literal too large' "$work/broken.c"

cat >"$work/control.c" <<'SRC'
#define AGAIN again
int route64(unsigned long long n) {
    switch (n) {
        default: return 0;
        case 18446744073709551615ull: return 1;
        case 0x8000000000000000ull: return 2;
    }
}
int route32(unsigned n) {
    switch (n) {
        case -1: return 3;
    }
    return 0;
}
void no_body(void) {
    goto done;
    return;
done:
}
int main(void) {
    int total = 0;
    goto begin;
    return 1;
begin:
    int x;
    for (x = 0; x < 5; ++x) {
        switch (x) {
            case 0:
                int ten = 10;
                total += ten;
                [[fallthrough]];
            case 1:
                total++;
                break;
            case 2:
                continue;
            case 3:
                switch (x) {
                    case (1 + 2):
                        total += 20;
                        break;
                    default:
                        return 2;
                }
                while (1) { break; }
                break;
            default:
                total += 6;
            case 90:
        }
        total++;
    }
    no_body();
    if (route64(~0ull) != 1 || route64(1ull << 63) != 2 ||
        route64(7) || route32(~0u) != 3 || route32(17))
        return 3;
    int attempts = 0;
AGAIN /* comments are whitespace */ :
    attempts++;
    if (attempts < 3) goto AGAIN;
    if (total == 42) goto result;
    goto result;
result:
    return total;
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/control.c" -o "$work/control"
    status_is 42 "$work/control"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/control.c" -o "$work/reference-control"
    status_is 42 "$work/reference-control"
fi
printf 'int main(void) { switch (0u) { case -1: case 0xffffffffu: return 0; } }\n' >"$work/broken.c"
reject 'duplicate case value' "$work/broken.c"
printf 'int main(void) { switch (0) { default: default: ; } }\n' >"$work/broken.c"
reject 'duplicate default label' "$work/broken.c"
printf 'int main(void) { case 1: return 0; }\n' >"$work/broken.c"
reject 'case or default outside a switch' "$work/broken.c"
printf 'int main(void) { switch (nullptr) { default: return 0; } }\n' >"$work/broken.c"
reject 'switch requires an integer' "$work/broken.c"
printf 'int main(void) { [[fallthrough]]; return 0; }\n' >"$work/broken.c"
reject 'fallthrough must precede a case or default' "$work/broken.c"
printf 'int main(void) { goto missing; }\n' >"$work/broken.c"
reject 'undefined label: missing' "$work/broken.c"
printf 'int main(void) { same: return 0; same: ; }\n' >"$work/broken.c"
reject 'duplicate label' "$work/broken.c"

cat >"$work/enums.c" <<'SRC'
enum State : unsigned char;
static_assert(sizeof(enum State) == 1);
enum State : unsigned char { EMPTY, START = 40, NEXT, DONE };
enum Small { NEGATIVE = -2, MINUS_ONE, ZERO, COUNT = 4 };
enum Wide { LOW = 1, HIGH = 1ull << 60, AFTER_HIGH };
enum Flag : bool { OFF, ON };
enum { SIZE = COUNT + 1 };

static_assert(alignof(enum State) == 1);
static_assert(_Alignof(enum Wide) == 8);
static_assert(alignof(enum State[SIZE]) == 1);
static_assert(sizeof(enum Small) == 4);
static_assert(sizeof(enum Wide) == 8);
static_assert(AFTER_HIGH == (1ull << 60) + 1);
static_assert(MINUS_ONE == -1);
static_assert(ZERO == 0);
static_assert(DONE == 42);

unsigned char pass(enum State);
enum State pass(unsigned char value) { return value; }
enum Flag enable(void) { return 50; }
int main(void) {
    enum State states[SIZE] = {};
    enum State *p = states;
    p[1] = pass(DONE);
    if (states[0] != EMPTY || p + 3 - p != 3 || enable() != ON) return 1;
    switch (p[1]) {
        case DONE: {
            enum State : unsigned short { LOCAL = 41, LOCAL_DONE };
            enum State local = LOCAL_DONE;
            enum { DONE = 2 };
            if (sizeof(local) != 2 || alignof(enum State) != 2 || DONE != 2) return 2;
            break;
        }
        default: return 3;
    }
    static_assert(sizeof(enum State) == 1);
    return DONE;
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/enums.c" -o "$work/enums"
    status_is 42 "$work/enums"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/enums.c" -o "$work/reference-enums"
    status_is 42 "$work/reference-enums"
    "$compiler" -c "$work/enums.c" -o "$work/enums.o"
    if command -v nm >/dev/null; then
        if nm "$work/enums.o" | grep -E ' (START|DONE|AFTER_HIGH)$' >/dev/null; then
            echo "An enumerator was emitted as an ELF symbol" >&2
            exit 1
        fi
    fi
    "${REFERENCE_CC:-cc}" "$work/enums.o" -o "$work/linked-enums"
    status_is 42 "$work/linked-enums"
fi
printf 'enum Bad : unsigned char { A = 255, B };\n' >"$work/broken.c"
reject 'enumerator is out of range' "$work/broken.c"
printf 'enum Bad { Same, Same };\n' >"$work/broken.c"
reject 'duplicate enumerator name' "$work/broken.c"
printf 'enum Bad : unsigned char; enum Bad : unsigned short { A };\n' >"$work/broken.c"
reject 'conflicting enum underlying type' "$work/broken.c"
printf 'enum Bad { A }; enum Bad { B };\n' >"$work/broken.c"
reject 'duplicate enum definition' "$work/broken.c"
printf 'int main(void) { { enum Hidden { A }; } enum Hidden value; return 0; }\n' >"$work/broken.c"
reject 'unknown enum tag' "$work/broken.c"

# A NO_CLASS eightbyte at the end of an aligned struct consumes no GP slot.
if command -v "${REFERENCE_CC:-cc}" >/dev/null 2>&1; then
    cat >"$work/padded-main.c" <<'SRC'
struct P { _Alignas(16) double value; };
int check(struct P, long, long);
int main(void) { struct P p = {31}; return check(p, 4, 7); }
SRC
    cat >"$work/padded-lib.c" <<'SRC'
struct P { _Alignas(16) double value; };
int check(struct P p, long a, long b) { return (int)p.value + a + b; }
SRC
    for side in main lib; do
        "$compiler" -c "$work/padded-$side.c" -o "$work/padded-$side.o"
    done
    "${REFERENCE_CC:-cc}" "$work/padded-main.o" "$work/padded-lib.c" -o "$work/padded"
    status_is 42 "$work/padded"
    "${REFERENCE_CC:-cc}" "$work/padded-main.c" "$work/padded-lib.o" -o "$work/padded"
    status_is 42 "$work/padded"
fi

cat >"$work/aggregate.c" <<'SRC'
struct Link;
struct Link { struct Link *next; long value; };
struct Tiny { char a, b, c; };
struct Large { char letters[129]; struct Tiny info; };
union Word { unsigned int number; unsigned char bytes[4]; };
typedef struct Outer {
    char marker;
    struct Tiny small;
    union Word word;
    short pair[2];
    struct { int number; } nested;
} Outer;
static_assert(sizeof(struct Tiny) == 3);
static_assert(alignof(struct Tiny) == 1);
static_assert(sizeof(union Word) == 4);
static_assert(alignof(union Word) == 4);
static_assert(sizeof(Outer) == 16);
static_assert(alignof(Outer) == 4);
static_assert(sizeof(struct Large) == 132);
static_assert(sizeof(struct Link) == 16);

Outer shared = {};
Outer configured = { .small.b = 4, .pair[1] = -9, .nested.number = 13 };
union Word initial_word = { .bytes = { 1, 2, 3, 4 } };
int write_value(Outer *p, int n) {
    p->nested.number = n;
    return p->nested.number;
}
int main(void) {
    struct Link links[2] = {};
    struct Link *p = links;
    p->next = links + 1;
    p->next->value = 7;
    if (p->next->value != 7 || p->next - p != 1 || p - p->next != -1) return 1;
    struct Tiny tiny[4] = {};
    (tiny + 1)->a = 1;
    (tiny + 3)->c = 2;
    if (tiny[1].a != 1 || tiny[3].c != 2 || (tiny + 3) - tiny != 3) return 2;
    struct Large items[3] = {};
    struct Large *large = items;
    large++;
    large[1].info.b = 6;
    if (large - items != 1 || items[2].info.b != 6) return 3;
    Outer a = {};
    a.word.number = 0x12345678;
    a.small.c = 9;
    a.pair[1] = -3;
    write_value(&a, 35);
    shared = a;
    Outer b = shared;
    auto copy = b;
    if (copy.word.bytes[0] != 0x78 || copy.word.bytes[3] != 0x12 || copy.small.c != 9)
        return 4;
    if ((b = copy).pair[1] != -3 || (1 ? b : a).nested.number != 35) return 5;
    if ((char *)&b.word - (char *)&b != 4 || b.marker || b.pair[0]) return 6;
    Outer c = { .nested = { .number = b.nested.number }, .small = { 1, 2, 3 } };
    int numbers[4] = { [1] = c.small.c, 8 };
    struct Tiny *literal = &(struct Tiny){.c = 9};
    if (configured.small.b != 4 || configured.pair[1] != -9 ||
        configured.nested.number != 13 || configured.marker ||
        initial_word.number != 0x04030201u) return 7;
    if (c.nested.number != 35 || numbers[0] || numbers[1] != 3 || numbers[2] != 8 ||
        numbers[3] || literal->c != 9 || (struct Tiny){.b = 6}.b != 6) return 8;
    if ((int[3]){1,2,3}[2] != 3 || sizeof((struct Tiny){.a = 5}) != 3) return 9;
    struct Tiny selected[3] = { [1].a = 2, [1].c = 8, [2] = {4, 5, 6} };
    a.nested.number = 16;
    if (selected[1].a != 2 || selected[1].b || selected[1].c != 8 ||
        selected[2].b != 5 || (1 ? b : a).nested.number != 35 ||
        (0 ? b : a).nested.number != 16) return 10;
    return b.nested.number + p->next->value;
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/aggregate.c" -o "$work/aggregate"
    status_is 42 "$work/aggregate"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/aggregate.c" -o "$work/reference-aggregate"
    status_is 42 "$work/reference-aggregate"
    "$compiler" -c "$work/aggregate.c" -o "$work/aggregate.o"
    "${REFERENCE_CC:-cc}" "$work/aggregate.o" -o "$work/linked-aggregate"
    status_is 42 "$work/linked-aggregate"
fi
cat >"$work/layout.c" <<'SRC'
struct Foreign { short code; char flag; long value; };
long access_foreign(struct Foreign *p) {
    p->flag = 5;
    p->value += p->code;
    return p->value;
}
SRC
cat >"$work/layout-host.c" <<'SRC'
struct Foreign { short code; char flag; long value; };
long access_foreign(struct Foreign *);
int main(void) {
    struct Foreign object = { .code = 7, .value = 35 };
    return access_foreign(&object) != 42 || object.flag != 5 || object.value != 42;
}
SRC
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/layout.c" -o "$work/layout.o"
    "${REFERENCE_CC:-cc}" "$work/layout-host.c" "$work/layout.o" -o "$work/layout"
    status_is 0 "$work/layout"
fi
printf 'struct Bad { struct Bad member; };\n' >"$work/broken.c"
reject 'member requires a complete object type' "$work/broken.c"
printf 'struct Bad { int x; short x; };\n' >"$work/broken.c"
reject 'duplicate member name' "$work/broken.c"
printf 'struct S { int x; }; int main(void) { struct S s; return s.y; }\n' >"$work/broken.c"
reject 'unknown member' "$work/broken.c"
printf 'int values[2] = {[2] = 1}; int main(void) { return 0; }\n' >"$work/broken.c"
reject 'array initializer index out of range' "$work/broken.c"
printf 'struct A { int x; }; struct B { int x; }; int main(void) { struct A a; struct B b; a = b; return 0; }\n' >"$work/broken.c"
reject 'incompatible aggregate assignment' "$work/broken.c"
printf 'struct S { int x; }; struct T { int x; }; int f(struct S x) { return x.x; } int main(void) { struct T x = {}; return f(x); }\n' >"$work/broken.c"
reject 'incompatible aggregate argument' "$work/broken.c"
printf 'struct S { int x; }; struct S f(void) { return 1; }\n' >"$work/broken.c"
reject 'incompatible aggregate return' "$work/broken.c"

cat >"$work/abi.h" <<'SRC'
#ifndef ABI_TEST_H
#define ABI_TEST_H
struct Three { char a, b, c; };
struct Pair { long a; int b; };
struct Large { long slots[5]; };
union Word { long whole; int parts[2]; };
struct Three tiny(struct Three a, int delta);
struct Pair pair(long a, long b, long c, long d, long e, struct Pair p, long f, long g);
struct Large large(long a, struct Large p, long b, long c, long d, long e, long f);
union Word flip(union Word x);
long more(long a, long b, long c, long d, long e, long f, short g, int h);
#endif
SRC
cat >"$work/abi-impl.c" <<'SRC'
#include "abi.h"
struct Three tiny(struct Three a, int delta) {
    a.c += delta;
    return a;
}
struct Pair pair(long a, long b, long c, long d, long e, struct Pair p, long f, long g) {
    p.a += a + b + c + d + e + f + g;
    p.b += f;
    return p;
}
struct Large large(long a, struct Large p, long b, long c, long d, long e, long f) {
    p.slots[0] += a + b + c + d + e + f;
    p.slots[4] += f;
    return p;
}
union Word flip(union Word x) {
    x.whole ^= 0x1122334455667788L;
    return x;
}
long more(long a, long b, long c, long d, long e, long f, short g, int h) {
    return a + b + c + d + e + f + g + h;
}
SRC
cat >"$work/abi-driver.c" <<'SRC'
#include "abi.h"
int main(void) {
    struct Three t = {1, 2, 3};
    struct Pair p = {10, -2};
    struct Large l = {{11, 22, 33, 44, 55}};
    union Word u = {.whole = 0x0102030405060708L};
    p = pair(1, 2, 3, 4, 5, p, 6, 7);
    if (p.a != 38 || p.b != 4) return 1;
    if (100 + large(1, l, 2, 3, 4, 5, 6).slots[0] != 132) return 2;
    l = large(1, large(1, l, 2, 3, 4, 5, 6), 2, 3, 4, 5, 6);
    if (l.slots[0] != 53 || l.slots[2] != 33 || l.slots[4] != 67) return 3;
    if (tiny(t, 1).a != 1 || tiny(tiny(t, 4), 5).c != 12 || t.c != 3) return 4;
    if (flip(u).whole != 0x1020304050607080L) return 5;
    if (more(1, 2, 3, 4, 5, 6, -7, -8) != 6) return 6;
    return p.a + p.b;
}
SRC
cat "$work/abi-impl.c" "$work/abi-driver.c" >"$work/abi-native.c"
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/abi-native.c" -o "$work/abi-native"
    status_is 42 "$work/abi-native"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x -c "$work/abi-impl.c" -o "$work/abi-gcc-impl.o"
    "${REFERENCE_CC:-cc}" -std=c2x -c "$work/abi-driver.c" -o "$work/abi-gcc-driver.o"
    "${REFERENCE_CC:-cc}" "$work/abi-gcc-driver.o" "$work/abi-gcc-impl.o" -o "$work/abi-reference"
    status_is 42 "$work/abi-reference"
    for opt in -O0 -Oz; do
        "$compiler" "$opt" -c "$work/abi-impl.c" -o "$work/abi-atom-impl.o"
        "$compiler" "$opt" -c "$work/abi-driver.c" -o "$work/abi-atom-driver.o"
        "${REFERENCE_CC:-cc}" "$work/abi-gcc-driver.o" "$work/abi-atom-impl.o" -o "$work/abi-gcc-call"
        "${REFERENCE_CC:-cc}" "$work/abi-atom-driver.o" "$work/abi-gcc-impl.o" -o "$work/abi-atom-call"
        status_is 42 "$work/abi-gcc-call"
        status_is 42 "$work/abi-atom-call"
    done
    cat >"$work/abi-variadic.c" <<'SRC'
#include <stdarg.h>
#include "abi.h"
long aggregate_varargs(long named, ...) {
    va_list list;
    va_start(list, named);
    struct Three a = va_arg(list, struct Three);
    struct Large b = va_arg(list, struct Large);
    struct Pair c = va_arg(list, struct Pair);
    int d = va_arg(list, int);
    va_end(list);
    return named + a.b + b.slots[4] + c.a + d;
}
SRC
    cat >"$work/abi-vararg-driver.c" <<'SRC'
#include "abi.h"
long aggregate_varargs(long named, ...);
int main(void) {
    struct Three a = {1, 2, 3};
    struct Large b = {{0, 1, 2, 3, 9}};
    struct Pair c = {10, 20};
    return aggregate_varargs(1, a, b, c, (short)20);
}
SRC
    "${REFERENCE_CC:-cc}" -std=c2x -c "$work/abi-variadic.c" -o "$work/abi-varargs.o"
    "$compiler" -c "$work/abi-vararg-driver.c" -o "$work/abi-vararg-driver.o"
    "${REFERENCE_CC:-cc}" "$work/abi-varargs.o" "$work/abi-vararg-driver.o" -o "$work/abi-vararg-driver"
    status_is 42 "$work/abi-vararg-driver"
fi

cat >"$work/callbacks.h" <<'SRC'
#ifndef CALLBACKS_HEADER
#define CALLBACKS_HEADER
typedef int Unary(int);
typedef Unary *Callback;
struct State { long values[3]; };
typedef struct State (*Transformer)(struct State, long);
Unary add_seven;
Callback choose(int flag);
int apply(int (*callback)(int n), int n);
int apply_declared(Unary callback, int n);
int adjust_callback(int callback(int), int n);
struct State change(struct State s, long delta);
#endif
SRC
cat >"$work/callback-impl.c" <<'SRC'
#include "callbacks.h"
int add_seven(int n) { return n + 7; }
int add_eight(int n) { return n + 8; }
Callback choose(int flag) {
    if (flag) return &add_seven;
    return add_eight;
}
int apply(int (*callback)(int n), int n) { return (*callback)(n); }
int apply_declared(Unary callback, int n) { return callback(n); }
int adjust_callback(int callback(int), int n) { return callback(n); }
struct State change(struct State s, long delta) {
    s.values[2] += delta;
    return s;
}
SRC
cat >"$work/callback-driver.c" <<'SRC'
#include "callbacks.h"
struct Table { int (*entry)(int); Callback entries[2]; };
Callback global_callback = &add_seven;
struct Table static_table = {.entry = add_seven, .entries = {[0] = add_seven, [0] = 0, [1] = &add_seven}};
int main(void) {
    if (global_callback(35) != 42 || static_table.entry(35) != 42 ||
        static_table.entries[0] || static_table.entries[1](35) != 42) return 6;
    auto first = &add_seven;
    int (*inline_callback)(int) = first;
    Callback null_cb = nullptr;
    null_cb = 0;
    if (null_cb || first != add_seven || add_seven != inline_callback) return 1;
    struct Table table = {.entry = inline_callback, .entries = {choose(0), choose(1)}};
    if (apply(table.entries[1], 35) != 42 || table.entry(35) != 42 ||
        apply_declared(add_seven, 35) != 42 || adjust_callback(add_seven, 35) != 42)
        return 2;
    if (choose(0)(34) != 42 || ((int (*)(int))table.entries[0])(34) != 42) return 3;
    Callback *slot = &inline_callback;
    if ((*slot)(35) != 42) return 4;
    struct State s = {{2, 3, 35}};
    Transformer fn = change;
    if (fn(s, 7).values[2] != 42 || s.values[2] != 35) return 5;
    return table.entries[1](35);
}
SRC
cat "$work/callback-impl.c" "$work/callback-driver.c" >"$work/callback-native.c"
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/callback-native.c" -o "$work/callback-native"
    status_is 42 "$work/callback-native"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x -c "$work/callback-impl.c" -o "$work/callback-gcc-impl.o"
    "${REFERENCE_CC:-cc}" -std=c2x -c "$work/callback-driver.c" -o "$work/callback-gcc-driver.o"
    for opt in -O0 -Oz; do
        "$compiler" "$opt" -c "$work/callback-driver.c" -o "$work/callback-atom-driver.o"
        "$compiler" "$opt" -c "$work/callback-impl.c" -o "$work/callback-atom-impl.o"
        "${REFERENCE_CC:-cc}" -pie "$work/callback-atom-driver.o" "$work/callback-gcc-impl.o" -o "$work/callback-atom-call"
        "${REFERENCE_CC:-cc}" -pie "$work/callback-gcc-driver.o" "$work/callback-atom-impl.o" -o "$work/callback-gcc-call"
        status_is 42 "$work/callback-atom-call"
        status_is 42 "$work/callback-gcc-call"
    done
fi
if [ -x /lib64/ld-linux-x86-64.so.2 ]; then
    cat >"$work/callback-libc.c" <<'SRC'
int puts(char *s);
int (*global_output)(char *) = puts;
int main(void) {
    int (*output)(char *) = puts;
    if (output != global_output) return 1;
    global_output("address from GOT");
    return 42;
}
SRC
    "$compiler" -lc "$work/callback-libc.c" -o "$work/callback-libc"
    status_is 42 "$work/callback-libc" >"$work/callback-libc-out"
    grep -Fx 'address from GOT' "$work/callback-libc-out" >/dev/null
fi
printf 'long f(long x) { return x; } int main(void) { int (*cb)(int) = f; return 0; }\n' >"$work/broken.c"
reject 'incompatible function pointer conversion' "$work/broken.c"
printf 'int main(void) { int (*cb)(int) = nullptr; return cb(); }\n' >"$work/broken.c"
reject 'wrong number of arguments' "$work/broken.c"
printf 'int (*global_cb)(int) = 5; int main(void) { return 0; }\n' >"$work/broken.c"
reject 'expected a function address or null pointer' "$work/broken.c"

cat >"$work/comments.c" <<'SRC'
/* pre */ # define/**/ PLUS(a,/**/b) a /**/+ b
#define PLUS(a,b) a  + b
#define VALUE 20 /* comment
  continued */ + 2
_Static_assert(__LINE__ == 5, "physical lines");
#if /**/defined(PLUS) && VALUE == 22 /* tail */
#define TEXT "/*...*/ //"
#endif /*tail*/
#if 0
/*
#endif
*/
#endif
#if !(1 ? 1 : (1,0)) || (0 && (1,0))
#error short circuit
#endif
#define STR(x) #x
int main(void) {
    if (TEXT[1] != '*' || STR(a/**/b)[1] != ' ') return 1;
    return PLUS(VALUE,1'2) /\
* continued */ + 8;
}
SRC
sed 's/$/\r/' "$work/comments.c" >"$work/comments-crlf.c"
for file in comments comments-crlf; do
    "$compiler" "$work/$file.c" -o "$work/$file"
    status_is 42 "$work/$file"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/comments.c" -o "$work/reference-comments"
    status_is 42 "$work/reference-comments"
fi
for definition in 'F(x) x + 2' 'F(x) x+ 1' 'F(y) y + 1' 'F(x,...) x + 1'; do
    printf '#define F(x) x + 1\n#define %s\n' "$definition" >"$work/broken.c"
    reject 'incompatible macro redefinition' "$work/broken.c"
done
printf '#if (0,1)\n#endif\n' >"$work/broken.c"
reject 'evaluated comma operator in #if' "$work/broken.c"

cat >"$work/macros.c" <<'SRC'
#define CAT(a,b) a ## b
#define EXPAND_CAT(a,b) CAT(a,b)
#define STR(x) #x
#define EXPAND_STR(x) STR(x)
#define VALUE 42
#define PREFIX item
#define EMPTY
#define ADD1(x) ((x) + 1)
#define FORWARD ADD1
#define PAIR(a,b) ((a) + (b))
#define CALL(f, ...) f(__VA_ARGS__)
#define SUM(first, ...) ((first) __VA_OPT__(+ (__VA_ARGS__)))
#define PACK(fmt, ...) fmt __VA_OPT__(,) __VA_ARGS__
#define JOINED item ## 42
#define SHL(a,b) ((a) < ## < (b))

int EXPAND_CAT(PREFIX, VALUE) = 42;
int add(int a, int b) { return a + b; }
int string_equal(char *a, char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
int main(void) {
    if (JOINED != 42 || CAT(item42,) != 42 || CAT(,item42) != 42 ||
        CAT(,)(42) != 42 || SHL(21, 1) != 42) return 1;
    if (FORWARD(41) != 42 || ADD1(ADD1(40)) != 42) return 2;
    if (CALL(add, 20,
             22) != 42 || SUM(40, 2) != 42 || SUM(42, EMPTY) != 42 ||
        SUM(42) != 42 || CALL(ADD1, 41) != 42) return 3;
    if (add(PACK(20, 22)) != 42) return 4;
    if (!string_equal(STR(a /* gap */ +   b), "a + b") ||
        !string_equal(STR(VALUE), "VALUE") ||
        !string_equal(EXPAND_STR(VALUE), "42") ||
        !string_equal(STR("a,b"), "\"a,b\"") ||
        !string_equal(STR(), "")) return 5;
    return EXPAND_CAT(PREFIX, VALUE);
}
SRC
"$compiler" "$work/macros.c" -o "$work/macros"
status_is 42 "$work/macros"
"$compiler" -E "$work/macros.c" >"$work/macro-expanded.c"
"$compiler" "$work/macro-expanded.c" -o "$work/macro-expanded"
status_is 42 "$work/macro-expanded"
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/macros.c" -o "$work/macro-reference"
    "${REFERENCE_CC:-cc}" -std=c2x "$work/macro-expanded.c" -o "$work/macro-reference-expanded"
    status_is 42 "$work/macro-reference"
    status_is 42 "$work/macro-reference-expanded"
fi

cat >"$work/rescan.c" <<'SRC'
#define QUOTE(x) #x
#define EXPAND(x) QUOTE(x)
#define EMPTY
#define N 2
#define INCR(x) x+1
#define V(...) head ## __VA_OPT__(tail) ## End
#define Q(...) #__VA_OPT__(a+b __VA_ARGS__)
#define R(...) __VA_OPT__(__VA_ARGS__) ## 42
#define ORDER(...) ab ## __VA_OPT__(X Y) ## cd
#define A() A
#define AGAIN(x) x()
#define ADD(x,y) ((x)+(y))
#define START ADD(
#define OUTER START (15+
#define PICK(a,b,c,d,e,f,g,h,i,j,k,l,...) l __VA_OPT__(+ __VA_ARGS__)
#define MULTI(...) __VA_OPT__(x ## y)
#define xy 42
int headEnd = 1, headtailEnd = 2;
int equal_text(char *s, char *t) {
    while (*s && *s == *t) {s++; t++;}
    return *s == *t;
}
int main(void) {
    if (V() != 1 || V(EMPTY) != 1 || V(0) != 2) return 1;
    if (R() != 42 || R(N) != 242 || MULTI(1) != 42) return 2;
    if (!equal_text(Q(), "") || !equal_text(Q(N), "a+b 2")) return 3;
    if (!equal_text(EXPAND(INCR(N)), "2+1") || !equal_text(EXPAND(a/**/+b), "a +b")) return 4;
    if (!equal_text(EXPAND(ORDER(1)), "abX Ycd") || !equal_text(EXPAND(ORDER()), "abcd")) return 5;
    if (!equal_text(EXPAND(AGAIN(A())), "A()")) return 6;
    if (START 20,22) != 42 || OUTER 5),22) != 42) return 7;
    if (PICK(1,2,3,4,5,6,7,8,9,10,11,40,2) != 42) return 8;
    return 42;
}
#define LAST(p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16, p17, p18, p19, p20, p21, p22, p23, p24, p25, p26, p27, p28, p29, p30, p31, p32, p33, p34, p35, p36, p37, p38, p39, p40, p41, p42, p43, p44, p45, p46, p47, p48, p49, p50, p51, p52, p53, p54, p55, p56, p57, p58, p59, p60, p61, p62, p63, p64, p65, p66, p67, p68, p69, p70, p71, p72, p73, p74, p75, p76, p77, p78, p79, p80, p81, p82, p83, p84, p85, p86, p87, p88, p89, p90, p91, p92, p93, p94, p95, p96, p97, p98, p99, p100, p101, p102, p103, p104, p105, p106, p107, p108, p109, p110, p111, p112, p113, p114, p115, p116, p117, p118, p119, p120, p121, p122, p123, p124, p125, p126) p126
static_assert(LAST(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126) == 126);
SRC
"$compiler" "$work/rescan.c" -o "$work/rescan"
status_is 42 "$work/rescan"
"$compiler" -E "$work/rescan.c" >"$work/rescan-expanded.c"
"$compiler" "$work/rescan-expanded.c" -o "$work/rescan-expanded"
status_is 42 "$work/rescan-expanded"
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/rescan.c" -o "$work/rescan-host"
    status_is 42 "$work/rescan-host"
fi
echo '#define BAD(...) __VA_OPT__(__VA_OPT__(x))' >"$work/broken.c"
reject 'invalid __VA_OPT__' "$work/broken.c"
echo '#define BAD(...) __VA_OPT__(x ##)' >"$work/broken.c"
reject 'misplaced macro token paste' "$work/broken.c"
echo '#define BAD(x) __VA_ARGS__' >"$work/broken.c"
reject '__VA_ARGS__ requires a variadic macro' "$work/broken.c"
echo '#define BAD(...) __VA_OPT__(x' >"$work/broken.c"
reject 'unterminated __VA_OPT__' "$work/broken.c"
printf '#define F(x) x\n#define START F(\nSTART 42\n' >"$work/broken.c"
reject 'unterminated macro argument list' "$work/broken.c"

cat >"$work/interop.c" <<'SRC'
typedef long cell;
int host_add(int n);
int printf(char *format, ...);
constexpr int initialized = 7;
cell buffer[2];
int from_atom(int n) {
    buffer[1] = host_add(n);
    return *&initialized + buffer[1];
}
int show(int n) {
    return printf("result: %d\n", n);
}
SRC
cat >"$work/host.c" <<'SRC'
int from_atom(int n);
int show(int n);
int host_add(int n) { return n + 5; }
int main(void) {
    int result = from_atom(30);
    show(result);
    return result != 42;
}
SRC
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    for opt in -O0 -Oz; do
        "$compiler" "$opt" -c "$work/interop.c" -o "$work/interop.o"
        "${REFERENCE_CC:-cc}" "$work/host.c" "$work/interop.o" -o "$work/interop"
        test "$("$work/interop")" = 'result: 42'
    done
fi

if [ -x /lib64/ld-linux-x86-64.so.2 ]; then
    cat >"$work/native-libc.c" <<'SRC'
int printf(char *format, ...);
long strlen(char *text);
int main(void) {
    printf("length: %ld\n", strlen("abc"));
    return 42;
}
SRC
    "$compiler" -lc "$work/native-libc.c" -o "$work/native-libc"
    status_is 42 "$work/native-libc" >"$work/libc-out"
    grep -Fx 'length: 3' "$work/libc-out" >/dev/null
    cat >"$work/vprintf.c" <<'SRC'
#include <stdarg.h>
int vprintf(char *fmt,va_list ap);
int emit(char *fmt,...) {
    va_list ap;
    va_start(ap);
    int n=vprintf(fmt,ap);
    va_end(ap);
    return n;
}
int main(void){return emit("%d %s %ld %d %d %d %d\n",1,"two",3L,4,5,6,7);}
SRC
    "$compiler" -lc "$work/vprintf.c" -o "$work/vprintf"
    status_is 16 "$work/vprintf" >"$work/libc-out"
    grep -Fx '1 two 3 4 5 6 7' "$work/libc-out" >/dev/null
fi

cat > "$work/where.h" <<'SRC'
#line 90 "synthetic-header.h"
static_assert(__LINE__ == 90);
char header_file[] = __FILE__;
#define HERE __LINE__
SRC
cat > "$work/where.c" <<'SRC'
#define SET 008
#define NAME "virtual/parent.c"
#define S(x) #x
#define STR(x) S(x)
#define BOTH(x) __LINE__,x
#if !defined(__LINE__) || !defined(__FILE__) || !defined(__DATE__) || !defined(__TIME__)
#error missing location macros
#endif
#line SET NAME
static_assert(__LINE__ == 8);
#include "where.h"
static_assert(HERE == 10);
int pairs[] = { BOTH(
    __LINE__
), __LINE__, \
   __LINE__ };
#line 200
char filename[] = __FILE__;
char number_text[] = STR(HERE);
#define IGNORE(x) _Pragma(#x)
IGNORE(vendor test)
#pragma vendor other
#if __LINE__ != 205
#error line mismatch
#endif
int same(char *x, char *y) { while (*x && *x == *y) { x++; y++; } return *x == *y; }
int main(void) {
    if (!same(filename, "virtual/parent.c") || !same(header_file, "synthetic-header.h")) return 1;
    if (!same(number_text, "201")) return 2;
    if (pairs[0]!=11 || pairs[1]!=12 || pairs[2]!=13 || pairs[3]!=14) return 3;
    if (sizeof __DATE__ != 12 || sizeof __TIME__ != 9) return 4;
    return 42;
}
SRC
"$compiler" "$work/where.c" -o "$work/where"
status_is 42 "$work/where"
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/where.c" -o "$work/where-host"
    status_is 42 "$work/where-host"
fi
cat > "$work/predefined.c" <<'SRC'
#if __STDC__ != 1 || __STDC_VERSION__ != 202311L || __STDC_HOSTED__ != 0
#error unexpected language profile
#endif
#ifndef __LINE__
#error missing line
#endif
#ifdef __FILE__
static_assert(sizeof(__FILE__) > 1);
#endif
int main(void) { return 42; }
SRC
"$compiler" "$work/predefined.c" -o "$work/predefined"
status_is 42 "$work/predefined"
printf '#line 700 "alias.c"\n#error intentional\n' > "$work/broken.c"
reject 'alias.c:700:' "$work/broken.c"
printf '#line 2147483647\n__LINE__\n' > "$work/max-line.c"
"$compiler" -E "$work/max-line.c" > "$work/max-line.out"
grep -Fw 2147483647 "$work/max-line.out" >/dev/null
for n in 0 2147483648 12L 0x10; do
    echo "#line $n" > "$work/broken.c"
    reject 'invalid #line number' "$work/broken.c"
done
echo '#line 40 3' > "$work/broken.c"
reject 'unexpected text after #line' "$work/broken.c"
echo '#undef __FILE__' > "$work/broken.c"
reject 'cannot undefine predefined macro' "$work/broken.c"
echo '#define __LINE__ 4' > "$work/broken.c"
reject 'cannot redefine predefined macro' "$work/broken.c"
echo '_Pragma(12)' > "$work/broken.c"
reject 'expected a string literal in _Pragma' "$work/broken.c"

cat > "$work/splice.c" <<'SRC'
#define CHECK(a,b) ((a) < \
(b))
int ma\
in(void) {
    // ignore the next line \
    return 1;
    unsigned x = 3;
    if (CHECK(x, 2)) return 2;
    do { x = x - 1; } while (x > 0);
    if ((x == 0 || x == 1) && "a\
b"[1] == 'b') return 42;
    return 3;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/splice.c" -o "$work/splice"
    status_is 42 "$work/splice"
done
sed 's/$/\r/' "$work/splice.c" > "$work/crlf.c"
"$compiler" "$work/crlf.c" -o "$work/crlf"
status_is 42 "$work/crlf"

cat > "$work/generic.c" <<'SRC'
static_assert(_Generic(0, int: 1, default: 0));
static_assert(_Generic(0L, default: 2, int: 3) == 2);
int main(void) {
    int x = 0;
    unsigned u = 0;
    long n = -128;
    int y = 0;
    _Generic(y++, default: y++, int: x, long: y++) = 40;
    if (y) return 3;
    if (x != 40 || (u - 1) < 127 || (x - 42) >= 0) return 1;
    if (n != -128 || ((n & 127) | 3) != 3 || (n ^ -1) != 127) return 2;
    return x + _Generic("a", char *: _Generic(u, unsigned: 2), default: x++);
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/generic.c" -o "$work/generic"
    status_is 42 "$work/generic"
done
echo 'int f(void){return _Generic(1, long: 0);}' > "$work/broken.c"
reject 'no matching generic type' "$work/broken.c"
echo 'int f(void){return _Generic(1, int: 0, signed int: 1);}' > "$work/broken.c"
reject 'duplicate generic type' "$work/broken.c"
echo 'int f(void){return _Generic(1, default: 0, default: 1);}' > "$work/broken.c"
reject 'duplicate generic default' "$work/broken.c"

printf '#if 10 / 0\n#endif\n' > "$work/broken.c"
reject 'invalid arithmetic in #if' "$work/broken.c"
printf '#if 1 || (3 + )\n#endif\n' > "$work/broken.c"
reject 'expected expression in #if' "$work/broken.c"

printf '\000\134\012\377' > "$work/raw"
: > "$work/empty"
cat > "$work/resource.h" <<'SRC'
#define RAW "raw"
#if !defined(__has_embed) || !__has_include(RAW) || __has_include("missing")
#error file probes
#endif
#if __has_embed(RAW) != __STDC_EMBED_FOUND__ || __has_embed("missing") != __STDC_EMBED_NOT_FOUND__
#error resource status
#endif
#if __has_embed("empty") != __STDC_EMBED_EMPTY__ || __has_embed(RAW limit(0)) != 2
#error empty resource
#endif
unsigned char bytes[6] = {
#embed RAW prefix(1,) suffix(,2)
};
unsigned char head[2] = {
#embed RAW __limit__(1+1)
};
int fallback =
#embed "empty" if_empty((40 + 2))
;
SRC
cat > "$work/resource.c" <<'SRC'
#define HEADER "resource.h"
#include HEADER
int main(void) {
    if (bytes[0] != 1 || bytes[1] || bytes[2] != 92 || bytes[3] != 10) return 1;
    if (bytes[4] != 255 || bytes[5] != 2 || head[0] || head[1] != 92) return 2;
    return fallback;
}
SRC
"$compiler" "$work/resource.c" -o "$work/embed"
status_is 42 "$work/embed"
"$compiler" -E "$work/resource.c" > "$work/expanded.c"
"$compiler" "$work/expanded.c" -o "$work/embed"
status_is 42 "$work/embed"
status_is 1 "$compiler" "$work/resource.c" -o "$work/raw" 2>"$work/error"
grep -F 'output path matches an input' "$work/error" >/dev/null
printf '#embed "missing"\n' > "$work/broken.c"
reject 'cannot open embed input' "$work/broken.c"
printf '#embed "raw" limit(-1)\n' > "$work/broken.c"
reject 'invalid embed limit' "$work/broken.c"

cat > "$work/layout.c" <<'SRC'
struct Packet { char kind; alignas(8) int data[]; };
struct Record { char a; _Alignas(16) char b; };
static_assert(sizeof(struct Packet) == 8);
static_assert(alignof(struct Packet) == 8);
static_assert(sizeof(struct Record) == 32);
static_assert(alignof(struct Record) == 16);
char pad = 1;
alignas(16) char g = 2;
_Alignas(16) char bss_byte;
alignas(struct Record) unsigned char storage[32];
int main(void) {
    char c = 3;
    alignas(0) alignas(16) char local = 4;
    struct Record r = {1,2};
    struct Packet *p = (struct Packet *)storage;
    p->kind = 2;
    p->data[1] = 40;
    if (((unsigned long)&local | (unsigned long)&g | (unsigned long)&bss_byte |
         (unsigned long)&r.b | (unsigned long)storage) & 15) return 1;
    if ((char *)p->data - (char *)p != 8 || (char *)&r.b - (char *)&r != 16) return 2;
    if (g + c + local + r.b != 11) return 3;
    return p->kind + p->data[1];
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/layout.c" -o "$work/layout"
    status_is 42 "$work/layout"
done
"$compiler" -c "$work/layout.c" -o "$work/layout.o"
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" "$work/layout.o" -o "$work/layout"
    status_is 42 "$work/layout"
fi
echo 'struct F { int a[]; };' > "$work/broken.c"
reject 'invalid flexible array member' "$work/broken.c"
echo 'struct F { int x; char a[]; int y; };' > "$work/broken.c"
reject 'flexible array must be last' "$work/broken.c"
echo 'struct F { int x; char a[]; } obj[2];' > "$work/broken.c"
reject 'array of flexible structures' "$work/broken.c"
echo 'struct F { int x; char a[]; } obj = {1,{2}};' > "$work/broken.c"
reject 'cannot initialize flexible array' "$work/broken.c"
echo 'struct F { int x; char a[]; } obj; int f(void){return sizeof(obj.a);}' > "$work/broken.c"
reject 'sizeof of flexible array' "$work/broken.c"
echo 'alignas(2) long x;' > "$work/broken.c"
reject 'alignment weaker than natural alignment' "$work/broken.c"
echo 'alignas(3) int x;' > "$work/broken.c"
reject 'unsupported alignment' "$work/broken.c"

cat > "$work/anonymous.c" <<'SRC'
struct Packet {
    char tag;
    union {
        struct { int lo, hi; };
        long whole;
        unsigned char raw[8];
    };
    struct { short tail; char bytes[2]; };
};
static_assert(sizeof(struct Packet) == 24);
static_assert(alignof(struct Packet) == 8);
struct Packet global_packet = {.hi = 12, .lo = 13, .bytes[1] = 4};
struct Outer { char pad; struct Packet item; };
struct Outer nested = {.item.tail = 6, .item.lo = 7};
int main(void) {
    struct Packet a = {1, {{2,3}}, {4,{5,6}}};
    struct Packet b = {.lo = 7, 8, {9,{10,11}}};
    struct Packet *p = &a;
    if (p->hi != 3 || p->tail != 4 || p->bytes[1] != 6) return 1;
    if (b.hi != 8 || b.tail != 9 || b.bytes[0] != 10) return 2;
    if ((char *)&p->lo - (char *)p != 8 || (char *)&b.tail - (char *)&b != 16) return 3;
    p->whole = 42;
    if (p->raw[0] != 42 || p->lo != 42 || p->hi) return 4;
    return global_packet.lo + global_packet.hi + global_packet.bytes[1] + nested.item.tail + nested.item.lo;
}
SRC
"$compiler" "$work/anonymous.c" -o "$work/anonymous"
status_is 42 "$work/anonymous"
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c11 -Dstatic_assert=_Static_assert -Dalignof=_Alignof "$work/anonymous.c" -o "$work/reference"
    status_is 42 "$work/reference"
fi
echo 'struct S { int x; union { struct { int x; }; }; };' > "$work/broken.c"
reject 'duplicate member name' "$work/broken.c"
echo 'struct S { union { int x; }; int x; };' > "$work/broken.c"
reject 'duplicate member name' "$work/broken.c"

cat > "$work/strings.c" <<'SRC'
alignas(16) char name[] = {"a\0" "b",};
unsigned char bytes[3] = "\377\x80!";
struct S { char a[5]; char b[2]; } g = { "x", {"yz"} };
static_assert(sizeof(name) == 4);
int main(void) {
    char word[] = "ab" "cd";
    char exact[2] = "ok";
    unsigned char extra[6] = { "a\x42", };
    if (sizeof(word) != 5 || word[4] || word[3] != 'd') return 1;
    if (name[1] || name[2] != 'b' || name[3] || ((long)name & 15)) return 2;
    if (bytes[0] != 255 || bytes[1] != 128 || bytes[2] != '!') return 3;
    if (exact[1] != 'k' || extra[1] != 66 || extra[5]) return 4;
    if (g.a[4] || g.b[1] != 'z') return 5;
    name[0] = 42;
    return name[0];
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/strings.c" -o "$work/strings"
    status_is 42 "$work/strings"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/strings.c" -o "$work/strings.o"
    "${REFERENCE_CC:-cc}" "$work/strings.o" -o "$work/refstrings"
    status_is 42 "$work/refstrings"
fi
echo 'char small[1] = "ab";' > "$work/broken.c"
reject 'string too long for character array' "$work/broken.c"
echo 'char bad[] = "\x100";' > "$work/broken.c"
reject 'escape exceeds byte range' "$work/broken.c"

cat > "$work/declarations.c" <<'SRC'
typedef int Int, *Ptr, Unary(int);
int inc(int), twice(int), base = 2, data[2] = {3,4};
int (*callback)(int) = inc, other = 5;
struct Pair { int a,b; } left = {1,2}, right = {.b=3};
char first[] = "a", second[] = "bc";
int inc(int x) { return x + 1; }
int twice(int x) { return x * 2; }
int main(void) {
    typedef Int Num, *Pointer;
    Num x = base, *p = &x, a[2] = {*p, x+1}, y = a[1];
    Pointer q = p;
    Unary *fn = twice, *next = callback;
    int sum = 0, z = (*q, y);
    for (int i = 0, n = 3; i < n; i++) sum += i;
    if (sizeof(first) != 2 || sizeof(second) != 3 || z != 3) return 1;
    return fn(10) + next(3) + sum + data[1] + other + left.b + right.b + 1;
}
SRC
"$compiler" "$work/declarations.c" -o "$work/decl"
status_is 42 "$work/decl"
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c11 "$work/declarations.c" -o "$work/refdecl"
    status_is 42 "$work/refdecl"
fi
cat > "$work/unnamed.c" <<'SRC'
struct Pair { long x,y; };
int take(int, struct Pair, int x, int, int, int, int y) { return x + y; }
int main(void) {
    struct Pair p = {1,2};
    return take(1,p,20,4,5,6,22);
}
SRC
"$compiler" "$work/unnamed.c" -o "$work/unnamed"
status_is 42 "$work/unnamed"
echo 'int f(void){int x, x;}' > "$work/broken.c"
reject 'duplicate local declaration' "$work/broken.c"
echo 'int f(void){auto a=1,b=2;}' > "$work/broken.c"
reject 'invalid auto declarator' "$work/broken.c"
echo 'int a, f(void) {return 1;}' > "$work/broken.c"
reject 'function definition in declaration list' "$work/broken.c"

cat > "$work/elision.c" <<'SRC'
struct Pair { int x,y; };
struct Item { struct Pair p; int a[3]; unsigned b:4; };
int matrix[][3] = {1,2,3,4, [3][1]=5,6,7,[1][2]=8};
int sparse[] = {[7]=99, [2]=3,4};
char letters[]={'x','y',0};
char words[][4]={"abc","def"};
struct Item table[] = {1,2,3,4,5,6, [2].p.y=7,8,9,10,11};
int calls;
int nextval(void){ return ++calls; }
int main(void) {
    if (sizeof matrix != 60 || matrix[3][2]!=6 || matrix[4][0]!=7 || matrix[1][2]!=8) return 1;
    if (sizeof sparse!=32 || sparse[3]!=4 || sparse[6] || sparse[7]!=99) return 2;
    if (letters[1]!='y' || words[1][1]!='e') return 3;
    if (sizeof table != 3*sizeof(struct Item) || table[0].b!=6 || table[2].a[0]!=8 || table[2].b!=11) return 4;
    struct Pair p = {10,20};
    struct Item local[] = {p, nextval(),2,3,4, nextval(), nextval(), 5,6,7,8};
    if (calls!=3 || local[0].p.y!=20 || local[1].p.x!=2 || local[1].b!=8) return 5;
    int a[][2] = { [1][1]=4,5,6, [0]={7,8} };
    if(sizeof a!=24 || a[2][1]!=6 || a[1][0] || a[0][0]!=7) return 6;
    alignas(16) char names[][5]={"hi","ok"};
    if ((long)names%16 || names[0][2] || names[1][1]!='k') return 7;
    int *values = (int[]){1,[4]=5,6};
    if (values[2] || values[5]!=6 || sizeof (int[]){1,2,3} != 12) return 8;
    int nested[] = {(int[]){9,10}[1], (int[]){[2]=7}[2]};
    if (nested[0]!=10 || nested[1]!=7) return 9;
    int (*ops[])(void) = {nextval, nextval};
    if (sizeof ops != 16 || ops[1]() != 4) return 10;
    return 42;
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/elision.c" -o "$work/elision"
    status_is 42 "$work/elision"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "${REFERENCE_CC:-cc}" -std=c2x "$work/elision.c" -o "$work/elision-host"
    status_is 42 "$work/elision-host"
fi
cat >"$work/incomplete.c" <<'SRC'
typedef int Row[];
extern Row a;
int (*p)[] = &a;
int b[];
int *bp = b;
int first(Row *r) { return (*r)[0]; }
extern int a[3];
int a[] = {20};
int b[] = {22, 3};
int c[];
extern int c[5];
int d[];
extern int (*q)[];
int (*q)[3] = &a;
int main(void) {
    Row local = {1, 2};
    Row *u = &a;
    int (*v)[3] = &a;
    if (sizeof(a) != 12 || sizeof(b) != 8 || sizeof(c) != 20 || sizeof(local) != 8) return 1;
    if (sizeof(*q) != 12 || sizeof(*(1 ? u : v)) != 12) return 2;
    if (a[2] || c[4] || sizeof(*(0 ? v : u)) != 12) return 3;
    return first(p) + bp[0] + d[0];
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/incomplete.c" -o "$work/incomplete"
    status_is 42 "$work/incomplete"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/incomplete.c" -o "$work/incomplete.o"
    "${REFERENCE_CC:-cc}" "$work/incomplete.o" -o "$work/incomplete"
    status_is 42 "$work/incomplete"
fi
echo 'extern int x[]; int f(void){return sizeof x;}' >"$work/broken.c"
reject 'sizeof requires a complete object type' "$work/broken.c"
echo 'int x[]; int f(void){return sizeof x;}' >"$work/broken.c"
reject 'sizeof requires a complete object type' "$work/broken.c"
echo 'static int x[];' >"$work/broken.c"
reject 'incomplete array with internal linkage' "$work/broken.c"
echo 'int f(int (*)[]); int f(int (*)[3]); int f(int (*)[4]);' >"$work/broken.c"
reject 'conflicting function declaration' "$work/broken.c"
echo 'extern int (*p)[]; extern int (*p)[3]; extern int (*p)[4];' >"$work/broken.c"
reject 'conflicting global type' "$work/broken.c"
echo 'int a[] = {};' > "$work/broken.c"
reject 'empty initializer cannot determine array size' "$work/broken.c"
echo 'int a[2][] = {{1}};' > "$work/broken.c"
reject 'incomplete inner array' "$work/broken.c"
echo 'int a[][2] = {[3][2] = 1};' > "$work/broken.c"
reject 'array initializer index out of range' "$work/broken.c"
echo 'int a[] = {[-1]=1};' > "$work/broken.c"
reject 'array initializer index out of range' "$work/broken.c"
echo 'int a[1][2] = {1,2,3};' > "$work/broken.c"
reject 'array initializer index out of range' "$work/broken.c"

cat > "$work/fields.h" <<'SRC'
#ifndef FIELDS_H
#define FIELDS_H
struct Bits {
    unsigned a:3;
    signed b:5;
    unsigned :2;
    unsigned c:9;
    bool flag:1;
    unsigned :0;
    unsigned d:20;
    unsigned e:14;
    char tail;
};
struct Bits change(struct Bits x);
#endif
SRC
cat > "$work/fields-impl.c" <<'SRC'
#include "fields.h"
struct Bits change(struct Bits x) {
    x.c += x.a;
    x.b--;
    x.e ^= 7;
    return x;
}
SRC
cat > "$work/fields-main.c" <<'SRC'
#include "fields.h"
#include <stddef.h>
static_assert(sizeof(struct Bits) == 12);
static_assert(offsetof(struct Bits, tail) == 10);
struct Bits original = {5, -3, 300, true, 50000, 16, 42};
struct Box { struct Bits inner; } box = {.inner.b=-5, .inner.flag=true};
int main(void) {
    struct Bits x = change(original);
    if (x.a != 5 || x.b != -4 || x.c != 305 || x.e != 23) return 1;
    if (!x.flag || x.d != 50000 || x.tail != 42) return 2;
    if (box.inner.b != -5 || !box.inner.flag) return 3;
    struct Bits y = {.b=-2,.a=7,.d=x.d,.tail=13};
    if (y.a++ != 7 || y.a || y.b != -2) return 4;
    if ((y.b = -13) != -13 || ++y.b != -12 || y.a) return 5;
    y.c = x.c; y.d >>= 2;
    if (y.b != -12 || y.c != 305 || y.d != 12500 || y.tail != 13) return 6;
    union U { unsigned a:4; unsigned b:8; } u = {.b=0xab};
    u.a = 4;
    if (u.b != 0xa4) return 7;
    return 42;
}
SRC
cat "$work/fields-impl.c" "$work/fields-main.c" > "$work/fields.c"
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/fields.c" -o "$work/fields"
    status_is 42 "$work/fields"
    if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
        "$compiler" "$opt" -c "$work/fields-impl.c" -o "$work/fields-impl.o"
        "$compiler" "$opt" -c "$work/fields-main.c" -o "$work/fields-main.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/fields-impl.c" "$work/fields-main.o" -o "$work/fields-atom"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/fields-main.c" "$work/fields-impl.o" -o "$work/fields-host"
        status_is 42 "$work/fields-atom"
        status_is 42 "$work/fields-host"
    fi
done

if command -v "${REFERENCE_CC:-cc}" >/dev/null && command -v python3 >/dev/null; then
    python3 tests/bitfields.py > "$work/probes.c"
    cat > "$work/emit.c" <<'SRC'
#include <stdio.h>
void emit_bytes(void *p, long n) {
    fwrite(&n, sizeof n, 1, stdout);
    fwrite(p, 1, n, stdout);
}
SRC
    "${REFERENCE_CC:-cc}" -std=c2x "$work/probes.c" "$work/emit.c" -o "$work/probes-host"
    "$compiler" -c "$work/probes.c" -o "$work/probes.o"
    "${REFERENCE_CC:-cc}" "$work/probes.o" "$work/emit.c" -o "$work/probes-atom"
    "$work/probes-host" > "$work/layout-host.bin"
    "$work/probes-atom" > "$work/layout-atom.bin"
    test -s "$work/layout-host.bin"
    cmp "$work/layout-host.bin" "$work/layout-atom.bin"
fi

cat >"$work/bit-edges.c" <<'SRC'
struct Wide { unsigned long low:1, high:63, all:64; };
struct Wide wide = {.all=~0ul, .high=0x7ffffffffffffffful, .low=1};
struct Outer { char c; struct { signed a:6; unsigned b:2; }; };
int main(void) {
    struct Wide *p = &wide;
    if (p->all != ~0ul || p->high != (~0ul >> 1)) return 1;
    p->high++; p->all--;
    if (p->high || !p->low || p->all != ~1ul) return 2;
    struct Outer s = {.c=40, .a={-32}, .b=3};
    if (s.a++ != -32 || s.a != -31 || s.b != 3) return 3;
    s.b = s.a = 2;
    if (s.a != 2 || s.b != 2) return 4;
    struct Mixed { char tag; unsigned x:7; signed y:9; char end; };
    struct Mixed m = {10, 90, -4, 32};
    m.x++; m.y *= 2;
    if (m.x != 91 || m.y != -8 || m.end != 32) return 5;
    return m.tag + m.end;
}
SRC
"$compiler" "$work/bit-edges.c" -o "$work/bit-edges"
status_is 42 "$work/bit-edges"
for field in 'unsigned x:0' 'int x:-1' 'bool x:2' 'unsigned x:33' 'unsigned _BitInt(7) b:8'; do
    echo "struct S { $field; };" > "$work/broken.c"
    reject 'invalid bit-field width' "$work/broken.c"
done
for field in 'float x:1' 'int *p:1' 'int a[2]:1' 'alignas(4) int a:1'; do
    echo "struct S { $field; };" > "$work/broken.c"
    reject 'invalid bit-field type or alignment' "$work/broken.c"
done
echo 'struct S { unsigned x:3; } s; void f(void) { &s.x; }' > "$work/broken.c"
reject 'cannot take address of bit-field' "$work/broken.c"
echo 'struct S { unsigned x:3; } s; int f(void) { return sizeof s.x; }' > "$work/broken.c"
reject 'sizeof applied to bit-field' "$work/broken.c"
echo 'struct S { unsigned x:3; }; int f(void) { return __builtin_offsetof(struct S,x); }' > "$work/broken.c"
reject 'offsetof applied to bit-field' "$work/broken.c"
echo 'struct S { unsigned x:3; } s; typeof(s.x) bad;' > "$work/broken.c"
reject 'typeof applied to bit-field' "$work/broken.c"

cat > "$work/dyn-impl.c" <<'SRC'
int sum(int, int, int [*][*]);
int sum(int n, int m, int a[n][m]) {
    int (*p)[m] = a;
    if (sizeof *p != 4*m || sizeof a[0] != 4*m) return 1;
    if (p+n-a != n || a-(n+p) != -n) return 2;
    int total=0;
    for(int i=0;i<n;i++,p++) {
        for(int j=0;j<m;j++) total += (*p)[j];
    }
    if ((--p)[0][1] != 22 || (p-1)[0][0]!=20) return 3;
    return total;
}
SRC
cat > "$work/dyn-driver.c" <<'SRC'
int sum(int, int, int [*][*]);
int calls;
int bound_value(int n) { calls++; return n; }
int access_row(int m, int a[static 2][bound_value(m)]) { return a[1][1]; }
int run(int n, int m) {
    int a[n++][m++] = {};
    if(sizeof a != 24 || sizeof *a != 12 || n!=3 || m!=4) return 4;
    a[0][0] = 20;
    a[1][1] = 22;
    int (*q)[n] = a;
    int i=0;
    if (sizeof q[i++] != 12 || i!=1) return 5;
    int b[2][m][n];
    b[1][3][2] = 8;
    if(sizeof b != 96 || b[1][3][2]!=8) return 6;
    if (access_row(n, a) != 22 || calls != 1) return 7;
    int (*all)[2][n] = &a;
    if (sizeof *all != 24 || (*all)[1][1]!=22) return 8;
    void *raw = a;
    if (((int (*)[n])raw)[1][1] != 22) return 9;
    if (alignof(int[n++]) != alignof(int) || n != 3) return 10;
    typeof(int[n]) row = {};
    if (sizeof row != 12 || row[2]) return 11;
    return sum(2,3,a);
}
int main(void) {return run(2,3);}
SRC
cat "$work/dyn-impl.c" "$work/dyn-driver.c" > "$work/dynamic-arrays.c"
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/dynamic-arrays.c" -o "$work/dynamic-arrays"
    status_is 42 "$work/dynamic-arrays"
    if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
        "$compiler" "$opt" -c "$work/dyn-impl.c" -o "$work/dyn-impl.o"
        "$compiler" "$opt" -c "$work/dyn-driver.c" -o "$work/dyn-driver.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/dyn-driver.c" "$work/dyn-impl.o" -o "$work/dyn-host"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/dyn-impl.c" "$work/dyn-driver.o" -o "$work/dyn-atom"
        status_is 42 "$work/dyn-host"
        status_is 42 "$work/dyn-atom"
    fi
done
echo 'int f(int n) { return _Generic(0, int (*)[n]: 1, default: 2); }' > "$work/broken.c"
reject 'variably modified generic type' "$work/broken.c"
echo 'int f(int a[*]) { return 0; }' > "$work/broken.c"
reject 'unspecified array bound in definition' "$work/broken.c"
echo 'void f(int n) { goto L; int (*p)[n]; L: ; }' > "$work/broken.c"
reject 'jump into scope of variable length array' "$work/broken.c"
echo 'void f(int n) { int a[n][2]; int (*p)[3] = a; }' > "$work/broken.c"
reject 'incompatible object pointer conversion' "$work/broken.c"

cat > "$work/vla.c" <<'SRC'
int plus(int x) { return x+1; }
int run(int n) {
    typedef int Row[n++];
    Row x = {};
    typeof(x) y;
    y[6] = 9;
    if (n != 8 || sizeof(Row) != 28 || sizeof y != 28 || y[6] != 9) return 4;
    if (sizeof(int[n++]) != 32 || n != 9) return 5;
    n=7;
    int a[n++] = {};
    if (n != 8 || sizeof a != 28 || a[5]) return 1;
    a[6] = 40;
    for (int i=0;i<5000;i++) {
        long b[n*100] = {};
        b[n*100-1] = plus(i);
        if (b[n*100-1]!=i+1) return 2;
        if (i%2) continue;
        while (1) {
            int row[n][3];
            row[n-1][2] = i;
            if (sizeof row != 96 || row[n-1][2] != i) return 3;
            break;
        }
    }
    int k=0;
again:
    if (k++ < 4000) {
        int c[n*100];
        c[0]=k;
        goto again;
    }
    return a[6]+2;
}
int main(void) { return run(7); }
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/vla.c" -o "$work/vla"
    (ulimit -s 2048; status_is 42 "$work/vla")
done
for code in 'void f(int n) { goto L; int a[n]; L: ; }' \
    'void f(int n) { switch(n) { int a[n]; case 1: ; } }' \
    'void f(int n) { int a[n]; goto L; int b[n]; L: ; }' \
    'void f(int n) { goto L; typedef int A[n]; L: ; }'; do
    echo "$code" > "$work/broken.c"
    reject 'jump into scope of variable length array' "$work/broken.c"
done
echo 'void f(int n) { int a[n] = {1}; }' > "$work/broken.c"
reject 'variable length array requires empty initializer' "$work/broken.c"
echo 'void f(float n) { int a[n]; }' > "$work/broken.c"
reject 'array bound requires an integer' "$work/broken.c"
echo 'void f(int n) { typedef int A[n]; struct S { A a; }; }' > "$work/broken.c"
reject 'variable length array member' "$work/broken.c"

cat > "$work/qualified.c" <<'SRC'
typedef int *Ptr;
typedef const int CI;
struct S { int n; int a[2]; };
int get(const struct S *, int *, int);
int get(const struct S *restrict s, int *const p, const int x) {
    const volatile int *v = p;
    *p += s->a[1];
    return *v + x;
}
int first(const int a[restrict static 2]) { return a[0]; }
int main(void) {
    const struct S obj = {1, {2,3}};
    volatile int x = 1;
    x++;
    typeof_unqual(x) n = x;
    Ptr const p = &n;
    CI *q = p;
    const void *v = q;
    if (!_Generic(1 ? p : q, const int *: 1, default: 0)) return 1;
    if (v != p) return 2;
    int array[2][2] = {{10,20}};
    const int (*rows)[2] = array;
    typeof_unqual((*rows)[0]) copy[2] = {1,2};
    copy[0] += first(rows[0]);
    if (copy[0] != 11) return 3;
    return get(&obj, p, 37);
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/qualified.c" -o "$work/qualified"
    status_is 42 "$work/qualified"
done
for code in 'struct S { const struct { int n; }; }; void f(struct S s) { s.n++; }' \
    'void f(const int *p) { *p = 1; }' 'void f(int *const p) { p++; }' \
    'void f(int a[const 2]) { a = 0; }' 'void f(const int x) { typeof(x) y = x; y++; }' \
    'struct S { int n; }; void f(const struct S *s) { s->n++; }' \
    'struct S { const int a[2]; }; struct T { struct S s; }; void f(struct T t) { t = t; }'; do
    echo "$code" > "$work/broken.c"
    reject 'modification of const object' "$work/broken.c"
done
for code in 'int *f(const int *p) { return p; }' 'void f(volatile int *p) { void *v = p; }' \
    'void f(const int (*p)[3]) { int (*q)[3] = p; }'; do
    echo "$code" > "$work/broken.c"
    reject 'pointer conversion discards qualifiers' "$work/broken.c"
done
echo 'void f(int **p) { const int **q = p; }' > "$work/broken.c"
reject 'incompatible object pointer conversion' "$work/broken.c"
echo 'restrict int bad;' > "$work/broken.c"
reject 'restrict requires an object pointer' "$work/broken.c"

cat > "$work/pointer-types.c" <<'SRC'
int *pick(int flag, void *p) { return flag ? p : 0; }
int main(void) {
    int x = 42;
    int *p = &x;
    void *v = p;
    int *q = 2 * 3 - 6;
    if (q != nullptr || p != v || pick(0, p) != 0) return 1;
    if (!pick(1, p) || (1 ? p : v) != p) return 2;
    int (*fn)(void) = 0;
    if (fn != 0) return 3;
    return *pick(1, v);
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/pointer-types.c" -o "$work/pointer-types"
    status_is 42 "$work/pointer-types"
done
for code in 'int *p = 1;' 'int f(int *p) { return p; }' 'int *f(int n) { return n; }'; do
    echo "$code" > "$work/broken.c"
    reject 'invalid implicit pointer conversion' "$work/broken.c"
done
for code in 'int *f(long *p) { return p; }' 'void f(int **p) { void **q = p; }' \
    'int f(int *p, long *q) { return p == q; }' 'void f(int *p); void g(long *q) { f(q); }'; do
    echo "$code" > "$work/broken.c"
    reject 'incompatible object pointer conversion' "$work/broken.c"
done
echo 'int f(int *p) { return p == 1; }' > "$work/broken.c"
reject 'invalid pointer comparison' "$work/broken.c"

cat > "$work/recursive.c" <<'SRC'
#include <stddef.h>
typedef int Row[3];
int inc(int (x)) { return x+1; }
int (*choose(int x))(int) { return inc; }
int (*(*factory(void))(int))(int) { return choose; }
int grid[2][3] = {{1,2,3},[1][2]=41};
int (*rows(void))[3] { return grid; }
int read(int a[][3]) { return a[1][2]; }
struct Matrix { Row cells[2]; };
static_assert(offsetof(struct Matrix, cells[1][2]) == 20);
static_assert(sizeof(int [2][3]) == 24);
static_assert(alignof(Row) == alignof(int));
int main(void) {
    Row local[2] = {{1},{2,3}};
    int (*p)[3] = &local[0];
    (*p)[2] = 7;
    if (sizeof grid != 24 || sizeof *rows() != 12 || sizeof(int (*)[3]) != 8) return 1;
    if (p[0][2]!=7 || (p+1)[0][1]!=3) return 2;
    if (factory()(0)(read(rows())) != 42) return 3;
    typeof(grid) copy = {[1][0] = 17};
    int (*whole)[2][3] = &copy;
    if (sizeof copy != 24 || (*whole)[1][0] != 17) return 4;
    int (*(*table[1])(int))(int) = {choose};
    if (table[0](1)(9) != 10) return 5;
    return 0;
}
SRC
for opt in -O0 -Oz; do
    "$compiler" "$opt" "$work/recursive.c" -o "$work/recursive"
    status_is 0 "$work/recursive"
done
echo 'int bad(void)[3];' > "$work/broken.c"
reject 'invalid function return type' "$work/broken.c"
echo 'int bad(void)(int);' > "$work/broken.c"
reject 'invalid function return type' "$work/broken.c"
echo 'int bad[2](int);' > "$work/broken.c"
reject 'invalid array element type' "$work/broken.c"
echo 'int f(int (*)[2]); int f(int (*)[3]);' > "$work/broken.c"
reject 'conflicting function declaration' "$work/broken.c"

cat > "$work/tables.c" <<'SRC'
int plus(int x) { return x + 1; }
int twice(int x) { return x * 2; }
int (*ops[2])(int) = {plus, &twice}, (*single)(int) = plus;
struct Table { int (*call[2])(int); };
struct Table table = { {twice, plus} };
int apply(int (*[])(int), int);
int apply(int (*f[])(int), int v) { return f[1](v); }
int main(void) {
    int x = 9, (*p) = &x, (*local[2])(int) = {plus, twice};
    if (sizeof(ops) != 16 || sizeof(table) != 16 || *p != x) return 1;
    return ops[0](9) + single(1) + table.call[0](5) + apply(local,10);
}
SRC
"$compiler" "$work/tables.c" -o "$work/tables"
status_is 42 "$work/tables"
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/tables.c" -o "$work/tables.o"
    "${REFERENCE_CC:-cc}" "$work/tables.o" -o "$work/linked"
    status_is 42 "$work/linked"
fi

cat > "$work/attrs.c" <<'SRC'
#define CHECK nodiscard
#if !defined(__has_c_attribute) || __has_c_attribute(CHECK) != 202311L
#error missing attribute
#endif
#if __has_c_attribute(foo::nodiscard) || __has_c_attribute(unknown)
#error false feature test
#endif
#if !__has_c_attribute(__maybe_unused__) || !__has_c_attribute(fallthrough)
#error attribute spelling
#endif
#if 0
#warning ignored warning
#else
#warning visible warning
#endif
[[vendor::optional({1, [2], (3)}), maybe_unused,]] int unused;
struct [[maybe_unused]] S { [[maybe_unused]] int a; };
enum E { ITEM [[maybe_unused]] = 2 };
[[nodiscard("read me")]] int answer([[maybe_unused]] int x);
int answer(int x) { return x + ITEM; }
[[deprecated("old")]] int old(void) { return 1; }
[[noreturn]] void bad(void) { return; }
int main(void) {
    [[maybe_unused]] int x = 0;
    int y [[maybe_unused]] = 40;
    answer(y);
    (void)answer(y);
    switch (old()) {
    case 1: [[__fallthrough__]];
    default: return answer(y);
    }
}
SRC
"$compiler" "$work/attrs.c" -o "$work/attrs" 2>"$work/diagnostics"
status_is 42 "$work/attrs"
for message in 'visible warning' 'deprecated declaration' 'discarded nodiscard result' 'return in noreturn function'; do
    test "$(grep -cF "$message" "$work/diagnostics")" = 1
done
if grep -F 'ignored warning' "$work/diagnostics"; then exit 1; fi
"$compiler" -E "$work/attrs.c" >"$work/attrs.i" 2>"$work/diagnostics"
grep -F 'nodiscard' "$work/attrs.i" >/dev/null
echo '[[nodiscard(42)]] int f(void);' >"$work/broken.c"
reject 'invalid attribute argument' "$work/broken.c"
echo '[[vendor::x({1])]] int x;' >"$work/broken.c"
reject 'unbalanced attribute arguments' "$work/broken.c"

cat > "$work/staging.c" <<'SRC'
long sum(long a,long b,long c,long d,long e,long f,long g,long h) {
    return a+b+c+d+e+f+g+h;
}
int main(void) {
    long x = 17;
    char padding[160];
    long y = 25;
    return sum(x, y, -128, 127, 1, 0, x, -17);
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/staging.c" -o "$work/staging"
    status_is 42 "$work/staging"
done

cat > "$work/bit.c" <<'SRC'
#if __BITINT_MAXWIDTH__ != 64
#error incorrect maximum
#endif
typedef unsigned _BitInt(5) U;
typedef _BitInt(5) S;
typedef _BitInt(32 + 1) Wide;
static_assert(sizeof(U) == 1 && sizeof(Wide) == 8);
static_assert(1 || (1 / 0));
static_assert(!(0 && (1 / 0)));
static_assert(_Generic(31uwb, U: 1,default:0));
static_assert(_Generic(15WB, S: 1,default:0));
static_assert(_Generic(0WBU, unsigned _BitInt(1): 1,default:0));
static_assert((U)31 + (U)1 == 0);
static_assert((S)31 == -1);
static_assert(((U)1 << 4) == 16);
static_assert((S)-1 == (U)31);
static_assert((U)31 > (S)-2);
static_assert(_Generic((S)1 + 1,int:1,default:0));
static_assert(_Generic((Wide)1 + 1u,Wide:1,default:0));
constexpr _BitInt(9) negative = -256;
unsigned _BitInt(64) high = 18446744073709551615uwb;
U add(U x,U y){return x+y;}
int main(void) {
    U a=31,b=1;
    S s=-1;
    if(a+b || add(a,b) || a != s) return 1;
    if((s / b) != 31 || -b != 31 || ~b != 30) return 2;
    if(a++ != 31 || a || --a != 31) return 3;
    if((a>>1) != 15 || (s>>1) != -1) return 4;
    if(negative != -256 || high + 1 != 0) return 5;
    switch(a) { case 31: return 42; default: return 6; }
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/bit.c" -o "$work/bit"
    status_is 42 "$work/bit"
done
echo '_BitInt(1) x;' >"$work/broken.c"
reject 'invalid _BitInt type' "$work/broken.c"
echo 'unsigned _BitInt(65) x;' >"$work/broken.c"
reject 'unsupported _BitInt width' "$work/broken.c"
echo 'constexpr unsigned _BitInt(9) x = 512;' >"$work/broken.c"
reject 'constexpr initializer is out of range' "$work/broken.c"
cat > "$work/bitcallee.c" <<'SRC'
_BitInt(33) sum(_BitInt(9) a, unsigned _BitInt(17) b, _BitInt(33) c) {
    return a + (_BitInt(33))b + c;
}
SRC
cat > "$work/bitcaller.c" <<'SRC'
_BitInt(33) sum(_BitInt(9), unsigned _BitInt(17), _BitInt(33));
int main(void) {
    return sum(-256, 131071, -4294967296LL) == -4294836481LL ? 42 : 1;
}
SRC
if "${REFERENCE_CC:-cc}" -std=c2x -c "$work/bitcallee.c" -o "$work/ref.o" 2>/dev/null; then
    "$compiler" -c "$work/bitcaller.c" -o "$work/atom.o"
    "${REFERENCE_CC:-cc}" "$work/atom.o" "$work/ref.o" -o "$work/cross"
    status_is 42 "$work/cross"
    "$compiler" -c "$work/bitcallee.c" -o "$work/atom.o"
    "${REFERENCE_CC:-cc}" -std=c2x "$work/bitcaller.c" "$work/atom.o" -o "$work/cross"
    status_is 42 "$work/cross"
fi

cat > "$work/va.c" <<'SRC'
#include <stdarg.h>
#include <stdarg.h>
struct Pair { long a,b; };
struct Large { long a,b,c; };
struct Aligned { _Alignas(16) long x; long y; };
long take(va_list ap) { return va_arg(ap,long); }
long sum(int n,...) {
    va_list ap,cp;
    va_start(ap,n);
    va_copy(cp,ap);
    long total=0;
    for(int i=0;i<n;i++) total+=take(ap);
    if(va_arg(cp,long)!=1) return -1;
    va_end(cp);
    va_end(ap);
    return total;
}
long pair(int a,int b,int c,int d,int e,...) {
    va_list ap;
    va_start(ap,e);
    struct Pair p=va_arg(ap,struct Pair);
    long val=va_arg(ap,long);
    struct Large q=va_arg(ap,struct Large);
    struct Aligned r=va_arg(ap,struct Aligned);
    long *last=va_arg(ap,long *);
    va_end(ap);
    return p.a+p.b+val+q.c+r.y+*last;
}
SRC
cat > "$work/va-main.c" <<'SRC'
struct Pair { long a,b; };
struct Large { long a,b,c; };
struct Aligned { _Alignas(16) long x; long y; };
long sum(int,...);
long pair(int,int,int,int,int,...);
int main(void) {
    struct Pair p={12,10};
    struct Large q={1,2,5};
    struct Aligned r={1,2};
    long last=3;
    if(sum(8,1L,2L,3L,4L,5L,6L,7L,8L)!=36) return 1;
    return pair(1,2,3,4,5,p,10L,q,r,&last);
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/va.c" "$work/va-main.c" -o "$work/var"
    status_is 42 "$work/var"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -c "$work/va.c" -o "$work/va.o"
    "${REFERENCE_CC:-cc}" "$work/va-main.c" "$work/va.o" -o "$work/var"
    status_is 42 "$work/var"
    "$compiler" -c "$work/va-main.c" -o "$work/va-main.o"
    "${REFERENCE_CC:-cc}" "$work/va.c" "$work/va-main.o" -o "$work/var"
    status_is 42 "$work/var"
fi
cat > "$work/va23.c" <<'SRC'
#if !__has_include(<stdarg.h>)
#error missing stdarg
#endif
#include <stdarg.h>
static_assert(sizeof(va_list) == 24);
int first(...) {
    va_list ap;
    va_start(ap);
    int value=va_arg(ap,int);
    va_end(ap);
    return value;
}
int main(void){return first((short)42);}
SRC
"$compiler" -E "$work/va23.c" > "$work/va23.i"
"$compiler" "$work/va23.i" -o "$work/var"
status_is 42 "$work/var"
printf '#include <stdarg.h>\nvoid f(void){va_list ap; va_start(ap);}\n' >"$work/broken.c"
reject 'va_start requires a variadic function' "$work/broken.c"
printf '#include <stdarg.h>\nint f(int x){return va_arg(x,int);}\n' >"$work/broken.c"
reject 'expected va_list' "$work/broken.c"

mkdir "$work/inc1" "$work/inc2"
echo '#define PICK 1' >"$work/inc1/pick.h"
echo '#define PICK 2' >"$work/inc2/pick.h"
echo '#define LOCAL 10' >"$work/local.h"
echo '#define LOCAL 99' >"$work/inc1/local.h"
echo '#define EXTRA 3' >"$work/inc2/extra.h"
cat >"$work/headers.c" <<'SRC'
#define PICK_HEADER <pick.h>
#if !__has_include(PICK_HEADER) || !__has_include("extra.h") || __has_include(<missing.h>)
#error search path
#endif
#include PICK_HEADER
#include "local.h"
#include "extra.h"
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <limits.h>
#include <stdint.h>
#include <stddef.h>
#if CHAR_BIT != 8 || INT_MAX != INT32_MAX || UINT_FAST16_WIDTH != 64
#error integer limits
#endif
#if INT_LEAST16_MIN != -32768 || UINTMAX_MAX != UINT64_C(18446744073709551615)
#error standard macros
#endif
struct A { char c; uint32_t x[3]; };
struct B { char c; struct { struct A item[3]; }; };
static_assert(offsetof(struct B,item[1].x[2]) == 32);
static_assert(sizeof(max_align_t) == 32 && alignof(max_align_t) == 16);
static_assert(sizeof(uint_least32_t)==4 && sizeof(int_fast16_t)==8);
static_assert(sizeof(size_t)==8 && sizeof(ptrdiff_t)==8);
static_assert(INTPTR_WIDTH == 64 && UINTPTR_MAX == SIZE_MAX);
static_assert(UINT64_C(123)==123);
static_assert(BITINT_MAXWIDTH==64);
int main(void) {
    nullptr_t p = NULL;
    uint64_t x = UINT64_C(28);
    bool ok = p == nullptr;
    return ok ? x + PICK + LOCAL + EXTRA : 1;
}
SRC
"$compiler" -I"$work/inc1" -I "$work/inc2" "$work/headers.c" -o "$work/headers"
status_is 42 "$work/headers"
"$compiler" -E -I "$work/inc1" -I"$work/inc2" "$work/headers.c" > "$work/headers.i"
"$compiler" "$work/headers.i" -o "$work/headers"
status_is 42 "$work/headers"
printf '#include <stddef.h>\nstruct A{int n;}; static_assert(offsetof(struct A,missing)==0);\n' > "$work/broken.c"
reject 'unknown member' "$work/broken.c"

cat > "$work/fp.c" <<'SRC'
#include <stdarg.h>
double sum(int n, ...) {
    va_list ap;
    va_start(ap, n);
    double total = 0;
    for (int i=0; i<n; i++) total += va_arg(ap, double);
    va_end(ap);
    return total;
}
float plus(float a, int b, double c) { return a+b+c; }
double many(double a,double b,double c,double d,double e,double f,double g,double h,double i,long j) {
    return a+b+c+d+e+f+g+h+i*j;
}
SRC
cat > "$work/fp-main.c" <<'SRC'
double sum(int, ...);
float plus(float, int, double);
double many(double,double,double,double,double,double,double,double,double,long);
int main(void) {
    if (plus(1.5f,3,1.5)!=6) return 1;
    if (many(1,2,3,4,5,6,7,8,1.5,4)!=42) return 2;
    return sum(9,1.0f,2.0,3.0,4.0,5.0,6.0,7.0,8.0,6.0);
}
SRC
cat > "$work/reals.c" <<'SRC'
int test_f(void) {
 double a = .5, b = 1.25e1;
 float x = 1.5f;
 if (a+b != 13.0 || x*2 != 3 || x/2 != 0.75) return 1;
 if (-0.0 || !x || x<=a || 0x1.8p+1 != 3) return 2;
 double y=0.0/a;
 if(y !=0) return 3;
 double n=y/y;
 if (n==n || !(n!=n) || n<0 || n>=0 || !n) return 4;
 return (b+a)*3+2*x;
}
constexpr double g = 3.25 + 1.5;
float f[1] = {2.0f};
static_assert(g==4.75);
int test_gfp(void){
 double x=39;
 if(x++!=39 || ++x!=41) return 1;
 return x+f[0]-1;
}
constexpr double top=18446744073709551615UL;
int test_cast(void){
 unsigned long u=0x8000000000000800UL;
 double d=u;
 if (d!=0x1.0000000000001p63 || (unsigned long)d!=u) return 1;
 if (top != 0x1p64 || u+0.0!=d || d-u!=0) return 2;
 float f=(float)u;
 if ((unsigned long)f!=0x8000000000000000UL) return 3;
 int n=1;
 if ((n?3:1.25)!=3.0 || (!n?3.5f:2)!=2.0) return 4;
 return 42;
}
int main(void) { return test_f()==42 && test_gfp()==42 ? test_cast() : 5; }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/reals.c" -o "$work/reals"
    status_is 42 "$work/reals"
    "$compiler" "$mode" "$work/fp.c" "$work/fp-main.c" -o "$work/fp"
    status_is 42 "$work/fp"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    for part in fp fp-main; do
        "$compiler" -c "$work/$part.c" -o "$work/$part.o"
    done
    "${REFERENCE_CC:-cc}" "$work/fp-main.c" "$work/fp.o" -o "$work/fp"
    status_is 42 "$work/fp"
    "${REFERENCE_CC:-cc}" "$work/fp.c" "$work/fp-main.o" -o "$work/fp"
    status_is 42 "$work/fp"
fi
cat > "$work/ext-static.c" <<'SRC'
#include <float.h>
#if FLT_RADIX != 2 || LDBL_MANT_DIG != 64 || LDBL_MAX_EXP != 16384
#error unexpected extended format
#endif
constexpr long double one = 1;
constexpr long double x = one + LDBL_EPSILON;
static_assert(x > 1 && x - 1 == LDBL_EPSILON);
static_assert((int)(2.1L * 4) == 8);
static_assert(!0.0L);
static_assert(LDBL_MIN * LDBL_EPSILON == LDBL_TRUE_MIN);
static_assert(LDBL_MAX > DBL_MAX && LDBL_MIN < DBL_MIN);
long double y = -0.25L * 4 + 2;
int main(void) {
    constexpr long double z = x + 1.0L;
    static_assert(z == 2);
    auto a = x;
    long double neg = -42.75L;
    if ((int)neg != -42 || (int)-neg != 42) return 1;
    if (1.0L + 0x1.8p-64L != x) return 2;
    if (1.0L + 0x1p-64L != one) return 3;
    return y == 1 && a > one && z == 2 && x > 1 ? 42 : 4;
}
SRC
cat > "$work/ext.c" <<'SRC'
#include <stdarg.h>
struct Box { long double v; };
struct Box shift_box(struct Box x) { x.v += 1; return x; }
long double add(int a, long double x, double b, long double y) {
    return a + x + b + y;
}
long double via(int a, ...) {
    va_list v;
    va_start(v,a);
    long double x = va_arg(v,long double);
    va_end(v);
    return x;
}
SRC
cat > "$work/ext-main.c" <<'SRC'
struct Box { long double v; };
struct Box shift_box(struct Box x);
long double add(int, long double, double, long double);
long double via(int, ...);
long double g[] = {-1.25L, 1, 0.125, 0x1p-16445L};
struct Wide { char c; long double x; };
_Static_assert(sizeof(struct Wide) == 32 && _Alignof(double long) == 16, "layout");
int main(void) {
    long double x = 1.0L + 0x1p-63L;
    struct Box box = {2.5L};
    if (shift_box(box).v != 3.5L) return 13;
    if (x <= 1.0 || x - 1 != 0x1p-63L) return 1;
    if (g[0] != -1.25L || g[1] != 1 || g[2] != 0.125 || !g[3]) return 2;
    if (add(1,2.5L,3,4.5L) != 11) return 3;
    if (via(1,x) != x) return 4;
    if (1e400L / 1e399L < 9.99 || 1e-400L == 0) return 5;
    if ((int)(x * 42) != 42) return 6;
    if (!x || -0.0L) return 7;
    x = 2;
    x *= 3;
    if (x++ != 6 || --x != 6) return 8;
    if ((double)x != 6 || (float)x != 6) return 9;
    unsigned long u = ~0ul;
    if ((unsigned long)(long double)u != u || (unsigned long)x != 6) return 10;
    long double z = x - 6;
    if (z/z == z || z/z < x || !(z/z != x)) return 11;
    if (0x1.ffffffffffffffffp0L != 2 || 0x1.0000000000000001p0L != 1) return 12;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/ext-static.c" -o "$work/ext-static"
    status_is 42 "$work/ext-static"
    "$compiler" "$mode" "$work/ext.c" "$work/ext-main.c" -o "$work/ext"
    status_is 42 "$work/ext"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    for part in ext ext-main; do
        "$compiler" -c "$work/$part.c" -o "$work/$part.o"
    done
    "${REFERENCE_CC:-cc}" "$work/ext-main.c" "$work/ext.o" -o "$work/ext"
    status_is 42 "$work/ext"
    "${REFERENCE_CC:-cc}" "$work/ext.c" "$work/ext-main.o" -o "$work/ext"
    status_is 42 "$work/ext"
fi
echo 'long double overflow = 0x1p16384L;' > "$work/broken.c"
reject 'floating constant out of range' "$work/broken.c"
echo 'int main(void){return 1.0L % 2;}' > "$work/broken.c"
reject 'invalid floating operator' "$work/broken.c"
echo 'int main(void){return 1.0 % 2;}' > "$work/broken.c"
reject 'invalid floating operator' "$work/broken.c"
echo 'double x=0x1.0;' > "$work/broken.c"
reject 'hexadecimal float requires an exponent' "$work/broken.c"
echo 'double x=1e+;' > "$work/broken.c"
reject 'missing floating exponent' "$work/broken.c"

cat > "$work/complex.c" <<'SRC'
#include <complex.h>
_Static_assert(sizeof(float complex) == 8 && _Alignof(float complex) == 4, "cf");
_Static_assert(sizeof(complex double) == 16 && _Alignof(complex double) == 8, "cd");
_Static_assert(sizeof(long double _Complex) == 32 && _Alignof(long double _Complex) == 16, "cl");
_Static_assert(_Generic(1.0i, double _Complex: 1, default: 0) == 1, "g1");
_Static_assert(_Generic(1.0fi, float _Complex: 1, default: 0) == 1, "g2");
_Static_assert(_Generic(1.0Li, long double _Complex: 1, default: 0) == 1, "g3");
_Static_assert(_Generic(1.0FJ, float _Complex: 1, default: 0) == 1, "g4");
#ifdef __STDC_NO_COMPLEX__
#error complex support must be advertised
#endif
#ifndef __STDC_IEC_60559_COMPLEX__
#error IEC 60559 complex macro missing
#endif
constexpr double complex cg = 1.5 + 2.5 * I;
constexpr float complex cfg = 1.5f + 2.5fi;
constexpr long double complex clg = 1.5L + 2.5Li;
static_assert(creal(cg) == 1.5 && cimag(cg) == 2.5, "cg");
static_assert(crealf(cfg) == 1.5f && cimagf(cfg) == 2.5f, "cfg");
static_assert(creall(clg) == 1.5L && cimagl(clg) == 2.5L, "clg");
constexpr double complex zbig = 1e308 + 1e308i;
constexpr double complex qbig = zbig / zbig;
static_assert(creal(qbig) == 1.0 && cimag(qbig) == 0.0, "qbig");
constexpr long double complex lbig = 1e4000L + 1e4000Li;
constexpr long double complex lq = lbig / lbig;
static_assert(creall(lq) == 1.0L && cimagl(lq) == 0.0L, "lq");
constexpr double complex qswap = (1.0 + 2.0i) / (3.0 + 4.0i);
static_assert(creal(qswap) == 0.44 && cimag(qswap) == 0.08, "qswap");
constexpr long double complex lsmall = 1e-4900L + 2e-4900Li;
constexpr long double complex lsmallq = lsmall / lsmall;
static_assert(creall(lsmallq) == 1.0L && cimagl(lsmallq) == 0.0L, "lsmallq");
constexpr float complex fprod = (1.0f + 2.0fi) * (3.0f + 4.0fi);
static_assert(crealf(fprod) == -5.0f && cimagf(fprod) == 10.0f, "fprod");
constexpr double complex infz = __builtin_complex(1.0 / 0.0, 1.0 / 0.0);
constexpr double complex infp = infz / 1.0i;
static_assert(creal(infp) > 0 && cimag(infp) < 0, "infp");
constexpr double complex mfix = infz * (1.0 + 1.0i);
static_assert(creal(mfix) != creal(mfix) && cimag(mfix) > 0.0, "mfix");

double complex ga = 2.0 + 3.0i;
float complex gfa = 1.0f + 2.0fi;
long double complex gla = 1.0L + 2.0Li;
double complex garr[2] = {1.0 + 2.0i, {3.0 + 4.0i}};
struct Wrap { char c; double complex z; short s; };
struct Wrap gw = {'x', 2.0 + 4.0i, 9};
struct Big { char c; long double complex z; };
_Static_assert(sizeof(struct Big) == 48 && _Alignof(struct Big) == 16, "big");
double complex twice(double complex z) { return z * 2.0; }
double complex choose(int n) { return n ? 1.0 + 2.0i : 3.0 + 4.0i; }
double complex apply(double complex (*f)(double complex), double complex z) { return f(z); }

int main(void) {
    float complex f1 = 1.0f + 2.0fi, f2 = 3.0f + 4.0fi;
    if (f1 + f2 != 4.0f + 6.0fi || f1 * f2 != -5.0f + 10.0fi) return 1;
    if (f1 / f2 != 0.44f + 0.08fi) return 2;
    double complex z = 1.0 + 2.0i;
    double complex w = CMPLX(3.0, 4.0);
    if (creal(z) != 1 || cimag(z) != 2 || creal(w) != 3 || cimag(w) != 4) return 3;
    if (z == w || !(z != w) || z + w != 4.0 + 6.0i || z - w != -2.0 - 2.0i) return 4;
    if (z * w != -5.0 + 10.0i || z / w != 0.44 + 0.08i) return 5;
    if (conj(z) != 1.0 - 2.0i || -z != -1.0 - 2.0i || ~z != 1.0 - 2.0i) return 6;
    if (!z || !(z && w) || (0.0 + 0.0i || w) != 1 || (z && 0.0) != 0) return 7;
    if (f1 + z != 2.0f + 4.0fi) return 8;
    z += w; if (z != 4.0 + 6.0i) return 9;
    z -= w; if (z != 1.0 + 2.0i) return 10;
    z *= w; if (z != -5.0 + 10.0i) return 11;
    z /= w; if (creal(z) != 1.0 || cimag(z) != 2.0) return 12;
    if (z++ != 1.0 + 2.0i || z != 2.0 + 2.0i || ++z != 3.0 + 2.0i) return 13;
    if (z-- != 3.0 + 2.0i || --z != 1.0 + 2.0i) return 14;
    double complex t = z ? z : w;
    if (t != z || (0 ? z : w) != w || (0 ? 5.0 : z) != z || (1 ? 5.0 : z) != 5.0) return 15;
    if ((double complex)3 != 3.0 || (double)(2.5f + 0.0fi) != 2.5) return 16;
    if ((int)z != 1 || (double)z != 1.0 || (_Bool)z != 1 || (_Bool)(0.0 + 0.0i) != 0) return 17;
    if ((float complex)z != 1.0f + 2.0fi) return 18;
    long double complex lz = 1.0L + 2.0Li;
    if (creall(lz) != 1.0L || cimagl(lz) != 2.0L) return 19;
    if (lz + 1.0L != 2.0L + 2.0Li || lz * lz != -3.0L + 4.0Li) return 20;
    if (lz / lz != 1.0L || lz++ != 1.0L + 2.0Li || lz != 2.0L + 2.0Li) return 21;
    if (conjl(lz) != 2.0L - 2.0Li || (double complex)lz != 2.0 + 2.0i) return 22;
    if (z != 1.0 + 2.0i || ga != 2.0 + 3.0i || gfa != 1.0f + 2.0fi || gla != 1.0L + 2.0Li) return 23;
    if (cg != 1.5 + 2.5i || cfg != 1.5f + 2.5fi || clg != 1.5L + 2.5Li) return 24;
    if (garr[0] != 1.0 + 2.0i || garr[1] != 3.0 + 4.0i) return 25;
    if (gw.c != 'x' || gw.z != 2.0 + 4.0i || gw.s != 9) return 26;
    if (apply(twice, 3.0 + 4.0i) != 6.0 + 8.0i || choose(1) != 1.0 + 2.0i || choose(0) != 3.0 + 4.0i) return 27;
    double complex *pz = &z;
    *pz += 1.0;
    if (z != 2.0 + 2.0i) return 28;
    double x = 2.0, y = 3.0;
    if (__builtin_complex(x, y) != 2.0 + 3.0i || CMPLXF(x, y) != 2.0f + 3.0fi) return 29;
    if (CMPLXL(x, y) != 2.0L + 3.0Li || creal(I) != 0 || cimag(I) != 1) return 30;
    auto az = w;
    typeof(w) tz = 2.0 + 2.0i;
    if (az != w || tz != 2.0 + 2.0i) return 31;
    volatile double zero = 0.0;
    double inf = 1.0 / zero;
    double complex big = __builtin_complex(inf, inf);
    double complex bm = big * (1.0 + 1.0i);
    if (creal(bm) == creal(bm) || cimag(bm) != inf) return 32;
    double complex bigz = 1e308 + 1e308i;
    if (bigz / bigz != 1.0) return 33;
    if ((1.0 + 2.0i) / 0.0 != __builtin_complex(1.0 / zero, 2.0 / zero)) return 34;
    volatile long double lzero = 0.0L;
    long double complex lbigz = 1e4000L + 1e4000Li;
    if (lbigz / lbigz != 1.0L) return 35;
    double nan = zero / zero;
    if (__builtin_complex(nan, 1.0) == __builtin_complex(nan, 1.0)) return 36;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/complex.c" -o "$work/complex"
    status_is 42 "$work/complex"
done

cat > "$work/cxabi-lib.c" <<'SRC'
#include <stdarg.h>
float _Complex fadd(float _Complex a, float _Complex b) { return a + b; }
double _Complex dmul(double _Complex a, double _Complex b) { return a * b; }
long double _Complex lsum(long double _Complex a, long double _Complex b) { return a + b; }
double _Complex mix(double x, int n, float _Complex y, double _Complex z) {
    return x + n + y + z;
}
double _Complex vget(int n, ...) {
    va_list ap;
    va_start(ap, n);
    double _Complex z = va_arg(ap, double _Complex);
    double _Complex w = va_arg(ap, double _Complex);
    va_end(ap);
    return z + w;
}
long double _Complex lvget(int n, ...) {
    va_list ap;
    va_start(ap, n);
    long double _Complex z = va_arg(ap, long double _Complex);
    va_end(ap);
    return z;
}
double _Complex many_xmm(int n, ...) {
    va_list ap;
    va_start(ap, n);
    double s = 0;
    int i = 0;
    while (i < 7) {
        s = s + va_arg(ap, double);
        i = i + 1;
    }
    double _Complex z = va_arg(ap, double _Complex);
    double last = va_arg(ap, double);
    va_end(ap);
    return z + s + last;
}
double _Complex many_long(int n, ...) {
    va_list ap;
    va_start(ap, n);
    long s = 0;
    int i = 0;
    while (i < 7) {
        s = s + va_arg(ap, long);
        i = i + 1;
    }
    long double _Complex z = va_arg(ap, long double _Complex);
    long double _Complex w = va_arg(ap, long double _Complex);
    va_end(ap);
    return (double _Complex)(z + w) + (double)s;
}
SRC
cat > "$work/cxabi-main.c" <<'SRC'
float _Complex fadd(float _Complex, float _Complex);
double _Complex dmul(double _Complex, double _Complex);
long double _Complex lsum(long double _Complex, long double _Complex);
double _Complex mix(double, int, float _Complex, double _Complex);
double _Complex vget(int, ...);
long double _Complex lvget(int, ...);
double _Complex many_xmm(int, ...);
double _Complex many_long(int, ...);
int main(void) {
    float _Complex fa = 1.0f + 2.0fi, fb = 3.0f + 4.0fi;
    if (fadd(fa, fb) != 4.0f + 6.0fi) return 1;
    double _Complex da = 1.0 + 2.0i, db = 3.0 + 4.0i;
    if (dmul(da, db) != -5.0 + 10.0i) return 2;
    long double _Complex la = 1.5L + 2.5Li, lb = 3.0L + 4.0Li;
    if (lsum(la, lb) != 4.5L + 6.5Li) return 3;
    if (mix(10.0, 20, 1.0f + 2.0fi, 3.0 + 4.0i) != 34.0 + 6.0i) return 4;
    if (vget(0, da, db) != 4.0 + 6.0i) return 5;
    if (lvget(0, la) != la) return 6;
    if (many_xmm(0, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 10.0 + 20.0i, 100.0) != 138.0 + 20.0i) return 7;
    if (many_long(0, 1L, 2L, 3L, 4L, 5L, 6L, 7L, 1.5L + 2.5Li, 3.0L + 4.0Li) != 32.5 + 6.5i) return 8;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/cxabi-lib.c" "$work/cxabi-main.c" -o "$work/cxabi"
    status_is 42 "$work/cxabi"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -c "$work/cxabi-lib.c" -o "$work/cxabi-lib.o"
        "${REFERENCE_CC:-cc}" "$work/cxabi-main.c" "$work/cxabi-lib.o" -o "$work/cxabi"
        status_is 42 "$work/cxabi"
        "$compiler" "$mode" -c "$work/cxabi-main.c" -o "$work/cxabi-main.o"
        "${REFERENCE_CC:-cc}" "$work/cxabi-lib.c" "$work/cxabi-main.o" -o "$work/cxabi"
        status_is 42 "$work/cxabi"
    done
fi
echo 'int main(void){ double _Complex z = 1.0; return z < 2.0; }' > "$work/broken.c"
reject 'invalid complex operator' "$work/broken.c"
echo 'int main(void){ double _Complex z = 1.0; return z % 2; }' > "$work/broken.c"
reject 'invalid complex operator' "$work/broken.c"
echo 'int main(void){ double x = 1.0; double _Complex z = 1.0; return z & x; }' > "$work/broken.c"
reject 'invalid complex operator' "$work/broken.c"
echo 'struct S { double _Complex z : 1; };' > "$work/broken.c"
reject 'invalid bit-field type or alignment' "$work/broken.c"
echo 'int _Complex x;' > "$work/broken.c"
reject 'invalid _Complex type' "$work/broken.c"
echo 'int main(void){ double _Complex z = (double _Complex)(void *)0; return 0; }' > "$work/broken.c"
reject 'invalid complex conversion' "$work/broken.c"
echo 'int main(void){ double _Complex z = 1.0; switch (z) { default: return 0; } }' > "$work/broken.c"
reject 'switch requires an integer' "$work/broken.c"
echo 'int main(void){ double _Complex z = 1.0; return z[0]; }' > "$work/broken.c"
reject 'subscript requires a pointer' "$work/broken.c"
echo 'int f(void){ double _Complex z = 1.0; return z +; }' > "$work/broken.c"
reject 'expected an expression' "$work/broken.c"

cat > "$work/decimal.c" <<'SRC'
#include <float.h>
#include <stdarg.h>
_Static_assert(sizeof(_Decimal32) == 4 && _Alignof(_Decimal32) == 4, "d32");
_Static_assert(sizeof(_Decimal64) == 8 && _Alignof(_Decimal64) == 8, "d64");
_Static_assert(sizeof(_Decimal128) == 16 && _Alignof(_Decimal128) == 16, "d128");
_Static_assert(_Generic(1.0df, _Decimal32: 1, default: 0) == 1, "g32");
_Static_assert(_Generic(1.0dd, _Decimal64: 1, default: 0) == 1, "g64");
_Static_assert(_Generic(1.0dl, _Decimal128: 1, default: 0) == 1, "g128");
_Static_assert(_Generic(1.0df + 1.0dd, _Decimal64: 1, default: 0) == 1, "gconv");
_Static_assert(DEC32_MANT_DIG == 7 && DEC64_MANT_DIG == 16 && DEC128_MANT_DIG == 34, "fh");
_Static_assert(DEC_EVAL_METHOD == 2 && DEC32_MAX_EXP == 97 && DEC64_MIN_EXP == (-382), "fh2");
#ifndef __STDC_IEC_60559_DFP__
#error decimal floating macro missing
#endif
constexpr _Decimal64 c1 = 0.1dd + 0.2dd;
static_assert(c1 == 0.3dd, "c1");
constexpr _Decimal32 c2 = 1.5df * 2.0df;
static_assert(c2 == 3.0df, "c2");
constexpr _Decimal64 c3 = 1.0dd / 3.0dd;
static_assert(c3 > 0.333333333333333dd && c3 < 0.333333333333334dd, "c3");
constexpr int c5 = (0.0dd && 1) + (1.0dd || 0) + !0.0dd;
static_assert(c5 == 2, "c5");
constexpr _Decimal64 cz = {};
static_assert(cz == 0.0dd, "cz");
_Decimal64 g = 1.5dd + 2.25dd;
_Decimal32 g32 = 9.999999e96df;
_Decimal128 g128 = 1.0dl + 2.0dl;
_Decimal64 ga[2] = {1.0dd, 2.0dd};
struct DW { char c; _Decimal64 d; };
struct DW gs = {'x', 3.5dd};
_Decimal64 dadd64(_Decimal64 a, _Decimal64 b) { return a + b; }
_Decimal128 dadd128(_Decimal128 a, _Decimal128 b) { return a + b; }
_Decimal32 dadd32(_Decimal32 a, _Decimal32 b) { return a + b; }
_Decimal64 v64(int n, ...) {
    va_list ap;
    va_start(ap, n);
    _Decimal64 a = va_arg(ap, _Decimal64);
    _Decimal64 b = va_arg(ap, _Decimal64);
    va_end(ap);
    return a + b;
}
_Decimal128 v128(int n, ...) {
    va_list ap;
    va_start(ap, n);
    _Decimal128 a = va_arg(ap, _Decimal128);
    _Decimal128 b = va_arg(ap, _Decimal128);
    va_end(ap);
    return a + b;
}
_Decimal32 v32(int n, ...) {
    va_list ap;
    va_start(ap, n);
    _Decimal32 a = va_arg(ap, _Decimal32);
    _Decimal32 b = va_arg(ap, _Decimal32);
    va_end(ap);
    return a + b;
}
int main(void) {
    _Decimal64 a = 0.1dd, b = 0.2dd;
    if (a + b != 0.3dd || 1.5dd * 2.0dd != 3.0dd || 1.0dd / 3.0dd != c3) return 1;
    if (1.0dd - 0.25dd != 0.75dd || (-1.5dd) * 2.0dd != -3.0dd) return 2;
    if (g != 3.75dd || g128 != 3.0dl || g32 != 9.999999e96df) return 3;
    if (ga[0] != 1.0dd || ga[1] != 2.0dd || gs.c != 'x' || gs.d != 3.5dd) return 4;
    if (dadd64(1.5dd, 2.25dd) != 3.75dd || dadd128(1.0dl, 2.0dl) != 3.0dl) return 5;
    if (dadd32(1.5df, 2.5df) != 4.0df) return 6;
    if (v64(0, 1.25dd, 2.75dd) != 4.0dd || v128(0, 1.5dl, 2.5dl) != 4.0dl) return 7;
    if (v32(0, 1.5df, 2.25df) != 3.75df) return 8;
    _Decimal64 z = 2.0dd;
    z *= 3.0dd; if (z != 6.0dd) return 9;
    z /= 4.0dd; if (z != 1.5dd) return 10;
    z -= 0.5dd; if (z != 1.0dd) return 11;
    z += 2; if (z != 3.0dd) return 12;
    z++; if (z != 4.0dd) return 13;
    --z; if (z != 3.0dd) return 14;
    if (-z != -3.0dd || +z != 3.0dd || (!z) != 0) return 15;
    if ((_Decimal64)3 != 3.0dd || (_Decimal32)(_Decimal64)2.5dd != 2.5df) return 16;
    if ((double)3.5dd != 3.5 || (float)2.5df != 2.5f) return 17;
    if ((_Decimal64)1.5 != 1.5dd || (_Decimal128)0.5 != 0.5dl) return 18;
    if ((long)-12.9dd != -12 || (unsigned long)18.9dd != 18) return 19;
    if ((_Bool)0.0dd || !(_Bool)0.1dd) return 20;
    _Decimal64 t = 1 ? 2.0dd : 3.0dd;
    if (t != 2.0dd || (0 ? 2.0dd : 3) != 3.0dd) return 21;
    _Decimal64 m = 1.0dd;
    if (m < 2.0dd == 0 || m <= 1.0dd == 0 || m > 2.0dd != 0 || m >= 1.0dd == 0) return 22;
    if (m == 1.0dd == 0 || m != 1.0dd != 0 || m != 1.0df) return 23;
    if ((_Decimal64)42.9 == 42.0dd || (int)(_Decimal64)42.9 != 42) return 24;
    if (!(1.0dd / 0.0dd > 1.0e300dd) || !(0.0dd / 0.0dd != 0.0dd / 0.0dd)) return 25;
    auto az = a + b;
    typeof(m) tz = 4.0dd;
    if (az != 0.3dd || tz != 4.0dd) return 26;
    _Static_assert(_Generic((const _Decimal64)m, _Decimal64: 1, default: 0) == 1, "qualified");
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/decimal.c" -o "$work/decimal"
    status_is 42 "$work/decimal"
done

cat > "$work/decimal-env.c" <<'SRC'
#include <fenv.h>
#pragma STDC FENV_ACCESS ON
int main(void) {
    volatile _Decimal32 a=1.0df,b=3.0df,z=0.0df,m=9.999999e96df,s=1e-101df;
    volatile _Decimal64 x=1.0dd;
    volatile _Decimal128 y=1.0dl;
    if (fesetround(FE_UPWARD)) return 1;
    if (a/b != 0.3333334df || -a/b != -0.3333333df) return 2;
    if (!fetestexcept(FE_INEXACT)) return 3;
    if (x+1e-200dd != 1.000000000000001dd) return 4;
    if (y+1e-500dl != 1.000000000000000000000000000000001dl) return 5;
    feclearexcept(FE_ALL_EXCEPT);
    if (s/10.0df != s || fetestexcept(FE_ALL_EXCEPT)!=(FE_UNDERFLOW|FE_INEXACT)) return 6;
    fesetround(FE_DOWNWARD);
    if (x-1e-200dd != 0.9999999999999999dd) return 7;
    feclearexcept(FE_ALL_EXCEPT);
    if (m*b != m || fetestexcept(FE_ALL_EXCEPT)!=(FE_OVERFLOW|FE_INEXACT)) return 8;
    feclearexcept(FE_ALL_EXCEPT);
    if (a/z <= m || fetestexcept(FE_ALL_EXCEPT)!=FE_DIVBYZERO) return 9;
    if (z/z == z || !fetestexcept(FE_INVALID)) return 10;
    fesetround(FE_TOWARDZERO);
    if (-a/b != -0.3333333df) return 11;
    fesetround(FE_TONEAREST);
    if (a+5e-7df != a) return 12;
    union { unsigned bits; _Decimal32 value; } n = {0x7c000000u};
    feclearexcept(FE_ALL_EXCEPT);
    if (n.value == a || fetestexcept(FE_INVALID)) return 13;
    if (n.value < a || !fetestexcept(FE_INVALID)) return 14;
    n.bits = 0x7e000000u;
    feclearexcept(FE_ALL_EXCEPT);
    if (n.value+a == a || !fetestexcept(FE_INVALID)) return 15;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/decimal-env.c" -o "$work/decimal-env"
    status_is 42 "$work/decimal-env"
done

cat > "$work/dx-lib.c" <<'SRC'
#include <stdarg.h>
_Decimal32 dadd32(_Decimal32 a, _Decimal32 b) { return a + b; }
_Decimal64 dadd64(_Decimal64 a, _Decimal64 b) { return a + b; }
_Decimal64 dmul64(_Decimal64 a, _Decimal64 b) { return a * b; }
_Decimal64 ddiv64(_Decimal64 a, _Decimal64 b) { return a / b; }
_Decimal128 dadd128(_Decimal128 a, _Decimal128 b) { return a + b; }
_Decimal64 dmix(_Decimal64 a, long n, int m) { return a + n - m; }
_Decimal64 v64(int n, ...) {
    va_list ap; va_start(ap, n);
    _Decimal64 a = va_arg(ap, _Decimal64);
    _Decimal64 b = va_arg(ap, _Decimal64);
    va_end(ap);
    return a + b;
}
_Decimal128 v128(int n, ...) {
    va_list ap; va_start(ap, n);
    _Decimal128 a = va_arg(ap, _Decimal128);
    _Decimal128 b = va_arg(ap, _Decimal128);
    va_end(ap);
    return a + b;
}
_Decimal32 v32(int n, ...) {
    va_list ap; va_start(ap, n);
    _Decimal32 a = va_arg(ap, _Decimal32);
    _Decimal32 b = va_arg(ap, _Decimal32);
    va_end(ap);
    return a + b;
}
_Decimal64 many(_Decimal64 a, _Decimal64 b, _Decimal64 c, _Decimal64 d,
                _Decimal64 e, _Decimal64 f, _Decimal64 g, _Decimal64 h, _Decimal64 i) {
    return a + b + c + d + e + f + g + h + i;
}
SRC
cat > "$work/dx-main.c" <<'SRC'
_Decimal32 dadd32(_Decimal32, _Decimal32);
_Decimal64 dadd64(_Decimal64, _Decimal64);
_Decimal64 dmul64(_Decimal64, _Decimal64);
_Decimal64 ddiv64(_Decimal64, _Decimal64);
_Decimal128 dadd128(_Decimal128, _Decimal128);
_Decimal64 dmix(_Decimal64, long, int);
_Decimal64 v64(int, ...);
_Decimal128 v128(int, ...);
_Decimal32 v32(int, ...);
_Decimal64 many(_Decimal64, _Decimal64, _Decimal64, _Decimal64, _Decimal64,
                _Decimal64, _Decimal64, _Decimal64, _Decimal64);
int main(void) {
    if (dadd32(1.5df, 2.5df) != 4.0df) return 1;
    _Decimal64 a = 1.5dd, b = 2.25dd;
    if (dadd64(a, b) != 3.75dd || dmul64(a, b) != 3.375dd) return 2;
    if (ddiv64(a, b) != (2.0dd / 3.0dd)) return 3;
    if (dadd128(1.0dl, 2.0dl) != 3.0dl) return 4;
    if (dmix(1.5dd, 10, 2) != 9.5dd) return 5;
    if (v64(0, 1.25dd, 2.75dd) != 4.0dd) return 6;
    if (v128(0, 1.5dl, 2.5dl) != 4.0dl) return 7;
    if (v32(0, 1.5df, 2.25df) != 3.75df) return 8;
    if (many(1.0dd, 2.0dd, 3.0dd, 4.0dd, 5.0dd, 6.0dd, 7.0dd, 8.0dd, 9.0dd) != 45.0dd) return 9;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/dx-lib.c" "$work/dx-main.c" -o "$work/dx"
    status_is 42 "$work/dx"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -c "$work/dx-lib.c" -o "$work/dx-lib.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/dx-main.c" "$work/dx-lib.o" -o "$work/dx"
        status_is 42 "$work/dx"
        "$compiler" "$mode" -c "$work/dx-main.c" -o "$work/dx-main.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/dx-lib.c" "$work/dx-main.o" -o "$work/dx"
        status_is 42 "$work/dx"
    done
fi
echo 'int main(void){ _Decimal64 a = 1.0dd; return a + 2.0; }' > "$work/broken.c"
reject 'cannot mix decimal and binary floating operands' "$work/broken.c"
echo 'int main(void){ _Decimal64 a = 1.0dd, b = 2.0dd; return a % b; }' > "$work/broken.c"
reject 'invalid decimal operator' "$work/broken.c"
echo 'struct S { _Decimal64 d : 1; };' > "$work/broken.c"
reject 'invalid bit-field type or alignment' "$work/broken.c"
echo 'int main(void){ _Decimal64 a = 1.0dd; switch (a) { default: return 0; } }' > "$work/broken.c"
reject 'switch requires an integer' "$work/broken.c"
echo 'int main(void){ int a[2]; return a[1.0dd]; }' > "$work/broken.c"
reject 'subscript requires integer index' "$work/broken.c"
echo 'int main(void){ _Decimal64 z = 1.0dd; return ~z; }' > "$work/broken.c"
reject 'invalid floating operator' "$work/broken.c"
echo 'int main(void){ _Decimal64 z = (_Decimal64)(void *)0; return 0; }' > "$work/broken.c"
reject 'invalid decimal conversion' "$work/broken.c"
echo 'int main(void){ _Decimal64 z = 1.0dd; int a[z]; return 0; }' > "$work/broken.c"
reject 'array bound requires an integer' "$work/broken.c"

cat > "$work/atomic.c" <<'SRC'
#include <stdatomic.h>
_Static_assert(sizeof(atomic_int) == 4 && _Alignof(atomic_int) == 4, "ai");
_Static_assert(sizeof(_Atomic(int)) == 4 && _Alignof(_Atomic long) == 8, "aq");
_Static_assert(sizeof(atomic_flag) == 1 && sizeof(atomic_llong) == 8, "af");
#ifdef __STDC_NO_ATOMICS__
#error atomic support must be advertised
#endif
#ifndef __STDC_VERSION_STDATOMIC_H__
#error stdatomic version macro missing
#endif
#if !ATOMIC_INT_LOCK_FREE || !ATOMIC_POINTER_LOCK_FREE || !ATOMIC_BOOL_LOCK_FREE
#error lock-free macro missing
#endif
_Atomic(int) gx = 3;
_Atomic long gly;
_Atomic(int *) gp;
int arr[4];
int main(void) {
    atomic_int x = 10;
    atomic_init(&x, 10);
    if (atomic_load(&x) != 10 || !atomic_is_lock_free(&x)) return 1;
    atomic_store_explicit(&x, 20, memory_order_release);
    if (atomic_load_explicit(&x, memory_order_acquire) != 20) return 2;
    if (atomic_exchange_explicit(&x, 30, memory_order_acq_rel) != 20 || x != 30) return 3;
    if (atomic_fetch_add_explicit(&x, 5, memory_order_relaxed) != 30 || x != 35) return 4;
    if (atomic_fetch_sub(&x, 3) != 35 || x != 32) return 5;
    if (atomic_fetch_or(&x, 3) != 32 || x != 35) return 6;
    if (atomic_fetch_and(&x, 0x30) != 35 || x != 0x20) return 7;
    if (atomic_fetch_xor(&x, 0x21) != 32 || x != 1) return 8;
    int e = 1;
    if (!atomic_compare_exchange_strong(&x, &e, 9) || x != 9) return 9;
    e = 5;
    if (atomic_compare_exchange_strong(&x, &e, 7) || x != 9 || e != 9) return 10;
    if (!atomic_compare_exchange_weak(&x, &e, 11) || x != 11) return 11;
    atomic_flag f = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&f)) return 12;
    if (!atomic_flag_test_and_set_explicit(&f, memory_order_acquire)) return 13;
    atomic_flag_clear_explicit(&f, memory_order_release);
    if (atomic_flag_test_and_set(&f)) return 14;
    _Atomic signed char sc = -5;
    if (atomic_fetch_sub(&sc, 3) != -5 || sc != -8) return 15;
    _Atomic unsigned char uc = 250;
    if (atomic_fetch_add(&uc, 10) != 250 || uc != 4) return 16;
    _Atomic short ss = 300;
    if (atomic_fetch_add(&ss, 20) != 300 || ss != 320) return 17;
    _Atomic unsigned short us = 1;
    atomic_fetch_xor(&us, 0x1234);
    if (us != 0x1235) return 18;
    atomic_long l = 0;
    if (atomic_fetch_add(&l, 1L) || l != 1) return 19;
    atomic_ullong ul = 0;
    atomic_fetch_sub(&ul, 1ULL);
    if (ul != ~0ULL) return 20;
    atomic_bool ab = 0;
    atomic_store(&ab, 1);
    if (!atomic_load(&ab)) return 21;
    atomic_uintptr_t up = 0;
    atomic_store(&up, (unsigned long)&x);
    if (atomic_load(&up) != (unsigned long)&x) return 22;
    if (atomic_load(&gx) != 3 || atomic_load(&gly) != 0) return 23;
    atomic_fetch_add(&gly, 5000000000L);
    if (atomic_load(&gly) != 5000000000L) return 24;
    if ((long)(_Atomic(int))x != 11) return 25;
    _Atomic(int *) p = &arr[0];
    if (atomic_load(&p) != &arr[0]) return 26;
    if (atomic_exchange(&p, &arr[2]) != &arr[0] || atomic_load(&p) != &arr[2]) return 27;
    int *ep = &arr[2];
    if (!atomic_compare_exchange_strong(&p, &ep, &arr[1]) || atomic_load(&p) != &arr[1]) return 28;
    ep = &arr[0];
    if (atomic_compare_exchange_strong(&p, &ep, &arr[3]) || ep != &arr[1]) return 29;
    atomic_store(&p, &arr[2]);
    if (atomic_fetch_add(&p, 4) != &arr[2]) return 30;
    unsigned long raw = (unsigned long)&arr[2] + 4;
    if ((unsigned long)atomic_load(&p) != raw) return 31;
    if ((unsigned long)atomic_fetch_sub(&p, 2) != raw || (unsigned long)atomic_load(&p) != raw - 2) return 32;
    if (kill_dependency(x) != 11) return 33;
    atomic_thread_fence(memory_order_seq_cst);
    atomic_signal_fence(memory_order_acquire);
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/atomic.c" -o "$work/atomic"
    status_is 42 "$work/atomic"
done

cat > "$work/tls.c" <<'SRC'
_Alignas(16) _Thread_local int aligned = 9;
_Thread_local int a = 5;
_Thread_local long b;
thread_local char c = 7;
_Thread_local int arr[3] = {1, 2, 3};
_Thread_local int inferred[] = {8, 13};
_Thread_local int zero_initialized = {};
int seven(void) { return 7; }
_Thread_local int (*fp)(void) = seven;
int (*plain_fp)(void) = seven;
_Thread_local int only;
int *addr_a(void) { return &a; }
int main(void) {
    if (a != 5 || b != 0 || c != 7) return 1;
    if (arr[0] != 1 || arr[1] != 2 || arr[2] != 3) return 2;
    if (aligned != 9 || ((unsigned long)&aligned & 15) != 0) return 3;
    if (only != 0 || fp() != 7 || plain_fp() != 7) return 4;
    if (sizeof inferred != 8 || inferred[1] != 13 || zero_initialized) return 9;
    int *p = addr_a();
    if (*p != 5) return 5;
    *p = 9;
    if (a != 9) return 6;
    a += 3; b = 1000; c = 8;
    arr[1] = 4; only = 2;
    if (a != 12 || b != 1000 || c != 8 || arr[1] != 4 || only != 2) return 7;
    if (sizeof(a) != 4 || sizeof(arr) != 12 || &arr[0] + 1 != &arr[1]) return 8;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/tls.c" -o "$work/tls"
    status_is 42 "$work/tls"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    "$compiler" -Oz -c "$work/tls.c" -o "$work/tls-sections.o"
    "${REFERENCE_CC:-cc}" "$work/tls-sections.o" -o "$work/tls-sections"
    status_is 42 "$work/tls-sections"
fi
cat > "$work/tls-only.c" <<'SRC'
_Thread_local int only_initialized = 17;
int main(void) { return only_initialized; }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/tls-only.c" -o "$work/tls-only"
    status_is 17 "$work/tls-only"
done
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    cat > "$work/tls-lib.c" <<'SRC'
_Thread_local int ta = 5;
_Thread_local long tb;
thread_local char tc = 7;
_Thread_local int tarr[3] = {1, 2, 3};
int tget_a(void) { return ta; }
long tget_b(void) { return tb; }
int tget_c(void) { return tc; }
void tset_all(int v) { ta = v; tb = v * 2; tc = (char)v; tarr[1] = v + 1; }
int *taddr_a(void) { return &ta; }
int tarr_sum(void) { return tarr[0] + tarr[1] + tarr[2]; }
SRC
    cat > "$work/tls-main.c" <<'SRC'
int tget_a(void);
long tget_b(void);
int tget_c(void);
void tset_all(int v);
int *taddr_a(void);
int tarr_sum(void);
extern _Thread_local int ta;
extern _Thread_local long tb;
extern _Thread_local char tc;
extern _Thread_local int tarr[3];
int main(void) {
    if (tget_a() != 5 || tget_b() != 0 || tget_c() != 7 || tarr_sum() != 6) return 1;
    if (*taddr_a() != 5) return 2;
    ta = 10; tb = 20; tc = 30; tarr[1] = 40;
    if (tget_a() != 10 || tget_b() != 20 || tget_c() != 30 || tarr_sum() != 44) return 3;
    tset_all(9);
    if (ta != 9 || tb != 18 || tc != 9 || tarr_sum() != 14) return 4;
    return 42;
}
SRC
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -c "$work/tls-lib.c" -o "$work/tls-lib.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/tls-main.c" "$work/tls-lib.o" -o "$work/tls-linked"
        status_is 42 "$work/tls-linked"
        "${REFERENCE_CC:-cc}" -std=c2x -no-pie "$work/tls-main.c" "$work/tls-lib.o" -o "$work/tls-linked"
        status_is 42 "$work/tls-linked"
    done
fi
if [ -x /lib64/ld-linux-x86-64.so.2 ]; then
    cat > "$work/tls-pthread.c" <<'SRC'
#include <stdatomic.h>
int printf(const char *, ...);
int pthread_create(unsigned long *, const void *, void *(*)(void *), void *);
int pthread_join(unsigned long, void **);
_Thread_local int tv = 5;
_Thread_local int results[4];
atomic_int counter;
atomic_int increments, additions, effects;
_Atomic double total;
int delta(void) { effects++; return 3; }
void *worker(void *arg) {
    long id = (long)arg;
    if (tv != 5 || results[0] != 0 || results[1] != 0 || results[2] != 0 || results[3] != 0)
        return (void *)1;
    tv = (int)(10 + id);
    results[id] = tv;
    if (results[id] != tv) return (void *)2;
    int i = 0;
    while (i < 20000) {
        atomic_fetch_add(&counter, 1);
        increments++;
        additions += delta();
        total += 0.5;
        i = i + 1;
    }
    if (tv != 10 + id || results[id] != 10 + id) return (void *)2;
    return (void *)0;
}
int main(void) {
    unsigned long th[4];
    long i;
    for (i = 0; i < 4; i++) {
        if (pthread_create(&th[i], (void *)0, worker, (void *)i) != 0) return 1;
    }
    if (tv != 5) return 2;
    for (i = 0; i < 4; i++) {
        void *ret = (void *)0;
        if (pthread_join(th[i], &ret) != 0 || ret != (void *)0) return 3;
    }
    if (tv != 5 || results[0] != 0 || results[1] != 0 || results[2] != 0 || results[3] != 0) return 5;
    if (atomic_load(&counter) != 80000) return 6;
    if (increments!=80000 || effects!=80000 || additions!=240000 || total!=40000) return 7;
    printf("ok %d\n", atomic_load(&counter));
    return 42;
}
SRC
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -lc "$work/tls-pthread.c" -o "$work/tls-pthread"
        status_is 42 "$work/tls-pthread" >"$work/tls-pthread-out"
        grep -Fx 'ok 80000' "$work/tls-pthread-out" >/dev/null
    done
fi
cat > "$work/atomic-floating.c" <<'SRC'
#include <stdatomic.h>
#include <complex.h>
int main(void) {
 _Atomic(float complex) z=1.0f+2.0fi;
 float complex a=atomic_exchange(&z,3.0f+4.0fi);
 if (a!=1.0f+2.0fi || atomic_load(&z)!=3.0f+4.0fi) return 1;
 _Atomic(_Decimal64) d=1.25dd;
 _Decimal64 e=1.25dd;
 if(!atomic_compare_exchange_strong(&d,&e,4.25dd) || d!=4.25dd) return 2;
 return 42;
}
SRC
cat > "$work/atomic-pair.c" <<'SRC'
#include <stdatomic.h>
struct Pair { int a,b; };
static_assert(alignof(_Atomic(struct Pair))==8);
_Atomic(struct Pair) pair = {1,2};
struct Wide { long x,y; };
_Atomic(struct Wide) wide;
int orders;
memory_order order(void) { orders++; return memory_order_seq_cst; }
int main(void) {
 if (!atomic_is_lock_free(&pair) || atomic_is_lock_free(&wide)) return 6;
 struct Pair a = atomic_load_explicit(&pair,order());
 struct Pair b = {40,2};
 if (a.a!=1 || a.b!=2) return 1;
 if (!atomic_compare_exchange_strong_explicit(&pair,&a,b,order(),order())) return 2;
 if (atomic_compare_exchange_strong(&pair,&a,b) || a.a!=40) return 3;
 b.a=12;
 a=atomic_exchange(&pair,b);
 if (a.a!=40 || a.b!=2) return 4;
 struct Pair c = pair;
 if (c.a!=12) return 5;
 pair=a;
 c=pair;
 atomic_thread_fence(order());
 if (orders!=4) return 7;
 return c.a+c.b;
}
SRC
cat > "$work/atomic-update.c" <<'SRC'
#include <stdatomic.h>
int main(void){
 atomic_int n=8;
 if (n++!=8 || ++n!=10 || (n*=3)!=30 || (n/=2)!=15 || (n%=4)!=3) return 1;
 if ((n<<=2)!=12 || (n^=1)!=13 || (n>>=1)!=6 || (n=42)!=42) return 2;
 _Atomic double d=1.5;
 if ((d+=1.25)!=2.75 || d--!=2.75 || d!=1.75) return 3;
 atomic_schar c=-5;
 signed char e=-5;
 if (!atomic_compare_exchange_strong(&c,&e,-4) || c++!=-4 || c!=-3) return 4;
 atomic_short s=42;
 short q=9;
 if (atomic_compare_exchange_strong(&s,&q,1) || q!=42) return 5;
 int a[4]; _Atomic(int *) p=a;
 if (p++!=a || (p+=2)!=a+3 || --p!=a+2) return 6;
 return n;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/atomic-update.c" -o "$work/atomic-update"
    status_is 42 "$work/atomic-update"
    "$compiler" "$mode" "$work/atomic-pair.c" -o "$work/atomic-pair"
    status_is 42 "$work/atomic-pair"
    "$compiler" "$mode" "$work/atomic-floating.c" -o "$work/atomic-floating"
    status_is 42 "$work/atomic-floating"
done
echo '_Atomic(const int) a;' > "$work/broken.c"
reject 'invalid atomic type' "$work/broken.c"
echo '_Atomic(int[2]) a;' > "$work/broken.c"
reject 'invalid atomic type' "$work/broken.c"
echo '#include <stdatomic.h>
int main(void){ const atomic_int x=0; atomic_store(&x,1); }' > "$work/broken.c"
reject 'modification of const object' "$work/broken.c"
echo 'int main(void){ _Atomic(void) x; return 0; }' > "$work/broken.c"
reject 'invalid atomic type' "$work/broken.c"
echo 'struct S { _Atomic int x : 3; };' > "$work/broken.c"
reject 'invalid bit-field type or alignment' "$work/broken.c"
echo 'int main(void){ float x = 0; __atom_atomic_fetch_add(&x, 1.0f); return 0; }' > "$work/broken.c"
reject 'atomic fetch add requires an integer or pointer' "$work/broken.c"
echo 'int main(void){ int *p = 0; __atom_atomic_fetch_and(&p, 1); return 0; }' > "$work/broken.c"
reject 'atomic bitwise operation requires an integer' "$work/broken.c"
echo 'struct S; int main(void){struct S *p=0; __atom_atomic_load(p); return 0;}' > "$work/broken.c"
reject 'unsupported atomic operand type' "$work/broken.c"
echo 'int main(void){ __atom_atomic_load(5); return 0; }' > "$work/broken.c"
reject 'atomic operation requires a pointer' "$work/broken.c"
echo 'int main(void){ _Atomic int x = 0; long e = 0; __atom_atomic_cmpxchg(&x, &e, 1); return 0; }' > "$work/broken.c"
reject 'incompatible atomic expected pointer' "$work/broken.c"
echo 'int main(void){ _Atomic int x = 0; __atom_atomic_cmpxchg(&x, 0, 1); return 0; }' > "$work/broken.c"
reject 'atomic compare exchange requires a pointer' "$work/broken.c"
echo 'int main(void){ _Atomic(int *) p = 0; __atom_atomic_fetch_add(&p, 1.0); return 0; }' > "$work/broken.c"
reject 'atomic pointer arithmetic requires an integer' "$work/broken.c"
echo 'int main(void){ _Atomic int x = 1; int *p = &x; return 0; }' > "$work/broken.c"
reject 'pointer conversion discards qualifiers' "$work/broken.c"
echo '_Thread_local int f(void){ return 0; }' > "$work/broken.c"
reject 'conflicting function declaration' "$work/broken.c"
echo 'int main(void){ _Thread_local int x; return 0; }' > "$work/broken.c"
reject 'block-scope thread_local requires static or extern' "$work/broken.c"
echo 'constexpr _Thread_local int x = 1;' > "$work/broken.c"
reject 'invalid thread_local declaration' "$work/broken.c"
echo '_Thread_local _Thread_local int x = 1;' > "$work/broken.c"
reject 'duplicate thread_local' "$work/broken.c"

cat > "$work/unicode.c" <<'SRC'
#include <stddef.h>
#include <stdint.h>
#include <uchar.h>
#include <wchar.h>
#include <wctype.h>
#include <iso646.h>
_Static_assert(sizeof(char8_t) == 1 && sizeof(char16_t) == 2 && sizeof(char32_t) == 4, "types");
_Static_assert(sizeof(u8"a") == 2 && sizeof(u"a") == 4 && sizeof(U"a") == 8 && sizeof(L"a") == 8, "sizes");
_Static_assert(_Generic(u8"a", unsigned char *: 1, default: 0) == 1, "u8type");
_Static_assert(_Generic(u"a", unsigned short *: 1, default: 0) == 1, "u16type");
_Static_assert(_Generic(U"a", unsigned int *: 1, default: 0) == 1, "u32type");
_Static_assert(_Generic(L"a", int *: 1, default: 0) == 1, "wtype");
_Static_assert(_Generic(u8'a', char8_t: 1, default: 0) == 1, "c8");
_Static_assert(_Generic(u'a', char16_t: 1, default: 0) == 1, "c16");
_Static_assert(_Generic(U'a', char32_t: 1, default: 0) == 1, "c32");
_Static_assert(_Generic(L'a', wchar_t: 1, default: 0) == 1, "cw");
_Static_assert(sizeof(u8'a') == 1 && sizeof(u'a') == 2 && sizeof(U'a') == 4 && sizeof(L'a') == 4, "csizes");
_Static_assert(u8'a' == 97 && u'\u00e9' == 233 && U'\U0001F600' == 0x1F600, "cvals");
_Static_assert(L'\u00e9' == 233 && L'\U0001F600' == 0x1F600 && u8'\xff' == 255, "wvals");
_Static_assert('ab' == 0x6162 && '\u00e9' == 50089, "multichar");
#ifndef __STDC_UTF_8__
#error missing UTF-8 macro
#endif
#ifndef __STDC_UTF_16__
#error missing UTF-16 macro
#endif
#ifndef __STDC_UTF_32__
#error missing UTF-32 macro
#endif
#if __STDC_ISO_10646__ < 200112L
#error missing ISO 10646 macro
#endif
_Static_assert(WCHAR_MIN == (-2147483647-1) && WCHAR_MAX == 2147483647, "wchar limits");
_Static_assert(WEOF == 0xffffffffu && WINT_MIN == 0 && WINT_MAX == 0xffffffffu, "wint limits");
_Static_assert(sizeof(wint_t) == 4 && sizeof(wctype_t) == 8 && sizeof(wctrans_t) == 8, "wctypes");
_Static_assert(sizeof(mbstate_t) == 8, "mbstate");
int café = 7;
int \u03b4 = 8;
#define 名字 5
#define TWICE(x) ((x) + (x))
struct Pair { int \u00e9; int π; };
char16_t gu16[] = u"é!";
char32_t gu32[] = U"😀";
wchar_t gw[] = L"é😀";
unsigned char gu8[] = u8"é";
char gplain[] = "é";
const unsigned char gos[] = "é\u00e9";
char16_t gcat[] = "a" u"b";
int main(void) {
    int \u00e9 = 3;
    int π = 4;
    if (café + δ + \u00e9 + π != 22) return 1;
    if (\u540d\u5b57 != 5) return 2;
    int 数 = 4;
    if (TWICE(数) != 8) return 3;
    struct Pair p;
    p.\u00e9 = 11;
    p.π = 12;
    if (p.é + p.\u03c0 != 23) return 4;
    int label = 0;
    goto \u03c0;
π:
    label = 1;
    if (!label) return 5;
    if (sizeof(gu16) != 6 || gu16[0] != 0xe9 || gu16[1] != '!' || gu16[2] != 0) return 6;
    if (sizeof(gu32) != 8 || gu32[0] != 0x1f600 || gu32[1] != 0) return 7;
    if (sizeof(gw) != 12 || gw[0] != 0xe9 || gw[1] != 0x1f600 || gw[2] != 0) return 8;
    if (sizeof(gu8) != 3 || gu8[0] != 0xc3 || gu8[1] != 0xa9 || gu8[2] != 0) return 9;
    if (sizeof(gplain) != 3 || gplain[0] != (char)0xc3 || gplain[1] != (char)0xa9) return 10;
    if (sizeof(gos) != 5 || gos[0] != 0xc3 || gos[1] != 0xa9 || gos[2] != 0xc3 || gos[3] != 0xa9) return 11;
    if (sizeof(gcat) != 6 || gcat[0] != 'a' || gcat[1] != 'b' || gcat[2] != 0) return 12;
    char16_t l16[4] = u"é";
    if (sizeof(l16) != 8 || l16[0] != 0xe9 || l16[1] != 0 || l16[2] != 0) return 13;
    unsigned char l8[] = u8"\x7f\u00e9";
    if (sizeof(l8) != 4 || l8[0] != 0x7f || l8[1] != 0xc3 || l8[2] != 0xa9) return 14;
    const unsigned char esc[] = "\u{00e9}\x{7f}\o{101}";
    if (sizeof(esc) != 5 || esc[0] != 0xc3 || esc[1] != 0xa9 || esc[2] != 0x7f || esc[3] != 'A') return 15;
    if ((int)u8'a' != 97 || (int)u'é' != 233 || (int)U'😀' != 0x1f600 || (int)L'é' != 233) return 16;
    if ((int)'é' != 50089 || (int)'ab' != 0x6162) return 17;
    int z = 5;
    z and_eq 3;
    if (z != 1) return 18;
    z or_eq 6;
    if (z != 7) return 19;
    z xor_eq 2;
    if (z != 5) return 20;
    if ((true and true) != 1 || (false or true) != 1 || (not false) != 1) return 21;
    if ((6 bitand 3) != 2 || (6 bitor 3) != 7 || (5 xor 3) != 6 || (compl 0) != -1) return 22;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/unicode.c" -o "$work/unicode"
    status_is 42 "$work/unicode"
done
if [ -x /lib64/ld-linux-x86-64.so.2 ]; then
    cat > "$work/wide-libc.c" <<'SRC'
#include <wchar.h>
#include <wctype.h>
#include <uchar.h>
int printf(const char *, ...);
int main(void) {
    wchar_t buffer[8];
    if (wcslen(L"é!") != 2) return 1;
    wcscpy(buffer, L"abc");
    if (wcscmp(buffer, L"abc") != 0) return 2;
    if (towupper(L'a') != L'A') return 3;
    if (!iswalpha(L'a') || iswdigit(L'a')) return 4;
    if (btowc('a') != 'a' || wctob(L'a') != 'a') return 5;
    printf("wide ok\n");
    return 42;
}
SRC
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -lc "$work/wide-libc.c" -o "$work/wide-libc"
        status_is 42 "$work/wide-libc" >"$work/wide-out"
        grep -Fx 'wide ok' "$work/wide-out" >/dev/null
    done
fi
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    cat > "$work/u-lib.c" <<'SRC'
int caf\u00e9 = 7;
int \u03b1\u03b2(void) { return 35; }
int uget(void) { return café + \u03b1\u03b2(); }
SRC
    cat > "$work/u-main-gcc.c" <<'SRC'
extern int café;
int αβ(void);
int uget(void);
int main(void) {
    return café + αβ() + uget() == 84 ? 42 : 1;
}
SRC
    cat > "$work/u-main-atom.c" <<'SRC'
int αβ(void);
int uget(void);
int main(void) {
    return αβ() == 35 && uget() == 42 ? 42 : 1;
}
SRC
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -c "$work/u-lib.c" -o "$work/u-lib.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/u-main-gcc.c" "$work/u-lib.o" -o "$work/u-linked"
        status_is 42 "$work/u-linked"
        "$compiler" "$mode" -c "$work/u-main-atom.c" -o "$work/u-main.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/u-lib.c" "$work/u-main.o" -o "$work/u-linked"
        status_is 42 "$work/u-linked"
    done
fi
printf 'int \377bad = 1;\n' > "$work/broken.c"
reject 'invalid UTF-8 sequence' "$work/broken.c"
printf 'const char *s = "\377";\n' > "$work/broken.c"
reject 'invalid UTF-8 sequence' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
int \U00110000 bad;
SRC
reject 'invalid universal character name' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
int \uD800 bad;
SRC
reject 'invalid universal character name' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
const char *s = "\q";
int main(void) { return s[0]; }
SRC
reject 'unsupported escape' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
const char *s = "\x";
int main(void) { return s[0]; }
SRC
reject 'expected hexadecimal escape digits' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
const char *s = "\x{100}";
int main(void) { return s[0]; }
SRC
reject 'escape exceeds byte range' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
int main(void) { return (int)u8'é'; }
SRC
reject 'character not encodable in a single code unit' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
int main(void) { return (int)u'\U0001F600'; }
SRC
reject 'character not encodable in a single code unit' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
int main(void) { return (int)L'ab'; }
SRC
reject 'character not encodable in a single code unit' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
#include <uchar.h>
char16_t s[] = "x";
SRC
reject 'incompatible string literal type' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
char s[] = L"x";
SRC
reject 'incompatible string literal type' "$work/broken.c"
cat > "$work/broken.c" <<'SRC'
int main(void) { return sizeof(u"a" U"b"); }
SRC
reject 'incompatible string literal prefixes' "$work/broken.c"

cat > "$work/boundary.c" <<'SRC'
int arr[4] = {10, 20, 30, 40};
int x = 5;
int bss_obj;
int *p0 = &x;
int *p1 = &arr[2];
int *p2 = arr + 1;
int *p3 = 2 + arr;
int *p4 = &arr[2] - 1;
char *s = "hello";
char *s2 = "hello" + 2;
int f(void) { return 7; }
int (*fp)(void) = f;
int (*fp2)(void) = &f;
void *np = 0;
void *np2 = nullptr;
int *castp = (int *)1234;
struct S { int a; int b; };
struct S st = {1, 2};
int *sp = &st.b;
int *cp = &((struct S){3, 4}).b;
int *cl = &(int[]){5, 6, 7}[2];
int (*pa)[4] = &arr;
int *pb = &bss_obj;
struct P { int *p; char *s; int a[3]; };
struct P *gp = &(struct P){&x, "hi", {1, 2, 3}};
char *names[] = {"zero", "one" + 1, "two"};
int *ptrs[] = {&x, 0, &arr[1]};
int pv = (int)sizeof((int[]){1, 2, 3});
int sv = sizeof((int[]){1, 2, 3});
int fc = (int)3.9;
int nb = (unsigned char)300;
_Static_assert((int)3.9 == 3, "float cast");
_Static_assert((unsigned char)300 == 44, "narrow cast");
_Static_assert(sizeof((int[]){1, 2, 3}) == 12, "compound sizeof");
int main(void) {
    if (*p0 != 5 || *p1 != 30 || *p2 != 20 || *p3 != 30 || *p4 != 20) return 1;
    if (s[0] != 'h' || s2[0] != 'l' || s2[1] != 'l' || s2[2] != 'o' || s2[3] != 0) return 2;
    if (fp() != 7 || fp2() != 7) return 3;
    if (np != 0 || np2 != 0 || castp != (int *)1234) return 4;
    if (*sp != 2 || *cp != 4 || *cl != 7) return 5;
    if ((*pa)[3] != 40 || pv != 12 || sv != 12) return 6;
    if (*pb != 0) return 7;
    *pb = 9;
    if (bss_obj != 9) return 8;
    if (*gp->p != 5 || gp->s[0] != 'h' || gp->s[1] != 'i' || gp->a[2] != 3) return 9;
    if (names[0][1] != 'e' || names[1][0] != 'n' || names[1][1] != 'e' || names[2][2] != 'o') return 10;
    if (*ptrs[0] != 5 || ptrs[1] != 0 || *ptrs[2] != 20) return 11;
    if (fc != 3 || nb != 44) return 12;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/boundary.c" -o "$work/boundary"
    status_is 42 "$work/boundary"
done
if [ -x /lib64/ld-linux-x86-64.so.2 ]; then
    "$compiler" -lc "$work/boundary.c" -o "$work/boundary-lc"
    status_is 42 "$work/boundary-lc"
fi
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    cat > "$work/boundary-lib.c" <<'SRC'
int barr[4] = {10, 20, 30, 40};
int bx = 5;
int *bp0 = &bx;
int *bp1 = &barr[2];
char *bs = "hello" + 2;
struct BS { int a; int b; };
int *bcp = &((struct BS){3, 4}).b;
int *bcl = &(int[]){5, 6, 7}[2];
int bvals(void) {
    return *bp0 + *bp1 + bs[0] + *bcp + *bcl;
}
SRC
    cat > "$work/boundary-main.c" <<'SRC'
int bvals(void);
int main(void) {
    return bvals() == 5 + 30 + 'l' + 4 + 7 ? 42 : 1;
}
SRC
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -c "$work/boundary-lib.c" -o "$work/boundary-lib.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/boundary-main.c" "$work/boundary-lib.o" -o "$work/boundary-linked"
        status_is 42 "$work/boundary-linked"
    done
fi
echo 'int *badp = 5; int main(void){return 0;}' > "$work/broken.c"
reject 'invalid implicit pointer conversion' "$work/broken.c"
echo 'const int cx = 1; int *badp = &cx; int main(void){return 0;}' > "$work/broken.c"
reject 'pointer conversion discards qualifiers' "$work/broken.c"
echo 'long lx = 1; int *badp = &lx; int main(void){return 0;}' > "$work/broken.c"
reject 'incompatible object pointer conversion' "$work/broken.c"
echo '_Thread_local int tv = 1; int *badp = &tv; int main(void){return 0;}' > "$work/broken.c"
reject 'address of thread-local object is not a static constant' "$work/broken.c"
echo 'int f(void); int x = f(); int main(void){return 0;}' > "$work/broken.c"
reject 'expected a supported integer constant expression' "$work/broken.c"

cat > "$work/storage.c" <<'SRC'
int static a = 3;
const static int b = 4;
int const static c = 5;
static int sx = 5;
static int sarr[3] = {1, 2, 3};
static constexpr int sc = 6;
const int *pc = &sc;
static _Thread_local int tlsx = 4;
int tent;
int tent;
int tent = 7;
extern int ex;
extern int ex;
int ex = 9;
extern int extv;
int extv = 6;
int deflater(void);
int deflater(void);
int helper2(int);
int deflater(void) { return 8; }
int helper2(int x) { return x + 2; }
static int sfun(int x) { return x + sx; }
static int counter(void) { static int n = 0; n++; return n; }
static int arr_counter(void) {
    static int vals[] = {10, 20, 30};
    static char *msg = "hi";
    static int idx = 0;
    int v = vals[idx % 3] + msg[0];
    idx++;
    return v;
}
static int block_counter(void) {
    int r = 0;
    for (int i = 0; i < 2; i++) {
        static int inner = 5;
        inner++;
        r = inner;
    }
    return r;
}
static int local_external_user(void) {
    extern int extv;
    return extv;
}
static int lf(void) {
    extern int helper2(int);
    return helper2(4);
}
static int f1(void) { static int x = 1; return ++x; }
static int f2(void) { static int x = 10; return ++x; }
static int regtest(int register x) {
    register int y = x + 1;
    return y;
}
static int static_ptrs(void) {
    static int a = 4;
    static int *p = &a;
    static char *s = "xy";
    static constexpr int k = 3;
    *p += 2;
    return a + s[0] + k;
}
int main(void) {
    if (a + b + c != 12 || sfun(4) != 9 || sarr[2] != 3) return 1;
    int c1 = counter();
    int c2 = counter();
    if (c1 != 1 || c2 != 2) return 2;
    if (arr_counter() != 114 || arr_counter() != 124) return 3;
    if (block_counter() != 7 || block_counter() != 9) return 4;
    if (tent != 7 || ex != 9 || deflater() != 8) return 5;
    if (extv != 6 || local_external_user() != 6 || lf() != 6) return 6;
    if (*pc != 6) return 7;
    tlsx += 2;
    if (tlsx != 6) return 8;
    if (f1() != 2 || f2() != 11 || f1() != 3 || f2() != 12) return 9;
    if (regtest(5) != 6) return 10;
    if (static_ptrs() != 129 || static_ptrs() != 131) return 11;
    return 42;
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/storage.c" -o "$work/storage"
    status_is 42 "$work/storage"
done
if [ -x /lib64/ld-linux-x86-64.so.2 ]; then
    "$compiler" -lc "$work/storage.c" -o "$work/storage-lc"
    status_is 42 "$work/storage-lc"
    cat > "$work/extern-data.c" <<'SRC'
extern int optind;
int main(void) { return optind == 1 ? 42 : 1; }
SRC
    "$compiler" -lc "$work/extern-data.c" -o "$work/extern-data"
    status_is 42 "$work/extern-data"
fi
if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
    cat > "$work/linkage-lib.c" <<'SRC'
static int sx = 5;
static int sfun(int x) { return x + sx; }
static int hidden;
static int hidden_arr[2];
static int static_local_counter(void) {
    static int n = 10;
    return ++n;
}
extern int extvar;
int tent;
int use_sx(void) {
    hidden++;
    hidden_arr[1] += 2;
    return sfun(2) + hidden + hidden_arr[1];
}
int bump(void) { return static_local_counter(); }
int gettent(void) { return tent; }
int *extptr(void) { return &extvar; }
SRC
    cat > "$work/linkage-main.c" <<'SRC'
int sx = 100;
int sfun(int x) { return x * 100; }
int extvar = 7;
int use_sx(void);
int bump(void);
int gettent(void);
int *extptr(void);
int main(void) {
    if (use_sx() != 10 || use_sx() != 13) return 1;
    if (sfun(1) != 100 || sx != 100) return 2;
    if (bump() != 11 || bump() != 12) return 3;
    if (*extptr() != 7 || gettent() != 0) return 4;
    return 42;
}
SRC
    for mode in -O0 -Oz; do
        "$compiler" "$mode" -c "$work/linkage-lib.c" -o "$work/linkage-lib.o"
        "${REFERENCE_CC:-cc}" -std=c2x "$work/linkage-main.c" "$work/linkage-lib.o" -o "$work/linkage-linked"
        status_is 42 "$work/linkage-linked"
    done
fi
echo 'int main(void){register int x=1; int *p=&x; return 0;}' > "$work/broken.c"
reject 'cannot take address of register object' "$work/broken.c"
echo 'int main(void){int n=2; static int a[n]; return 0;}' > "$work/broken.c"
reject 'static local variable length array' "$work/broken.c"
echo 'int main(void){static int f(void); return 0;}' > "$work/broken.c"
reject 'invalid static function declaration' "$work/broken.c"
echo 'int main(void){extern int x = 1; return 0;}' > "$work/broken.c"
reject 'block-scope extern declaration cannot have initializer' "$work/broken.c"
echo 'static extern int x; int main(void){return x;}' > "$work/broken.c"
reject 'conflicting storage class' "$work/broken.c"
echo 'int x; static int x; int main(void){return x;}' > "$work/broken.c"
reject 'static declaration follows non-static declaration' "$work/broken.c"
echo 'static int x; int x; int main(void){return x;}' > "$work/broken.c"
reject 'non-static declaration follows static declaration' "$work/broken.c"
echo 'int x = 1; int x = 2; int main(void){return x;}' > "$work/broken.c"
reject 'duplicate global definition' "$work/broken.c"
echo 'register int x; int main(void){return x;}' > "$work/broken.c"
reject 'invalid storage class for global object' "$work/broken.c"
echo 'int main(void){ int f(void) { return 1; } return 0; }' > "$work/broken.c"
reject 'function definition is not allowed here' "$work/broken.c"
echo 'int f(void); static int f(void){return 0;} int main(void){return f();}' > "$work/broken.c"
reject 'static declaration follows non-static declaration' "$work/broken.c"

cat > "$work/literals.c" <<'SRC'
#if !__has_c_attribute(unsequenced) || !__has_c_attribute(__reproducible__)
#error missing function attribute
#endif
int foo(int a) [[unsequenced]] { return a+1; }
int bar(int a) [[reproducible]] { return a+1; }
int *addr(void) { return &(static thread_local int){40}; }
struct Bits { unsigned x:3; signed y:4; };
constexpr struct Bits bits = {5,-3};
static_assert(bits.x==5 && bits.y==-3);
union U { int n; double d; };
constexpr union U u = {.d=1.5};
static_assert(u.d==1.5);
struct P { int x; double y; };
struct A { struct P p; long z; };
constexpr struct A a = {{-4, 2.5}, 6};
constexpr struct A c = a;
static_assert(c.p.x==-4);
constexpr int *nullp = nullptr;
static_assert(a.p.x == -4 && a.p.y == 2.5 && a.z == 6);
constexpr int nums[] = { 2, 3, 4 };
static_assert(sizeof(nums)==12);
static_assert((constexpr struct P){7, 1}.x==7);
static_assert((constexpr int){3}==3);
int *next(void) { return &(static int){40}; }
int main(void) {
 int *q=addr(); *q=foo(*q); if (bar(*addr())!=42 || nullp) return 2;
 constexpr struct A b = {{2,4},6};
 constexpr int n[] = {1,3};
 static_assert(b.p.x == 2);
 int *p = next();
 (*p)++;
 if (next()!=p || *next()!=41 || b.p.y!=4 || nums[1]!=3 || n[1]!=3) return 1;
 return *p + (register int){1};
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/literals.c" -o "$work/literals"
    status_is 42 "$work/literals"
done
echo 'constexpr int n = 1; int *p = &n;' > "$work/broken.c"
reject 'pointer conversion discards qualifiers' "$work/broken.c"
echo 'constexpr int a[]={1}; int main(void){a[0]=5;}' > "$work/broken.c"
reject 'modification of const object' "$work/broken.c"
echo 'int main(void){return *&(register int){1};}' > "$work/broken.c"
reject 'cannot take address of register object' "$work/broken.c"
echo 'int main(void){return (static register int){1};}' > "$work/broken.c"
reject 'invalid register compound literal' "$work/broken.c"
echo 'int main(void){return (static int)1;}' > "$work/broken.c"
reject 'expected compound literal initializer' "$work/broken.c"
echo 'struct X{unsigned x:3;}; constexpr struct X x={8};' > "$work/broken.c"
reject 'constexpr initializer is out of range' "$work/broken.c"
echo 'int x; struct X{int *p;}; constexpr struct X a={&x};' > "$work/broken.c"
reject 'constexpr pointer must be null' "$work/broken.c"
echo 'int x [[reproducible]];' > "$work/broken.c"
reject 'function attribute requires a function type' "$work/broken.c"
echo 'int f(void) [[unsequenced(1)]];' > "$work/broken.c"
reject 'invalid attribute argument' "$work/broken.c"

cat > "$work/u.c" <<'SRC'
union U { int i,j; };
struct P {union U a,b;};
struct Anon { int x; union {int y,z;}; };
constexpr union U u={.j=42};
constexpr union U c=u;
constexpr union U zero={};
constexpr struct P p={{.j=40},{.i=2}};
constexpr struct P q=p;
constexpr struct Anon a={.z=42};
static_assert(sizeof(u.i)==4);
static_assert(u.j==42 && c.j==42 && zero.i==0);
static_assert(a.z==42 && q.a.j+q.b.i==42);
static_assert((constexpr union U){.j=42}.j==42);
int main(void){constexpr union U v=c; static_assert(v.j==42); return v.j;}
SRC
cat > "$work/nested.c" <<'SRC'
union U { int a,b; };
struct P { union U u; };
constexpr union U x={.b=42};
constexpr struct P p={.u=x};
static_assert(p.u.b==42);
constexpr struct P q={.u.b=1,.u={}};
static_assert(q.u.a==0);
int main(void){return p.u.b;}
SRC
cat > "$work/qa.c" <<'SRC'
int main(void) {
    auto int x=40;
    int auto y=2;
    const auto z=x+y;
    constexpr auto f=1.5f;
    constexpr auto d=2.5;
    constexpr auto e=4.0L;
    constexpr auto m=2.5dd;
    constexpr auto c=2.5+1.0i;
    static_assert(f+d==e && m==2.5dd && c==2.5+1.0i);
    if (f+d!=e || m!=2.5dd || c!=2.5+1.0i) return 1;
    return z;
}
SRC
for mode in -O0 -Oz; do
    for src in u nested qa; do
        "$compiler" "$mode" "$work/$src.c" -o "$work/constant"
        status_is 42 "$work/constant"
    done
done
for member in u.i c.i a.y q.a.i q.b.j zero.j; do
    cat "$work/u.c" > "$work/broken.c"
    echo "static_assert($member >= 0);" >> "$work/broken.c"
    reject 'expected a supported integer constant expression' "$work/broken.c"
done
echo 'constexpr int a=1,b=2;' > "$work/broken.c"
reject 'constexpr requires one declarator' "$work/broken.c"
echo 'constexpr struct New {int x;} a={1};' > "$work/broken.c"
reject 'type definition in constexpr declaration' "$work/broken.c"
echo 'struct A {volatile int x;}; struct B {struct A a[2];}; constexpr struct B b={};' > "$work/broken.c"
reject 'invalid constexpr declaration' "$work/broken.c"
echo 'struct A {int *restrict p;}; constexpr struct A a={};' > "$work/broken.c"
reject 'invalid constexpr declaration' "$work/broken.c"
echo 'int f(void){const auto x=1; x=2; return x;}' > "$work/broken.c"
reject 'modification of const object' "$work/broken.c"

cat > "$work/inference.c" <<'SRC'
#define VAL(n) ((n)*2)
int data[3]={1,2,3};
int add(int a,int b){return a+b;}
auto g=VAL(20);
static auto offset=&data[1];
auto text="abc";
auto call=add;
constexpr auto f=0.5;
constexpr auto zero=nullptr;
constexpr auto pn=(int*)0;
thread_local auto tls=4;
struct A{int x;};
constexpr struct A a={42};
constexpr auto b=a;
static_assert(b.x==42 && sizeof(g)==4);
int inc(void){ static auto n=40;return ++n; }
int main(void){
    register auto x=2;
    alignas(16) auto y=40L;
    static thread_local auto q=3;
    constexpr auto local=b;
    static_assert(local.x==42);
    if (inc()!=41 || inc()!=42 || tls!=4 || q!=3) return 1;
    if (f!=0.5 || pn || zero || text[1]!='b' || offset!=data+1 || x+y!=42) return 2;
    if ((unsigned long)&y%16) return 3;
    return call(g,*offset);
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/inference.c" -o "$work/inference"
    status_is 42 "$work/inference"
    "$compiler" "$mode" -c "$work/inference.c" -o "$work/inference.o"
    if command -v "${REFERENCE_CC:-cc}" >/dev/null; then
        "${REFERENCE_CC:-cc}" "$work/inference.o" -o "$work/inference"
        status_is 42 "$work/inference"
    fi
done
echo 'int x=3; int f(void){auto x=x; return x;}' > "$work/broken.c"
reject 'auto object referenced in its initializer' "$work/broken.c"
echo 'auto int x=1;' > "$work/broken.c"
reject 'invalid auto declaration' "$work/broken.c"
echo 'int f(void){register auto x=1; int *p=&x; return *p;}' > "$work/broken.c"
reject 'cannot take address of register object' "$work/broken.c"
echo 'int f(void){auto x=(void)1; return 0;}' > "$work/broken.c"
reject 'invalid auto initializer' "$work/broken.c"
echo 'auto x=1,y=2;' > "$work/broken.c"
reject 'invalid auto declarator' "$work/broken.c"
echo 'int f(void); static auto x=f();' > "$work/broken.c"
reject 'expected a supported integer constant expression' "$work/broken.c"

# Type inference must not retain helpers or emit two copies of the IR.
echo 'constexpr auto d=1.25dd+2.25dd; int main(void){return 42;}' > "$work/probe.c"
echo 'constexpr _Decimal64 d=1.25dd+2.25dd; int main(void){return 42;}' > "$work/typed.c"
"$compiler" "$work/probe.c" -o "$work/probe"
"$compiler" "$work/typed.c" -o "$work/typed"
cmp "$work/probe" "$work/typed"
echo 'auto x=40+2; int main(void){return x;}' > "$work/probe.c"
"$compiler" --emit-ir "$work/probe.c" > "$work/probe.ir"
test "$(grep -c '^bin +' "$work/probe.ir")" = 1

cat > "$work/related.c" <<'SRC'
int table[3] = {4,5,6};
int *entry = &2[table];
const int *selected = 1 ? table : (const int *)table;
int check(int n) {
    if (*entry != 6 || selected != table) return 4;
    int a[3][n];
    const int (*p)[n] = a;
    volatile int *v = a[1];
    const volatile int *q = &2[v];
    2[1[a]] = 42;
    if (p >= a+2 || (a+2)-p != 2 || p-(a+1) != -1) return 1;
    if (q <= v || v-q != -2 || q-v != 2 || q != &a[1][2]) return 2;
    if (1["abc"] != 'b') return 3;
    return 2[1[p]];
}
int main(void) { return check(5); }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/related.c" -o "$work/related"
    status_is 42 "$work/related"
done
echo 'int a; const int b=0; int *p=1 ? &a : &b;' > "$work/broken.c"
reject 'pointer conversion discards qualifiers' "$work/broken.c"
echo 'int f(const int **p, int **q){return p < q;}' > "$work/broken.c"
reject 'invalid relational pointer comparison' "$work/broken.c"
echo 'long f(const int **p, int **q){return p - q;}' > "$work/broken.c"
reject 'invalid pointer arithmetic' "$work/broken.c"
echo 'int f(int *p){return 1.0[p];}' > "$work/broken.c"
reject 'subscript requires integer index' "$work/broken.c"
echo 'int f(const int *p){return 1[p]=3;}' > "$work/broken.c"
reject 'modification of const object' "$work/broken.c"

cat > "$work/null-source.c" <<'SRC'
typedef typeof(nullptr) N;
typedef int (*Fn)(void);
Fn global = (void *)0;
N a = 1-1, b = (void *)0;
int answer(void) { return 42; }
Fn select(int c) { return c ? answer : (void *)0; }
N pass(N v) { return v; }
int main(void) {
    Fn p = (void *)0;
    N n = (void *)0;
    n = 3-3;
    if (n != 0 || pass((void *)0) != nullptr || a != b) return 1;
    if (p != (void *)0 || (void *)0 != global) return 2;
    if (select(0) || !select(1)) return 3;
    if (!_Generic(1 ? (void *)0 : p, Fn: 1, default: 0)) return 4;
    return select(1)();
}
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/null-source.c" -o "$work/null-source"
    status_is 42 "$work/null-source"
done
for bad in 'typeof(nullptr) n=(int*)0;' \
           'int f(void *p){typeof(nullptr) n=p;return !n;}' \
           'typeof(nullptr) f(void){return (typeof(nullptr))0;}' \
           'int f(void){typeof(nullptr) n=1;return !n;}'; do
    echo "$bad" > "$work/broken.c"
    reject 'expected nullptr_t value' "$work/broken.c"
done
echo 'int f(void){return (void*)0 == 1;}' > "$work/broken.c"
reject 'invalid pointer comparison' "$work/broken.c"
echo 'int f(int (*p)(void)){return p == (void*)1;}' > "$work/broken.c"
reject 'incompatible function pointer conversion' "$work/broken.c"

cat > "$work/skip-static.c" <<'SRC'
extern long double ext(void);
extern int *missing(void);
static_assert(1 || (int)ext());
static_assert(!(0 && (int)ext()));
int data[4]={0,42,2,3};
int *a = 1 ? data+1 : missing();
int *b = 0 ? data + (1/0) : data+1;
int *c = data + (1 || (1/0));
int *d = data + (0 && (int)ext());
int *e = (1 ? data : (missing(),data)) + (-1 == 4294967295u);
int *f = 0 ? missing() : 1 ? data+1 : missing();
int main(void) { return a==b && b==c && d==data && e==a && f==e ? *c : 1; }
SRC
for mode in -O0 -Oz; do
    "$compiler" "$mode" "$work/skip-static.c" -o "$work/skip-static"
    status_is 42 "$work/skip-static"
    "$compiler" "$mode" -c "$work/skip-static.c" -o "$work/skip-static.o"
    if command -v nm >/dev/null; then
        test -z "$(nm -u "$work/skip-static.o")"
    fi
done
for bad in '1 << 32' '2147483647 + 1' '(-9223372036854775807L-1)/-1' '9223372036854775807L'; do
    echo "int x; int *p = &x + ($bad);" > "$work/broken.c"
    reject 'invalid integer constant operation' "$work/broken.c"
done
echo 'int x; int *p = 1 ? &x + (1/0) : &x;' > "$work/broken.c"
reject 'division by zero in constant expression' "$work/broken.c"
echo 'int x; int *p = 1 ? &x : 7;' > "$work/broken.c"
reject 'incompatible conditional operands' "$work/broken.c"

if command -v python3 >/dev/null 2>&1; then
    script_dir=$(dirname "$0")
    python3 "$script_dir/tasks.py" "$compiler"
    if command -v clang >/dev/null 2>&1; then
        python3 "$script_dir/clang_aux.py" "$compiler"
    fi
fi

echo "Passed AtomCC regression checks with $compiler"
