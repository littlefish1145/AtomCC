#ifndef ATOMCC_TGMATH_TEXT_H
#define ATOMCC_TGMATH_TEXT_H

/* The generic controls use zero values of each argument's promoted type.
 * Integer arguments count as double before finding a common type. */
#define TG_REAL1(f) "@ " #f "(x) __ATOM_TG_REAL(__ATOM_TG_TYPE(x)," #f ")((x))\n"
#define TG_REAL2(f) "@ " #f "(x,y) __ATOM_TG_REAL(__ATOM_TG_TYPE(x)+__ATOM_TG_TYPE(y)," #f ")((x),(y))\n"
#define TG_FIRST(f) "@ " #f "(x,...) __ATOM_TG_REAL(__ATOM_TG_TYPE(x)," #f ")((x),__VA_ARGS__)\n"
#define TG_BOTH1(f,c) "@ " #f "(x) __ATOM_TG_BOTH(__ATOM_TG_TYPE(x)," #f "," #c ")((x))\n"
#define TG_COMPLEX(f) "@ " #f "(x) __ATOM_TG_BOTH(__ATOM_TG_TYPE(x)," #f "," #f ")((x))\n"

#define TGMATH_TEXT \
    "#ifndef __ATOM_TGMATH_H\n@__ATOM_TGMATH_H\n" \
    "#include <math.h>\n#include <complex.h>\n" \
    "@__ATOM_TG_TYPE(x) _Generic(+(x),float:0.0f,double:0.0,long double:0.0L," \
    "float _Complex:0.0fi,double _Complex:0.0i,long double _Complex:0.0Li," \
    "int:0.0,unsigned int:0.0,long:0.0,unsigned long:0.0," \
    "long long:0.0,unsigned long long:0.0)\n" \
    "@__ATOM_TG_REAL(t,r) _Generic((t),float:r ## f,double:(r),long double:r ## l)\n" \
    "@__ATOM_TG_BOTH(t,r,c) _Generic((t),float:r ## f,double:(r),long double:r ## l," \
    "float _Complex:c ## f,double _Complex:(c),long double _Complex:c ## l)\n" \
    TG_BOTH1(acos,cacos) TG_BOTH1(asin,casin) TG_BOTH1(atan,catan) \
    TG_BOTH1(cos,ccos) TG_BOTH1(sin,csin) TG_BOTH1(tan,ctan) \
    TG_BOTH1(acosh,cacosh) TG_BOTH1(asinh,casinh) TG_BOTH1(atanh,catanh) \
    TG_BOTH1(cosh,ccosh) TG_BOTH1(sinh,csinh) TG_BOTH1(tanh,ctanh) \
    TG_BOTH1(exp,cexp) TG_BOTH1(log,clog) TG_BOTH1(sqrt,csqrt) TG_BOTH1(fabs,cabs) \
    TG_COMPLEX(carg) TG_COMPLEX(cimag) TG_COMPLEX(creal) TG_COMPLEX(conj) TG_COMPLEX(cproj)

#define TGMATH_REAL_TEXT \
    TG_REAL1(cbrt) TG_REAL1(ceil) TG_REAL1(erf) TG_REAL1(erfc) TG_REAL1(exp2) \
    TG_REAL1(expm1) TG_REAL1(floor) TG_REAL1(ilogb) TG_REAL1(lgamma) \
    TG_REAL1(llrint) TG_REAL1(llround) TG_REAL1(log10) TG_REAL1(log1p) TG_REAL1(log2) \
    TG_REAL1(logb) TG_REAL1(lrint) TG_REAL1(lround) TG_REAL1(nearbyint) TG_REAL1(rint) \
    TG_REAL1(round) TG_REAL1(tgamma) TG_REAL1(trunc) \
    TG_REAL2(atan2) TG_REAL2(copysign) TG_REAL2(fdim) TG_REAL2(fmax) TG_REAL2(fmin) \
    TG_REAL2(fmod) TG_REAL2(hypot) TG_REAL2(nextafter) TG_REAL2(remainder) \
    TG_FIRST(frexp) TG_FIRST(ldexp) TG_FIRST(nexttoward) TG_FIRST(scalbn) TG_FIRST(scalbln) \
    "@pow(x,y) __ATOM_TG_BOTH(__ATOM_TG_TYPE(x)+__ATOM_TG_TYPE(y),pow,cpow)((x),(y))\n" \
    "@fma(x,y,z) __ATOM_TG_REAL(__ATOM_TG_TYPE(x)+__ATOM_TG_TYPE(y)+__ATOM_TG_TYPE(z),fma)((x),(y),(z))\n" \
    "@remquo(x,y,p) __ATOM_TG_REAL(__ATOM_TG_TYPE(x)+__ATOM_TG_TYPE(y),remquo)((x),(y),(p))\n" \
    "#endif\n"

#endif
