#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <float.h>
#include <assert.h>
#if __has_include(<stdbit.h>)
#include <stdbit.h>
#endif
static int report(const char *fmt, ...) {
    va_list a;
    va_start(a);
    int n = vprintf(fmt, a);
    va_end(a);
    return n;
}
int main(void) {
    char *s = malloc(32);
    if (!s) return 1;
    strcpy(s, "Hello");
    assert(strlen(s) == 5);
    FILE *f = tmpfile();
    if (!f) return 2;
    if (fputs(s, f) < 0) return 3;
    rewind(f);
    memset(s, 0, 32);
    if (!fgets(s, 32, f) || strcmp(s, "Hello")) return 4;
    fclose(f);
    free(s);
    _Atomic uint64_t value = 40;
    if (atomic_fetch_add(&value, 2) != 40 || atomic_load(&value) != 42) return 5;
    if (UINT64_MAX <= (uint64_t)INT_MAX || DBL_MANT_DIG != 53) return 6;
#if __has_include(<stdbit.h>)
    if (stdc_count_ones(0x33u) != 4) return 7;
#endif
    return report("Hello, AtomCC %d\n", (int)atomic_load(&value)) == 17 ? 0 : 8;
}
