#ifndef ATOMCC_ATOM_H
#define ATOMCC_ATOM_H

#define ID 256
#define NUM 257
#define STR 258
#define EQ 259
#define NE 260
#define LE 261
#define GE 262
#define SHL 263
#define SHR 264
#define AND 265
#define OR 266
#define INC 267
#define DEC 268
#define DOTS 269
#define ARROW 270
#define COMPOUND 512
#define TY_CHAR 1
#define TY_INT 2
#define TY_LONG 3
#define TY_VOID 4
#define TY_BOOL 5
#define TY_NULL 6
#define TY_UCHAR 7
#define TY_SHORT 8
#define TY_USHORT 9
#define TY_UINT 10
#define TY_ULONG 11
#define TY_LLONG 12
#define TY_ULLONG 13
#define TY_VA 14
#define TY_BIT 16
#define TY_FLOAT 146
#define TY_DOUBLE 147
#define TY_EXT 148
#define TY_CFLOAT 149
#define TY_CDOUBLE 150
#define TY_CEXT 151
#define TY_DEC32 152
#define TY_DEC64 153
#define TY_DEC128 154
#define TY_ENUM 155
#define TY_AGGREGATE 2048
#define TY_FUNCTION 4096
#define TY_ARRAY 8192
#define TY_QUAL 16384
#define TY_POINTER 32768
#define MAX_ARGS 127

struct BinaryIR {
    int op, lhs, rhs, flags;
    long left_end, left_start, left_value, right_value;
};

enum GlobalKind : unsigned char {
    GLOBAL_OBJECT = 1, GLOBAL_FUNCTION, GLOBAL_ARRAY, GLOBAL_TYPEDEF, GLOBAL_ENUMERATOR
};

#endif
