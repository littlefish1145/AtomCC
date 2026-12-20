#include "decimal_helpers.h"

/* In DEC_HELPER_COUNT order. The shared prefix is matched separately. */
char *dec_helper_suffix(long id) {
    static char names[DEC_HELPER_COUNT][9] = {
        "add32", "sub32", "mul32", "div32", "eq32", "ne32", "lt32",
        "gt32", "le32", "ge32", "truth32", "inc32", "dec32", "add64",
        "sub64", "mul64", "div64", "eq64", "ne64", "lt64", "gt64",
        "le64", "ge64", "truth64", "inc64", "dec64", "add128", "sub128",
        "mul128", "div128", "eq128", "ne128", "lt128", "gt128", "le128",
        "ge128", "truth128", "inc128", "dec128", "c32_64", "c32_128", "c64_32",
        "c64_128", "c128_32", "c128_64", "i2d32", "u2d32", "i2d64", "u2d64",
        "i2d128", "u2d128", "f2d32", "d2d32", "l2d32", "f2d64", "d2d64",
        "l2d64", "f2d128", "d2d128", "l2d128", "32tof", "32tod", "32told",
        "32toi", "32tou", "64tof", "64tod", "64told", "64toi", "64tou",
        "128tof", "128tod", "128told", "128toi", "128tou",
    };
    return names[id];
}
