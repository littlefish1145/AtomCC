/* Minimal freestanding memory support. Hosted and ET_REL output retain
 * external references for the selected system library or application. */
char *memory_name(long i) {
    if (i == 0) return "memcpy";
    if (i == 1) return "memmove";
    if (i == 2) return "memset";
    if (i == 3) return "memcmp";
    return "memchr";
}

char *memory_source(long i) {
    if (i == 0) return
        "void *memcpy(void *restrict dest,const void *restrict src,unsigned long n){"
        "unsigned char *d=dest;const unsigned char *s=src;unsigned long i=0;"
        "while(i<n){d[i]=s[i];i=i+1;}return dest;}\n";
    if (i == 1) return
        "void *memmove(void *dest,const void *src,unsigned long n){"
        "unsigned char *d=dest;const unsigned char *s=src;"
        "if((unsigned long)d<(unsigned long)s){unsigned long i=0;while(i<n){d[i]=s[i];i=i+1;}}"
        "else {while(n){n=n-1;d[n]=s[n];}}return dest;}\n";
    if (i == 2) return
        "void *memset(void *dest,int c,unsigned long n){"
        "unsigned char *d=dest;unsigned long i=0;while(i<n){d[i]=(unsigned char)c;i=i+1;}return dest;}\n";
    if (i == 3) return
        "int memcmp(const void *a,const void *b,unsigned long n){"
        "const unsigned char *x=a,*y=b;unsigned long i=0;"
        "while(i<n){if(x[i]!=y[i])return (int)x[i]-(int)y[i];i=i+1;}return 0;}\n";
    return
        "void *memchr(const void *src,int c,unsigned long n){"
        "const unsigned char *s=src;unsigned long i=0;"
        "while(i<n){if(s[i]==(unsigned char)c)return (void *)(s+i);i=i+1;}return (void *)0;}\n";
}

long memory_symbol_mask(long g) {
    if (g <= 0 || g > globals || g_kind[g] != GLOBAL_FUNCTION || g_defined[g] || g_static[g]) return 0;
    long i = 0;
    while (i < 5) {
        if (named(g_name[g], g_len[g], memory_name(i))) return 1 << i;
        i = i + 1;
    }
    return 0;
}

long memory_runtime_mask(void) {
    if (object_mode || libc_mode) return 0;
    long mask = 0;
    long i = 0;
    while (i < fix_count) {
        if (fix_kind[i] == 2 || fix_kind[i] == 4 || fix_kind[i] == 9)
            mask = mask | memory_symbol_mask(fix_symbol[i]);
        i = i + 1;
    }
    i = 0;
    while (i < data_fix_count) {
        mask = mask | memory_symbol_mask(data_fix_symbol[i]);
        i = i + 1;
    }
    return mask;
}
