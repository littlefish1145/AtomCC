/* Compile Annex-G complex and decimal helpers with AtomCC itself on first use. */

#include "decimal_helpers.h"
#include "decimal_runtime_text.h"

char runtime_source_1[] =
"union __atom_uf { float f; unsigned int u; };\n"
"union __atom_ud { double f; unsigned long u; };\n"
"union __atom_ul { long double f; unsigned long w[2]; };\n"
"int __atom_isnan_f(float x) { union __atom_uf v; v.f = x; return (v.u & 0x7fffffffU) > 0x7f800000U; }\n"
"int __atom_isinf_f(float x) { union __atom_uf v; v.f = x; return (v.u & 0x7fffffffU) == 0x7f800000U; }\n"
"int __atom_isfinite_f(float x) { union __atom_uf v; v.f = x; return (v.u & 0x7fffffffU) < 0x7f800000U; }\n"
"float __atom_inf_f(void) { union __atom_uf v; v.u = 0x7f800000U; return v.f; }\n"
"float __atom_copysign_f(float m, float s) { union __atom_uf a; union __atom_uf b; a.f = m; b.f = s; a.u = (a.u & 0x7fffffffU) | (b.u & 0x80000000U); return a.f; }\n"
"float __atom_abs_f(float x) { union __atom_uf v; v.f = x; v.u = v.u & 0x7fffffffU; return v.f; }\n"
"float __atom_mono_f(float x) { if (__atom_isinf_f(x)) return __atom_copysign_f(1.0F, x); return __atom_copysign_f(0.0F, x); }\n"
"int __atom_isnan_d(double x) { union __atom_ud v; v.f = x; return (v.u & 0x7fffffffffffffffUL) > 0x7ff0000000000000UL; }\n"
"int __atom_isinf_d(double x) { union __atom_ud v; v.f = x; return (v.u & 0x7fffffffffffffffUL) == 0x7ff0000000000000UL; }\n"
"int __atom_isfinite_d(double x) { union __atom_ud v; v.f = x; return (v.u & 0x7fffffffffffffffUL) < 0x7ff0000000000000UL; }\n"
"double __atom_inf_d(void) { union __atom_ud v; v.u = 0x7ff0000000000000UL; return v.f; }\n"
"double __atom_copysign_d(double m, double s) { union __atom_ud a; union __atom_ud b; a.f = m; b.f = s; a.u = (a.u & 0x7fffffffffffffffUL) | (b.u & 0x8000000000000000UL); return a.f; }\n"
"double __atom_abs_d(double x) { union __atom_ud v; v.f = x; v.u = v.u & 0x7fffffffffffffffUL; return v.f; }\n"
"double __atom_mono_d(double x) { if (__atom_isinf_d(x)) return __atom_copysign_d(1.0, x); return __atom_copysign_d(0.0, x); }\n"
"int __atom_isnan_l(long double x) { union __atom_ul v; v.f = x; return (v.w[1] & 0x7fffUL) == 0x7fffUL && v.w[0] != 0x8000000000000000UL; }\n"
"int __atom_isinf_l(long double x) { union __atom_ul v; v.f = x; return (v.w[1] & 0x7fffUL) == 0x7fffUL && v.w[0] == 0x8000000000000000UL; }\n"
"int __atom_isfinite_l(long double x) { union __atom_ul v; v.f = x; return (v.w[1] & 0x7fffUL) != 0x7fffUL; }\n"
"long double __atom_inf_l(void) { union __atom_ul v; v.w[0] = 0x8000000000000000UL; v.w[1] = 0x7fffUL; return v.f; }\n"
"long double __atom_copysign_l(long double m, long double s) { union __atom_ul a; union __atom_ul b; a.f = m; b.f = s; a.w[1] = (a.w[1] & 0x7fffUL) | (b.w[1] & 0x8000UL); return a.f; }\n"
"long double __atom_abs_l(long double x) { union __atom_ul v; v.f = x; v.w[1] = v.w[1] & 0x7fffUL; return v.f; }\n"
"long double __atom_mono_l(long double x) { if (__atom_isinf_l(x)) return __atom_copysign_l(1.0L, x); return __atom_copysign_l(0.0L, x); }\n";

