/* Native fallback for generic atomic ABI calls. ET_REL objects use libatomic. */
char atomic_runtime_source[] =
"_Atomic unsigned char __atom_generic_lock;\n"
"void __atom_generic_acquire(void){while(__atom_atomic_exchange(&__atom_generic_lock,1)) {}}\n"
"void __atom_generic_release(void){__atom_atomic_store(&__atom_generic_lock,0);}\n"
"void __atomic_load(unsigned long n,void *ptr,void *out,int order){"
"__atom_generic_acquire();unsigned char *p=ptr,*r=out;unsigned long i=0;"
"while(i<n){r[i]=p[i];i++;}__atom_generic_release();}\n"
"void __atomic_store(unsigned long n,void *ptr,void *value,int order){"
"__atom_generic_acquire();unsigned char *p=ptr,*v=value;unsigned long i=0;"
"while(i<n){p[i]=v[i];i++;}__atom_generic_release();}\n"
"void __atomic_exchange(unsigned long n,void *ptr,void *value,void *out,int order){"
"__atom_generic_acquire();unsigned char *p=ptr,*v=value,*r=out;unsigned long i=0;"
"while(i<n){r[i]=p[i];p[i]=v[i];i++;}__atom_generic_release();}\n"
"bool __atomic_compare_exchange(unsigned long n,void *ptr,void *expected,void *value,int success,int failure){"
"__atom_generic_acquire();unsigned char *p=ptr,*e=expected,*v=value;unsigned long i=0;bool same=true;"
"while(i<n){if(p[i]!=e[i])same=false;i++;}i=0;"
"while(i<n){if(same)p[i]=v[i];else e[i]=p[i];i++;}__atom_generic_release();return same;}\n";

long atomic_runtime_needed(void) {
    if (object_mode) return 0;
    long i = 0;
    while (i < fix_count) {
        if (fix_kind[i] == 4) {
            long j = 0;
            while (j < 4) {
                if (atomic_generic_helpers[j] && fix_symbol[i] == atomic_generic_helpers[j]) return 1;
                j = j + 1;
            }
        }
        i = i + 1;
    }
    return 0;
}
