/* C source for the embedded Annex-G complex runtime.
 * Regenerate the packed copy with tests/gen_decimal.py. */
union __atom_uf { float f; unsigned int u; };
union __atom_ud { double f; unsigned long u; };
union __atom_ul { long double f; unsigned long w[2]; };
int __atom_isnan_f(float x) { union __atom_uf v; v.f = x; return (v.u & 0x7fffffffU) > 0x7f800000U; }
int __atom_isinf_f(float x) { union __atom_uf v; v.f = x; return (v.u & 0x7fffffffU) == 0x7f800000U; }
int __atom_isfinite_f(float x) { union __atom_uf v; v.f = x; return (v.u & 0x7fffffffU) < 0x7f800000U; }
float __atom_inf_f(void) { union __atom_uf v; v.u = 0x7f800000U; return v.f; }
float __atom_copysign_f(float m, float s) { union __atom_uf a; union __atom_uf b; a.f = m; b.f = s; a.u = (a.u & 0x7fffffffU) | (b.u & 0x80000000U); return a.f; }
float __atom_abs_f(float x) { union __atom_uf v; v.f = x; v.u = v.u & 0x7fffffffU; return v.f; }
float __atom_mono_f(float x) { if (__atom_isinf_f(x)) return __atom_copysign_f(1.0F, x); return __atom_copysign_f(0.0F, x); }
int __atom_isnan_d(double x) { union __atom_ud v; v.f = x; return (v.u & 0x7fffffffffffffffUL) > 0x7ff0000000000000UL; }
int __atom_isinf_d(double x) { union __atom_ud v; v.f = x; return (v.u & 0x7fffffffffffffffUL) == 0x7ff0000000000000UL; }
int __atom_isfinite_d(double x) { union __atom_ud v; v.f = x; return (v.u & 0x7fffffffffffffffUL) < 0x7ff0000000000000UL; }
double __atom_inf_d(void) { union __atom_ud v; v.u = 0x7ff0000000000000UL; return v.f; }
double __atom_copysign_d(double m, double s) { union __atom_ud a; union __atom_ud b; a.f = m; b.f = s; a.u = (a.u & 0x7fffffffffffffffUL) | (b.u & 0x8000000000000000UL); return a.f; }
double __atom_abs_d(double x) { union __atom_ud v; v.f = x; v.u = v.u & 0x7fffffffffffffffUL; return v.f; }
double __atom_mono_d(double x) { if (__atom_isinf_d(x)) return __atom_copysign_d(1.0, x); return __atom_copysign_d(0.0, x); }
int __atom_isnan_l(long double x) { union __atom_ul v; v.f = x; return (v.w[1] & 0x7fffUL) == 0x7fffUL && v.w[0] != 0x8000000000000000UL; }
int __atom_isinf_l(long double x) { union __atom_ul v; v.f = x; return (v.w[1] & 0x7fffUL) == 0x7fffUL && v.w[0] == 0x8000000000000000UL; }
int __atom_isfinite_l(long double x) { union __atom_ul v; v.f = x; return (v.w[1] & 0x7fffUL) != 0x7fffUL; }
long double __atom_inf_l(void) { union __atom_ul v; v.w[0] = 0x8000000000000000UL; v.w[1] = 0x7fffUL; return v.f; }
long double __atom_copysign_l(long double m, long double s) { union __atom_ul a; union __atom_ul b; a.f = m; b.f = s; a.w[1] = (a.w[1] & 0x7fffUL) | (b.w[1] & 0x8000UL); return a.f; }
long double __atom_abs_l(long double x) { union __atom_ul v; v.f = x; v.w[1] = v.w[1] & 0x7fffUL; return v.f; }
long double __atom_mono_l(long double x) { if (__atom_isinf_l(x)) return __atom_copysign_l(1.0L, x); return __atom_copysign_l(0.0L, x); }
void __atom_mul_f(float *a, float *b, float *z) {
  float ar = a[0], ai = a[1], br = b[0], bi = b[1];
  float ac = ar * br, bd = ai * bi, ad = ar * bi, bc = ai * br;
  float x = ac - bd, y = ad + bc;
  int recalc = 0;
  if (__atom_isnan_f(x) && __atom_isnan_f(y)) {
    if (__atom_isinf_f(ar) || __atom_isinf_f(ai)) {
      ar = __atom_mono_f(ar); ai = __atom_mono_f(ai);
      if (__atom_isnan_f(br)) br = __atom_copysign_f(0.0F, br);
      if (__atom_isnan_f(bi)) bi = __atom_copysign_f(0.0F, bi);
      recalc = 1;
    }
    if (__atom_isinf_f(br) || __atom_isinf_f(bi)) {
      br = __atom_mono_f(br); bi = __atom_mono_f(bi);
      if (__atom_isnan_f(ar)) ar = __atom_copysign_f(0.0F, ar);
      if (__atom_isnan_f(ai)) ai = __atom_copysign_f(0.0F, ai);
      recalc = 1;
    }
    if (!recalc && (__atom_isinf_f(ac) || __atom_isinf_f(bd) || __atom_isinf_f(ad) || __atom_isinf_f(bc))) {
      if (__atom_isnan_f(ar)) ar = __atom_copysign_f(0.0F, ar);
      if (__atom_isnan_f(ai)) ai = __atom_copysign_f(0.0F, ai);
      if (__atom_isnan_f(br)) br = __atom_copysign_f(0.0F, br);
      if (__atom_isnan_f(bi)) bi = __atom_copysign_f(0.0F, bi);
      recalc = 1;
    }
    if (recalc) {
      float infv = __atom_inf_f();
      x = infv * (ar * br - ai * bi);
      y = infv * (ar * bi + ai * br);
    }
  }
  z[0] = x; z[1] = y;
}
void __atom_mul_d(double *a, double *b, double *z) {
  double ar = a[0], ai = a[1], br = b[0], bi = b[1];
  double ac = ar * br, bd = ai * bi, ad = ar * bi, bc = ai * br;
  double x = ac - bd, y = ad + bc;
  int recalc = 0;
  if (__atom_isnan_d(x) && __atom_isnan_d(y)) {
    if (__atom_isinf_d(ar) || __atom_isinf_d(ai)) {
      ar = __atom_mono_d(ar); ai = __atom_mono_d(ai);
      if (__atom_isnan_d(br)) br = __atom_copysign_d(0.0, br);
      if (__atom_isnan_d(bi)) bi = __atom_copysign_d(0.0, bi);
      recalc = 1;
    }
    if (__atom_isinf_d(br) || __atom_isinf_d(bi)) {
      br = __atom_mono_d(br); bi = __atom_mono_d(bi);
      if (__atom_isnan_d(ar)) ar = __atom_copysign_d(0.0, ar);
      if (__atom_isnan_d(ai)) ai = __atom_copysign_d(0.0, ai);
      recalc = 1;
    }
    if (!recalc && (__atom_isinf_d(ac) || __atom_isinf_d(bd) || __atom_isinf_d(ad) || __atom_isinf_d(bc))) {
      if (__atom_isnan_d(ar)) ar = __atom_copysign_d(0.0, ar);
      if (__atom_isnan_d(ai)) ai = __atom_copysign_d(0.0, ai);
      if (__atom_isnan_d(br)) br = __atom_copysign_d(0.0, br);
      if (__atom_isnan_d(bi)) bi = __atom_copysign_d(0.0, bi);
      recalc = 1;
    }
    if (recalc) {
      double infv = __atom_inf_d();
      x = infv * (ar * br - ai * bi);
      y = infv * (ar * bi + ai * br);
    }
  }
  z[0] = x; z[1] = y;
}
void __atom_mul_l(long double *a, long double *b, long double *z) {
  long double ar = a[0], ai = a[1], br = b[0], bi = b[1];
  long double ac = ar * br, bd = ai * bi, ad = ar * bi, bc = ai * br;
  long double x = ac - bd, y = ad + bc;
  int recalc = 0;
  if (__atom_isnan_l(x) && __atom_isnan_l(y)) {
    if (__atom_isinf_l(ar) || __atom_isinf_l(ai)) {
      ar = __atom_mono_l(ar); ai = __atom_mono_l(ai);
      if (__atom_isnan_l(br)) br = __atom_copysign_l(0.0L, br);
      if (__atom_isnan_l(bi)) bi = __atom_copysign_l(0.0L, bi);
      recalc = 1;
    }
    if (__atom_isinf_l(br) || __atom_isinf_l(bi)) {
      br = __atom_mono_l(br); bi = __atom_mono_l(bi);
      if (__atom_isnan_l(ar)) ar = __atom_copysign_l(0.0L, ar);
      if (__atom_isnan_l(ai)) ai = __atom_copysign_l(0.0L, ai);
      recalc = 1;
    }
    if (!recalc && (__atom_isinf_l(ac) || __atom_isinf_l(bd) || __atom_isinf_l(ad) || __atom_isinf_l(bc))) {
      if (__atom_isnan_l(ar)) ar = __atom_copysign_l(0.0L, ar);
      if (__atom_isnan_l(ai)) ai = __atom_copysign_l(0.0L, ai);
      if (__atom_isnan_l(br)) br = __atom_copysign_l(0.0L, br);
      if (__atom_isnan_l(bi)) bi = __atom_copysign_l(0.0L, bi);
      recalc = 1;
    }
    if (recalc) {
      long double infv = __atom_inf_l();
      x = infv * (ar * br - ai * bi);
      y = infv * (ar * bi + ai * br);
    }
  }
  z[0] = x; z[1] = y;
}
void __atom_div_f(float *a, float *b, float *z) {
  float ar = a[0], ai = a[1], br = b[0], bi = b[1];
  double da = ar, db = ai, dc = br, dd = bi;
  double den = (dc * dc) + (dd * dd);
  float qr = (float)(((da * dc) + (db * dd)) / den);
  float qi = (float)(((db * dc) - (da * dd)) / den);
  if (__atom_isnan_f(qr) && __atom_isnan_f(qi)) {
    if (br == 0.0F && bi == 0.0F && (!__atom_isnan_f(ar) || !__atom_isnan_f(ai))) {
      float sb = __atom_copysign_f(__atom_inf_f(), br);
      qr = sb * ar; qi = sb * ai;
    } else if ((__atom_isinf_f(ar) || __atom_isinf_f(ai)) && __atom_isfinite_f(br) && __atom_isfinite_f(bi)) {
      float ma = __atom_mono_f(ar), mb = __atom_mono_f(ai), infv = __atom_inf_f();
      qr = infv * (ma * br + mb * bi);
      qi = infv * (mb * br - ma * bi);
    } else if ((__atom_isinf_f(br) || __atom_isinf_f(bi)) && __atom_isfinite_f(ar) && __atom_isfinite_f(ai)) {
      float cb = __atom_mono_f(br), db2 = __atom_mono_f(bi);
      qr = 0.0F * (ar * cb + ai * db2);
      qi = 0.0F * (ai * cb - ar * db2);
    }
  }
  z[0] = qr; z[1] = qi;
}
void __atom_div_d(double *a, double *b, double *z) {
  double ar = a[0], ai = a[1], br = b[0], bi = b[1];
  double den, ratio, qr, qi;
  double rb = 0x1.fffffffffffffp1022;
  double rmin = 0x1p-1022;
  double rmin2 = 0x1p-52;
  double rmins = 0x1p52;
  double rmax2 = 0x1.fffffffffffffp970;
  if (__atom_abs_d(br) < __atom_abs_d(bi)) {
    if (__atom_abs_d(bi) >= rb) { ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2; }
    if (__atom_abs_d(bi) < rmin2) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }
    else if (((__atom_abs_d(ar) < rmin) && (__atom_abs_d(ai) < rmax2) && (__atom_abs_d(bi) < rmax2)) || ((__atom_abs_d(ai) < rmin) && (__atom_abs_d(ar) < rmax2) && (__atom_abs_d(bi) < rmax2))) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }
    ratio = br / bi;
    den = (br * ratio) + bi;
    if (__atom_abs_d(ratio) > rmin) {
      qr = ((ar * ratio) + ai) / den;
      qi = ((ai * ratio) - ar) / den;
    } else {
      qr = ((br * (ar / bi)) + ai) / den;
      qi = ((br * (ai / bi)) - ar) / den;
    }
  } else {
    if (__atom_abs_d(br) >= rb) { ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2; }
    if (__atom_abs_d(br) < rmin2) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }
    else if (((__atom_abs_d(ar) < rmin) && (__atom_abs_d(ai) < rmax2) && (__atom_abs_d(br) < rmax2)) || ((__atom_abs_d(ai) < rmin) && (__atom_abs_d(ar) < rmax2) && (__atom_abs_d(br) < rmax2))) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }
    ratio = bi / br;
    den = (bi * ratio) + br;
    if (__atom_abs_d(ratio) > rmin) {
      qr = ((ai * ratio) + ar) / den;
      qi = (ai - (ar * ratio)) / den;
    } else {
      qr = (ar + (bi * (ai / br))) / den;
      qi = (ai - (bi * (ar / br))) / den;
    }
  }
  if (__atom_isnan_d(qr) && __atom_isnan_d(qi)) {
    if (br == 0.0 && bi == 0.0 && (!__atom_isnan_d(ar) || !__atom_isnan_d(ai))) {
      double sb = __atom_copysign_d(__atom_inf_d(), br);
      qr = sb * ar; qi = sb * ai;
    } else if ((__atom_isinf_d(ar) || __atom_isinf_d(ai)) && __atom_isfinite_d(br) && __atom_isfinite_d(bi)) {
      double ma = __atom_mono_d(ar), mb = __atom_mono_d(ai), infv = __atom_inf_d();
      qr = infv * (ma * br + mb * bi);
      qi = infv * (mb * br - ma * bi);
    } else if ((__atom_isinf_d(br) || __atom_isinf_d(bi)) && __atom_isfinite_d(ar) && __atom_isfinite_d(ai)) {
      double cb = __atom_mono_d(br), db2 = __atom_mono_d(bi);
      qr = 0.0 * (ar * cb + ai * db2);
      qi = 0.0 * (ai * cb - ar * db2);
    }
  }
  z[0] = qr; z[1] = qi;
}
void __atom_div_l(long double *a, long double *b, long double *z) {
  long double ar = a[0], ai = a[1], br = b[0], bi = b[1];
  long double den, ratio, qr, qi;
  long double rb = 0x1.fffffffffffffffep16382L;
  long double rmin = 0x1p-16382L;
  long double rmin2 = 0x1p-63L;
  long double rmins = 0x1p63L;
  long double rmax2 = 0x1.fffffffffffffffep16319L;
  if (__atom_abs_l(br) < __atom_abs_l(bi)) {
    if (__atom_abs_l(bi) >= rb) { ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2; }
    if (__atom_abs_l(bi) < rmin2) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }
    else if (((__atom_abs_l(ar) < rmin) && (__atom_abs_l(ai) < rmax2) && (__atom_abs_l(bi) < rmax2)) || ((__atom_abs_l(ai) < rmin) && (__atom_abs_l(ar) < rmax2) && (__atom_abs_l(bi) < rmax2))) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }
    ratio = br / bi;
    den = (br * ratio) + bi;
    if (__atom_abs_l(ratio) > rmin) {
      qr = ((ar * ratio) + ai) / den;
      qi = ((ai * ratio) - ar) / den;
    } else {
      qr = ((br * (ar / bi)) + ai) / den;
      qi = ((br * (ai / bi)) - ar) / den;
    }
  } else {
    if (__atom_abs_l(br) >= rb) { ar = ar / 2; ai = ai / 2; br = br / 2; bi = bi / 2; }
    if (__atom_abs_l(br) < rmin2) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }
    else if (((__atom_abs_l(ar) < rmin) && (__atom_abs_l(ai) < rmax2) && (__atom_abs_l(br) < rmax2)) || ((__atom_abs_l(ai) < rmin) && (__atom_abs_l(ar) < rmax2) && (__atom_abs_l(br) < rmax2))) { ar = ar * rmins; ai = ai * rmins; br = br * rmins; bi = bi * rmins; }
    ratio = bi / br;
    den = (bi * ratio) + br;
    if (__atom_abs_l(ratio) > rmin) {
      qr = ((ai * ratio) + ar) / den;
      qi = (ai - (ar * ratio)) / den;
    } else {
      qr = (ar + (bi * (ai / br))) / den;
      qi = (ai - (bi * (ar / br))) / den;
    }
  }
  if (__atom_isnan_l(qr) && __atom_isnan_l(qi)) {
    if (br == 0.0L && bi == 0.0L && (!__atom_isnan_l(ar) || !__atom_isnan_l(ai))) {
      long double sb = __atom_copysign_l(__atom_inf_l(), br);
      qr = sb * ar; qi = sb * ai;
    } else if ((__atom_isinf_l(ar) || __atom_isinf_l(ai)) && __atom_isfinite_l(br) && __atom_isfinite_l(bi)) {
      long double ma = __atom_mono_l(ar), mb = __atom_mono_l(ai), infv = __atom_inf_l();
      qr = infv * (ma * br + mb * bi);
      qi = infv * (mb * br - ma * bi);
    } else if ((__atom_isinf_l(br) || __atom_isinf_l(bi)) && __atom_isfinite_l(ar) && __atom_isfinite_l(ai)) {
      long double cb = __atom_mono_l(br), db2 = __atom_mono_l(bi);
      qr = 0.0L * (ar * cb + ai * db2);
      qi = 0.0L * (ai * cb - ar * db2);
    }
  }
  z[0] = qr; z[1] = qi;
}