char runtime_source_2[] =
"void __atom_mul_f(float *a, float *b, float *z) {\n"
"  float ar = a[0], ai = a[1], br = b[0], bi = b[1];\n"
"  float ac = ar * br, bd = ai * bi, ad = ar * bi, bc = ai * br;\n"
"  float x = ac - bd, y = ad + bc;\n"
"  int recalc = 0;\n"
"  if (__atom_isnan_f(x) && __atom_isnan_f(y)) {\n"
"    if (__atom_isinf_f(ar) || __atom_isinf_f(ai)) {\n"
"      ar = __atom_mono_f(ar); ai = __atom_mono_f(ai);\n"
"      if (__atom_isnan_f(br)) br = __atom_copysign_f(0.0F, br);\n"
"      if (__atom_isnan_f(bi)) bi = __atom_copysign_f(0.0F, bi);\n"
"      recalc = 1;\n"
"    }\n"
"    if (__atom_isinf_f(br) || __atom_isinf_f(bi)) {\n"
"      br = __atom_mono_f(br); bi = __atom_mono_f(bi);\n"
"      if (__atom_isnan_f(ar)) ar = __atom_copysign_f(0.0F, ar);\n"
"      if (__atom_isnan_f(ai)) ai = __atom_copysign_f(0.0F, ai);\n"
"      recalc = 1;\n"
"    }\n"
"    if (!recalc && (__atom_isinf_f(ac) || __atom_isinf_f(bd) || __atom_isinf_f(ad) || __atom_isinf_f(bc))) {\n"
"      if (__atom_isnan_f(ar)) ar = __atom_copysign_f(0.0F, ar);\n"
"      if (__atom_isnan_f(ai)) ai = __atom_copysign_f(0.0F, ai);\n"
"      if (__atom_isnan_f(br)) br = __atom_copysign_f(0.0F, br);\n"
"      if (__atom_isnan_f(bi)) bi = __atom_copysign_f(0.0F, bi);\n"
"      recalc = 1;\n"
"    }\n"
"    if (recalc) {\n"
"      float infv = __atom_inf_f();\n"
"      x = infv * (ar * br - ai * bi);\n"
"      y = infv * (ar * bi + ai * br);\n"
"    }\n"
"  }\n"
"  z[0] = x; z[1] = y;\n"
"}\n"
"void __atom_mul_d(double *a, double *b, double *z) {\n"
"  double ar = a[0], ai = a[1], br = b[0], bi = b[1];\n"
"  double ac = ar * br, bd = ai * bi, ad = ar * bi, bc = ai * br;\n"
"  double x = ac - bd, y = ad + bc;\n"
"  int recalc = 0;\n"
"  if (__atom_isnan_d(x) && __atom_isnan_d(y)) {\n"
"    if (__atom_isinf_d(ar) || __atom_isinf_d(ai)) {\n"
"      ar = __atom_mono_d(ar); ai = __atom_mono_d(ai);\n"
"      if (__atom_isnan_d(br)) br = __atom_copysign_d(0.0, br);\n"
"      if (__atom_isnan_d(bi)) bi = __atom_copysign_d(0.0, bi);\n"
"      recalc = 1;\n"
"    }\n"
"    if (__atom_isinf_d(br) || __atom_isinf_d(bi)) {\n"
"      br = __atom_mono_d(br); bi = __atom_mono_d(bi);\n"
"      if (__atom_isnan_d(ar)) ar = __atom_copysign_d(0.0, ar);\n"
"      if (__atom_isnan_d(ai)) ai = __atom_copysign_d(0.0, ai);\n"
"      recalc = 1;\n"
"    }\n"
"    if (!recalc && (__atom_isinf_d(ac) || __atom_isinf_d(bd) || __atom_isinf_d(ad) || __atom_isinf_d(bc))) {\n"
"      if (__atom_isnan_d(ar)) ar = __atom_copysign_d(0.0, ar);\n"
"      if (__atom_isnan_d(ai)) ai = __atom_copysign_d(0.0, ai);\n"
"      if (__atom_isnan_d(br)) br = __atom_copysign_d(0.0, br);\n"
"      if (__atom_isnan_d(bi)) bi = __atom_copysign_d(0.0, bi);\n"
"      recalc = 1;\n"
"    }\n"
"    if (recalc) {\n"
"      double infv = __atom_inf_d();\n"
"      x = infv * (ar * br - ai * bi);\n"
"      y = infv * (ar * bi + ai * br);\n"
"    }\n"
"  }\n"
"  z[0] = x; z[1] = y;\n"
"}\n"
"void __atom_mul_l(long double *a, long double *b, long double *z) {\n"
"  long double ar = a[0], ai = a[1], br = b[0], bi = b[1];\n"
"  long double ac = ar * br, bd = ai * bi, ad = ar * bi, bc = ai * br;\n"
"  long double x = ac - bd, y = ad + bc;\n"
"  int recalc = 0;\n"
"  if (__atom_isnan_l(x) && __atom_isnan_l(y)) {\n"
"    if (__atom_isinf_l(ar) || __atom_isinf_l(ai)) {\n"
"      ar = __atom_mono_l(ar); ai = __atom_mono_l(ai);\n"
"      if (__atom_isnan_l(br)) br = __atom_copysign_l(0.0L, br);\n"
"      if (__atom_isnan_l(bi)) bi = __atom_copysign_l(0.0L, bi);\n"
"      recalc = 1;\n"
"    }\n"
"    if (__atom_isinf_l(br) || __atom_isinf_l(bi)) {\n"
"      br = __atom_mono_l(br); bi = __atom_mono_l(bi);\n"
"      if (__atom_isnan_l(ar)) ar = __atom_copysign_l(0.0L, ar);\n"
"      if (__atom_isnan_l(ai)) ai = __atom_copysign_l(0.0L, ai);\n"
"      recalc = 1;\n"
"    }\n"
"    if (!recalc && (__atom_isinf_l(ac) || __atom_isinf_l(bd) || __atom_isinf_l(ad) || __atom_isinf_l(bc))) {\n"
"      if (__atom_isnan_l(ar)) ar = __atom_copysign_l(0.0L, ar);\n"
"      if (__atom_isnan_l(ai)) ai = __atom_copysign_l(0.0L, ai);\n"
"      if (__atom_isnan_l(br)) br = __atom_copysign_l(0.0L, br);\n"
"      if (__atom_isnan_l(bi)) bi = __atom_copysign_l(0.0L, bi);\n"
"      recalc = 1;\n"
"    }\n"
"    if (recalc) {\n"
"      long double infv = __atom_inf_l();\n"
"      x = infv * (ar * br - ai * bi);\n"
"      y = infv * (ar * bi + ai * br);\n"
"    }\n"
"  }\n"
"  z[0] = x; z[1] = y;\n"
"}\n";

char runtime_source_3[] =
"void __atom_div_f(float *a, float *b, float *z) {\n"
"  float ar = a[0], ai = a[1], br = b[0], bi = b[1];\n"
"  double da = ar, db = ai, dc = br, dd = bi;\n"
"  double den = (dc * dc) + (dd * dd);\n"
"  float qr = (float)(((da * dc) + (db * dd)) / den);\n"
"  float qi = (float)(((db * dc) - (da * dd)) / den);\n"
"  if (__atom_isnan_f(qr) && __atom_isnan_f(qi)) {\n"
"    if (br == 0.0F && bi == 0.0F && (!__atom_isnan_f(ar) || !__atom_isnan_f(ai))) {\n"
"      float sb = __atom_copysign_f(__atom_inf_f(), br);\n"
"      qr = sb * ar; qi = sb * ai;\n"
"    } else if ((__atom_isinf_f(ar) || __atom_isinf_f(ai)) && __atom_isfinite_f(br) && __atom_isfinite_f(bi)) {\n"
"      float ma = __atom_mono_f(ar), mb = __atom_mono_f(ai), infv = __atom_inf_f();\n"
"      qr = infv * (ma * br + mb * bi);\n"
"      qi = infv * (mb * br - ma * bi);\n"
"    } else if ((__atom_isinf_f(br) || __atom_isinf_f(bi)) && __atom_isfinite_f(ar) && __atom_isfinite_f(ai)) {\n"
"      float cb = __atom_mono_f(br), db2 = __atom_mono_f(bi);\n"
"      qr = 0.0F * (ar * cb + ai * db2);\n"
"      qi = 0.0F * (ai * cb - ar * db2);\n"
"    }\n"
"  }\n"
"  z[0] = qr; z[1] = qi;\n"
"}\n"
"void __atom_div_d(double *a, double *b, double *z) {\n"
"  double ar = a[0], ai = a[1], br = b[0], bi = b[1];\n"
"  double den, ratio, qr, qi;\n"
"  double rb = 0x1.fffffffffffffp1022;\n"
"  double rmin = 0x1p-1022;\n"
"  double rmin2 = 0x1p-52;\n"
"  double rmins = 0x1p52;\n"
"  double rmax2 = 0x1.fffffffffffffp970;\n"
"  if (__atom_abs_d(br) < __atom_abs_d(bi)) {\n"
"    if (__atom_abs_d(bi) >= rb) { ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2; }\n"
"    if (__atom_abs_d(bi) < rmin2) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }\n"
"    else if (((__atom_abs_d(ar) < rmin) && (__atom_abs_d(ai) < rmax2) && (__atom_abs_d(bi) < rmax2)) || ((__atom_abs_d(ai) < rmin) && (__atom_abs_d(ar) < rmax2) && (__atom_abs_d(bi) < rmax2))) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }\n"
"    ratio = br / bi;\n"
"    den = (br * ratio) + bi;\n"
"    if (__atom_abs_d(ratio) > rmin) {\n"
"      qr = ((ar * ratio) + ai) / den;\n"
"      qi = ((ai * ratio) - ar) / den;\n"
"    } else {\n"
"      qr = ((br * (ar / bi)) + ai) / den;\n"
"      qi = ((br * (ai / bi)) - ar) / den;\n"
"    }\n"
"  } else {\n"
"    if (__atom_abs_d(br) >= rb) { ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2; }\n"
"    if (__atom_abs_d(br) < rmin2) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }\n"
"    else if (((__atom_abs_d(ar) < rmin) && (__atom_abs_d(ai) < rmax2) && (__atom_abs_d(br) < rmax2)) || ((__atom_abs_d(ai) < rmin) && (__atom_abs_d(ar) < rmax2) && (__atom_abs_d(br) < rmax2))) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }\n"
"    ratio = bi / br;\n"
"    den = (bi * ratio) + br;\n"
"    if (__atom_abs_d(ratio) > rmin) {\n"
"      qr = ((ai * ratio) + ar) / den;\n"
"      qi = (ai - (ar * ratio)) / den;\n"
"    } else {\n"
"      qr = (ar + (bi * (ai / br))) / den;\n"
"      qi = (ai - (bi * (ar / br))) / den;\n"
"    }\n"
"  }\n"
"  if (__atom_isnan_d(qr) && __atom_isnan_d(qi)) {\n"
"    if (br == 0.0 && bi == 0.0 && (!__atom_isnan_d(ar) || !__atom_isnan_d(ai))) {\n"
"      double sb = __atom_copysign_d(__atom_inf_d(), br);\n"
"      qr = sb * ar; qi = sb * ai;\n"
"    } else if ((__atom_isinf_d(ar) || __atom_isinf_d(ai)) && __atom_isfinite_d(br) && __atom_isfinite_d(bi)) {\n"
"      double ma = __atom_mono_d(ar), mb = __atom_mono_d(ai), infv = __atom_inf_d();\n"
"      qr = infv * (ma * br + mb * bi);\n"
"      qi = infv * (mb * br - ma * bi);\n"
"    } else if ((__atom_isinf_d(br) || __atom_isinf_d(bi)) && __atom_isfinite_d(ar) && __atom_isfinite_d(ai)) {\n"
"      double cb = __atom_mono_d(br), db2 = __atom_mono_d(bi);\n"
"      qr = 0.0 * (ar * cb + ai * db2);\n"
"      qi = 0.0 * (ai * cb - ar * db2);\n"
"    }\n"
"  }\n"
"  z[0] = qr; z[1] = qi;\n"
"}\n";

char runtime_source_4[] =
"void __atom_div_l(long double *a, long double *b, long double *z) {\n"
"  long double ar = a[0], ai = a[1], br = b[0], bi = b[1];\n"
"  long double den, ratio, qr, qi;\n"
"  long double rb = 0x1.fffffffffffffffep16382L;\n"
"  long double rmin = 0x1p-16382L;\n"
"  long double rmin2 = 0x1p-63L;\n"
"  long double rmins = 0x1p63L;\n"
"  long double rmax2 = 0x1.fffffffffffffffep16319L;\n"
"  if (__atom_abs_l(br) < __atom_abs_l(bi)) {\n"
"    if (__atom_abs_l(bi) >= rb) { ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2; }\n"
"    if (__atom_abs_l(bi) < rmin2) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }\n"
"    else if (((__atom_abs_l(ar) < rmin) && (__atom_abs_l(ai) < rmax2) && (__atom_abs_l(bi) < rmax2)) || ((__atom_abs_l(ai) < rmin) && (__atom_abs_l(ar) < rmax2) && (__atom_abs_l(bi) < rmax2))) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }\n"
"    ratio = br / bi;\n"
"    den = (br * ratio) + bi;\n"
"    if (__atom_abs_l(ratio) > rmin) {\n"
"      qr = ((ar * ratio) + ai) / den;\n"
"      qi = ((ai * ratio) - ar) / den;\n"
"    } else {\n"
"      qr = ((br * (ar / bi)) + ai) / den;\n"
"      qi = ((br * (ai / bi)) - ar) / den;\n"
"    }\n"
"  } else {\n"
"    if (__atom_abs_l(br) >= rb) { ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2; }\n"
"    if (__atom_abs_l(br) < rmin2) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }\n"
"    else if (((__atom_abs_l(ar) < rmin) && (__atom_abs_l(ai) < rmax2) && (__atom_abs_l(br) < rmax2)) || ((__atom_abs_l(ai) < rmin) && (__atom_abs_l(ar) < rmax2) && (__atom_abs_l(br) < rmax2))) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }\n"
"    ratio = bi / br;\n"
"    den = (bi * ratio) + br;\n"
"    if (__atom_abs_l(ratio) > rmin) {\n"
"      qr = ((ai * ratio) + ar) / den;\n"
"      qi = (ai - (ar * ratio)) / den;\n"
"    } else {\n"
"      qr = (ar + (bi * (ai / br))) / den;\n"
"      qi = (ai - (bi * (ar / br))) / den;\n"
"    }\n"
"  }\n"
"  if (__atom_isnan_l(qr) && __atom_isnan_l(qi)) {\n"
"    if (br == 0.0L && bi == 0.0L && (!__atom_isnan_l(ar) || !__atom_isnan_l(ai))) {\n"
"      long double sb = __atom_copysign_l(__atom_inf_l(), br);\n"
"      qr = sb * ar; qi = sb * ai;\n"
"    } else if ((__atom_isinf_l(ar) || __atom_isinf_l(ai)) && __atom_isfinite_l(br) && __atom_isfinite_l(bi)) {\n"
"      long double ma = __atom_mono_l(ar), mb = __atom_mono_l(ai), infv = __atom_inf_l();\n"
"      qr = infv * (ma * br + mb * bi);\n"
"      qi = infv * (mb * br - ma * bi);\n"
"    } else if ((__atom_isinf_l(br) || __atom_isinf_l(bi)) && __atom_isfinite_l(ar) && __atom_isfinite_l(ai)) {\n"
"      long double cb = __atom_mono_l(br), db2 = __atom_mono_l(bi);\n"
"      qr = 0.0L * (ar * cb + ai * db2);\n"
"      qi = 0.0L * (ai * cb - ar * db2);\n"
"    }\n"
"  }\n"
"  z[0] = qr; z[1] = qi;\n"
"}\n";

void append_runtime_source(char *text) {
    long n = slen(text);
    if (source_size + n + 1 >= SOURCE_CAPACITY) fail("source capacity exceeded");
    long i = 0;
    while (i < n) {
        source[source_size] = text[i];
        source_size = source_size + 1;
        i = i + 1;
    }
}

void runtime_translation_unit(long definitions, long definitions_end) {
    /* Only retained calls need helpers. Type probes and unevaluated
     * expressions have already discarded their relocation records. */
    long runtime_needed = 0;
    long decimal_runtime_needed = 0;
    long fix = 0;
    while (fix < fix_count) {
        if (fix_kind[fix] == 10) {
            if (fix_symbol[fix] >= 100) decimal_runtime_needed = 1;
            else runtime_needed = 1;
        }
        fix = fix + 1;
    }
    long memory_needed = memory_runtime_mask();
    long atomic_needed = atomic_runtime_needed();
    if (!runtime_needed && !decimal_runtime_needed && !memory_needed && !atomic_needed) return;
    macro_count = 0;
    parameter_used = 0;
    predefined_count = 0;
    cursor = definitions;
    limit = definitions_end;
    space();
    predefined_count = macro_count;
    physical_name = input_name = "<runtime>";
    scan_line = 1 - splice_count;
    input_line = 1;
    cond_depth = 0;
    cond_floor = 0;
    include_depth = 0;
    macro_depth = 0;
    prescan_depth = 0;
    nesting = 0;
    depth = 0;
    constant_context = 0;
    lvalue = 0;
    array_size = 0;
    long first = globals + 1;
    long saved_ir = dump_ir;
    dump_ir = 0;
    long start_pos = source_size;
    if (atomic_needed) append_runtime_source(atomic_runtime_source);
    long mem = 0;
    while (mem < 5) {
        if (memory_needed & (1 << mem)) append_runtime_source(memory_source(mem));
        mem = mem + 1;
    }
    if (decimal_runtime_needed) {
        long part = 0;
        append_runtime_source("int __atom_dec_round(void){return __atom_fenv(13)>>10;}\n"
                              "void __atom_dec_raise(int flags){__atom_fenv(2,flags);}\n");
        while (part < DECIMAL_ENGINE_PARTS) {
            append_runtime_source(decimal_engine_part(part));
            part = part + 1;
        }
        part = 0;
        while (part < DECIMAL_WRAPPER_PARTS) {
            append_runtime_source(decimal_wrapper_part(part));
            part = part + 1;
        }
    }
    if (runtime_needed) {
        append_runtime_source(runtime_source_1);
        append_runtime_source(runtime_source_2);
        append_runtime_source(runtime_source_3);
        append_runtime_source(runtime_source_4);
    }
    source[source_size] = 0;
    source_size = source_size + 1;
    cursor = start_pos;
    limit = source_size - 1;
    next();
    translation_unit();
    dump_ir = saved_ir;
    long i = first;
    while (i <= globals) {
        helper_global[i] = 1;
        i = i + 1;
    }
    if (runtime_needed) {
        i = 1;
        while (i <= globals) {
            if (named(g_name[i], g_len[i], "__atom_mul_f")) runtime_helpers[0] = i;
            else if (named(g_name[i], g_len[i], "__atom_mul_d")) runtime_helpers[1] = i;
            else if (named(g_name[i], g_len[i], "__atom_mul_l")) runtime_helpers[2] = i;
            else if (named(g_name[i], g_len[i], "__atom_div_f")) runtime_helpers[3] = i;
            else if (named(g_name[i], g_len[i], "__atom_div_d")) runtime_helpers[4] = i;
            else if (named(g_name[i], g_len[i], "__atom_div_l")) runtime_helpers[5] = i;
            i = i + 1;
        }
        i = 0;
        while (i < 6) {
            if (!runtime_helpers[i]) fail("missing complex runtime helper");
            i = i + 1;
        }
    }
    if (decimal_runtime_needed) {
        long id = 0;
        while (id < DEC_HELPER_COUNT) {
            char *hname = dec_helper_name(id);
            long found = 0;
            long j = 1;
            while (j <= globals) {
                if (g_kind[j] == GLOBAL_FUNCTION && named(g_name[j], g_len[j], hname)) {
                    found = j;
                    break;
                }
                j = j + 1;
            }
            if (!found) fail("missing decimal runtime helper");
            runtime_dec_helpers[id] = found;
            id = id + 1;
        }
    }
    i = 0;
    while (i < fix_count) {
        if (fix_kind[i] == 10) {
            long k = fix_symbol[i];
            if (k < 100) fix_symbol[i] = runtime_helpers[k];
            else fix_symbol[i] = runtime_dec_helpers[k - 100];
            fix_kind[i] = 4;
        }
        i = i + 1;
    }
}
