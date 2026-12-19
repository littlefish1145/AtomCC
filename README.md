# AtomCC

**Full C. Minimal Compiler.** 是 AtomCC 的长期目标。当前版本是从零实现的 Linux x86-64 原生 C 子集编译器，已能自举。AtomCC 直接编码机器指令，并生成 ELF 可执行文件或可重定位目标文件。

## 构建与运行

需要 Linux x86-64、Make 和支持 `-std=c2x` 的宿主 C 编译器。已用 GCC 14.2 验证。

```sh
make
make bootstrap
make test
make sanitize
make size
make dist       # 需要 GNU tar 和 xz
```

`build/atomcc` 是宿主编译器构建的种子。它生成 `build/stage2`，后者再生成 `build/stage3`。`make bootstrap` 用 `cmp` 校验 Stage 2 和 Stage 3 完全一致。自举阶段直接读取 `src/` 中的源码，无需宿主编译器、外部汇编器、外部链接器或系统 libc。

```sh
printf 'int main(void) { return 42; }\n' > build/answer.c
build/stage3 -Oz build/answer.c -o build/answer
build/answer
echo "$?"        # 42

build/stage3 --tokens build/answer.c
build/stage3 --emit-ir program.c
```

默认输出 `a.out`。可传入多个 C 文件；每个输入文件作为独立翻译单元解析，外部链接对象和函数跨文件合并，`static` 对象／函数、`typedef`、标签和枚举常量按文件隔离。后续文件可以定义先前声明的外部函数或对象。

```sh
# 在 stdout 输出宏展开后的 C 语句
build/stage3 -E program.c

# 原生生成可重定位目标文件，与 GCC 编译的源码合并
build/stage3 -c module.c -o module.o
cc driver.c module.o -o program

# 对源码中已声明的外部函数生成 glibc 动态导入
build/stage3 -lc program.c -o program
```

## 当前支持范围

- 有符号和无符号的 `char`、`short`、`int`、`long` 与 `long long`，以及 `void`、`bool`、`_Bool`、指针和固定大小的多维数组。已验证整数提升、混合有符号性转换、无符号比较与运算、`U`／`L`／`LL` 字面量后缀。支持在文件作用域、块作用域及 `for` 初始化中用逗号分隔多个声明符，分别解析指针、数组和初值。支持简单 `typedef`、块作用域、`sizeof`、复合赋值和逗号表达式。控制流支持循环、嵌套 `switch`、`case`、`default`、函数作用域标签和 `goto`。支持 C23 中声明前或块末尾的标签，以及直接位于同一 `switch` 的 `case` 或 `default` 前的 `[[fallthrough]];`。
- 支持有符号 `_BitInt(2..64)`、无符号 `unsigned _BitInt(1..64)` 及 `wb`、`uwb` 等字面量后缀。存储按 1、2、4、8 字节分档，`__BITINT_MAXWIDTH__` 为 64。暂不支持更宽整数。可用支持 C23 位精确整数的 GCC 运行 `python3 tests/bitint.py build/stage3`，对照两种优化模式下的运算结果。
- 支持在普通局部变量、全局对象和成员声明开头使用 `alignas` 或 `_Alignas`，接受类型名和整数常量表达式，最大对齐为 16 字节。尚不支持与 `auto` 推导组合。原生 ELF 和可重定位目标文件均保留数据对齐。
- 支持命名结构体和联合体、前置声明、自引用指针、嵌套成员、成员数组、`.`／`->`、聚合赋值及函数间的聚合指针。支持显式花括号列表、成员与数组下标指定、块作用域复合字面量。已用 GCC 对照聚合布局，并验证跨目标文件的结构体指针调用。支持由整数和指针组成的聚合体按值传参和返回，已验证 GCC 双向调用。支持末尾柔性数组成员，禁止对其直接初始化或取 `sizeof`。支持匿名结构体和联合体成员的嵌套访问、指定初始化及重名检查。支持嵌套数组和聚合体初始化时省略内层花括号，按最深指定子对象的后继位置继续填充。
- 支持 x86-64 SysV 整数位域布局、无名及零宽位域、带符号读取、截断写入、复合赋值、自增自减和指定初始化。回归测试包含与 GCC 双向传递位域结构体，以及 80 组混合位宽的布局对照。
- 支持用普通字符串初始化局部、全局及成员字符数组，支持相邻字面量拼接、八进制及十六进制字节转义。局部和全局字符数组可从字符串推导长度。支持从初始化列表的最高下标推导数组外层长度，包括稀疏指定项、多维数组、结构体数组、函数指针数组和块作用域数组复合字面量。
- 支持普通枚举和 C23 固定底层类型枚举，包括命名和匿名枚举、固定底层类型的前置声明、作用域遮蔽、显式及递增枚举常量。枚举可用于数组长度、`switch`、指针和标量调用。可用 `alignof`／`_Alignof` 查询当前支持的完整对象类型。
- 已实现受支持类型上的 `typeof` 和 `typeof_unqual`，部分整数常量表达式中的 `static_assert` 和 `_Static_assert`，以及 C23 的二进制字面量、数字分隔符、`true` 和 `false`。支持标量（整数、浮点、复数、十进制）以及数组、结构体和联合体的 `constexpr` 静态与块作用域初始化，数组／聚合体对象保持只读存储而不作为整数常量表达式折叠；同时支持块作用域的 `auto` 推导、`nullptr` 和固定大小数组或标量的空初始化器 `{}`。
- 支持 `_Decimal32`、`_Decimal64` 和 `_Decimal128` 十进制浮点，采用 IEEE 754-2008 BID 编码（`__DECIMAL_BID_FORMAT__` 为 1）。支持十进制 `df`／`dd`／`dl` 后缀及大写形式、精确字面量舍入、`constexpr`、静态初始化、四则运算、比较、一元负号、逻辑真值与条件运算符、`++`／`--`、十进制类型之间及与整数、布尔、二进制浮点的转换。整数与十进制混合运算按通常算术转换处理。乘除和加减使用共享十进制算术引擎进行舍入，处理零、无穷大、NaN、溢出、下溢和次正规数；原生运行时辅助函数在首次需要时由 AtomCC 自身编译，常量折叠复用同一引擎。SysV ABI 中三种十进制类型各占用一个 XMM 寄存器，变参 `va_arg` 和 `_Decimal128` 的 16 字节栈对齐已支持，并与 GCC 双向目标文件互操作。可用 `python3 tests/decimal.py build/stage3` 检查字面量编码和算术差分。十进制运行时算术和宽度转换遵循由 `<fenv.h>` 设置的硬件舍入方向（最近偶数、向下、向上、向零），包括定向舍入下的溢出与下溢结果；编译期常量折叠使用默认的最近偶数舍入。十进制与二进制浮点混合运算按标准约束拒绝（显式转换可用）。
- 支持 C23 原子操作与线程局部存储。`_Atomic` 可用作类型限定符或 `_Atomic(type)` 类型说明符；内置 `<stdatomic.h>` 提供锁自由宏、`memory_order`、`atomic_flag`、全部标准原子整数和指针类型别名（含 least／fast 别名）、`atomic_init`、载入、存储、交换、强弱比较交换、取加／取减、位运算和栅栏宏。x86-64 实现使用 `lock` 前缀、`xchg`、`lock cmpxchg` 和 `mfence`，支持 1／2／4／8 字节整数、布尔、对象指针以及 `float`／`double` 的载入、存储、交换和比较交换，比较交换失败时写回期望值；整数与指针支持取加和取减，整数支持位运算。内存序参数映射为顺序一致语义。`_Thread_local` 与 `thread_local` 文件作用域变量使用 local-exec 访问：静态可执行文件把 TLS 模板追加到 RW 段并增加 `PT_TLS`，入口通过 `arch_prctl(ARCH_SET_FS)` 建立带自指针的最小 TCB；`-lc` 动态程序由 glibc 加载器管理，已验证 pthread 每个线程获得独立副本。`-c` 目标文件输出 `.tdata`／`.tbss` 节、`STT_TLS` 符号和 `R_X86_64_TPOFF32` 重定位，带函数指针初值的 TLS 对象输出 `.rela.tdata`，并已验证与 GCC 的 PIE 和非 PIE 链接互操作。块作用域 `static`／`extern` 形式的 `_Thread_local` 已在存储类阶段支持；当前尚不支持超过 8 字节以及聚合体／复数／十进制类型的原子操作。
- 支持 UTF-8 源文件和 Unicode 字面量。标识符可包含原始 UTF-8 字符以及 `\uXXXX`、`\UXXXXXXXX`、`\u{...}`、`\U{...}` 通用字符名，并将 UCN 拼写与对应 UTF-8 拼写视为同一标识符，覆盖普通对象、函数、宏名、宏参数、结构体成员、标签和目标文件符号；目标文件符号名统一输出为 UTF-8。支持普通、`u8`、`u`、`U`、`L` 字符与字符串字面量、相邻字符串拼接、UTF-8 编码、UTF-16 代理对、UTF-32 与 Linux 32 位 `wchar_t` 编码、普通多字符常量、宽字符数组初始化，以及简单转义、八进制／十六进制转义和 C23 限定转义 `\x{...}`、`\o{...}`、`\u{...}`、`\U{...}`。预定义 `__STDC_UTF_8__`、`__STDC_UTF_16__`、`__STDC_UTF_32__` 和 `__STDC_ISO_10646__`。当前尚未实现 `\N{名称}` 命名通用字符转义，标识符按码点序列比较，未做 NFC 规范化。
- 支持静态地址常量和文件作用域复合字面量。文件作用域指针初值可引用静态对象、数组元素、结构体成员、字符串字面量、函数、空指针、整数常量指针转换以及这些地址加减整数常量；支持显式指针转换、聚合体和数组中嵌套地址常量，并检查限定符丢弃和不兼容指针转换。文件作用域复合字面量分配静态数据存储并在初始化器中执行常量初始化，可用于 `sizeof` 和指针初值。自动推断长度的全局数组在初始化期间会移动嵌套字面量并同步更新重定位记录，以保持数组成员连续。可重定位目标文件对对象地址、节内偏移和函数地址发出 `R_X86_64_64` 重定位；静态、动态和 `-lc` 可执行文件分别解析实际地址。整数常量转换、浮点到整数常量转换（如 `(int)3.9`、`(unsigned char)300`）以及包含复合字面量的 `sizeof` 现在可在静态初始化和 `static_assert` 中折叠。
- 支持存储类与链接语义。文件作用域声明支持 `static`、`extern`、`register`、`inline`、`_Noreturn` 及与类型限定符、对齐说明符的常见顺序组合；`static` 对象和函数具有内部链接，`-c` 目标文件将其输出为局部 `STT_OBJECT`／`STT_FUNC`／`STT_TLS` 符号，与外部同名全局符号互不冲突。支持暂定定义、重复兼容声明、`extern` 后定义及定义后声明，地址引用在最终链接阶段解析；块作用域支持 `extern` 对象和函数声明及原型、`register` 局部与形参（禁止对 `register` 对象取地址）、`static` 局部变量（使用唯一内部全局存储，支持数组推断、字符串和地址常量、聚合体及静态 `constexpr`），以及 `static`／`extern` 形式的 `_Thread_local`。`static constexpr` 全局对象具有可寻址静态存储。`-lc` 动态程序可将未定义的 `extern` 数据对象解析为 glibc 动态数据导入（例如 `optind`）。同一编译器调用的多个输入文件现在按独立翻译单元隔离内部名称，并以合并后的单个 `-c` 目标文件或可执行文件输出；跨翻译单元重复定义的同名结构体／联合体按标签名和成员布局判断兼容性，外部引用目前仍采用宽松的跨文件符号查找。`inline` 区分内联定义与外部定义：仅用 `inline` 定义的函数可在多个翻译单元重复出现，`-c` 目标文件将其输出为局部函数符号；带 `extern inline` 或同翻译单元非 `inline` 声明的定义作为外部定义并覆盖内联定义。当前不执行实际内联展开，缺少外部定义的内联定义仍按可用局部实现接受，未进行严格链接诊断。
- 补齐 C23 标准库头文件与运行库协作接口。编译器内置 `<stddef.h>`、`<stdarg.h>`、`<stdalign.h>`、`<stdbool.h>`、`<stdnoreturn.h>`、`<limits.h>`、`<float.h>`、`<stdint.h>`、`<stdbit.h>`、`<stdckdint.h>`、`<stdatomic.h>`、`<complex.h>`、`<uchar.h>`、`<wchar.h>`、`<wctype.h>` 和 `<iso646.h>`；其中 `<stdbit.h>` 提供端序宏和覆盖标准无符号整数与 `_BitInt` 位宽的通用位运算宏，`<stdckdint.h>` 的 `ckd_add`、`ckd_sub`、`ckd_mul` 通过按需编译的 128 位有符号中间值实现精确溢出检测并支持位精确整数；`<setjmp.h>` 的 `setjmp`／`longjmp` 由编译器生成保存和恢复 callee-saved 寄存器、栈指针与跳转地址的内联代码，无需 libc 即可在独立程序中使用（`sigsetjmp` 不保存信号掩码）。提供并声明链接 glibc 的 `<stdio.h>`、`<stdlib.h>`、`<string.h>`、`<math.h>`、`<ctype.h>`、`<errno.h>`、`<assert.h>`、`<inttypes.h>`、`<locale.h>`、`<signal.h>`、`<time.h>` 和 `<threads.h>`，以及依赖 libc／libm 的 `<fenv.h>` 和 `<tgmath.h>`；`-lc` 现在同时声明 `libm.so.6` 依赖，并支持动态导入 glibc 数据对象（如 `stdin`／`stdout`／`optind`）。`<stddef.h>` 提供 C23 `unreachable()`（生成 `ud2`）；`<math.h>` 包含 C23 新增的 `fmaximum`／`fminimum` 系列、`sinpi`／`cospi`／`tanpi` 及反函数、`atan2pi`、`roundeven`、`nextup`／`nextdown` 和 `issubnormal`；`<string.h>` 声明 `memccpy`、`strdup` 和 `strndup`；预定义 `__STDC_IEC_60559_COMPLEX__`。`__func__` 在函数内生成静态函数名字符串；`locale.h` 的 `struct lconv`、`time.h` 的 `struct tm`／`timespec`、`threads.h` 的线程与同步对象大小对齐 glibc x86-64 ABI。可用 `tests/check.sh` 中的独立程序和 `-lc` 用例检查头文件、数学／复变函数、FENV、线程、宽字符、检查算术和位运算。当前浮点舍入模式可通过 `<fenv.h>` 在运行时设置并作用于硬件浮点运算和十进制运行时算术，但编译期常量折叠仍按默认舍入模式求值；区域化扩展接口和可选边界检查函数未全部声明。
- 支持双引号路径及展开为双引号路径的宏，可用于 `#include`、`#embed`、`__has_include` 和 `__has_embed`。嵌入支持 `limit`、`prefix`、`suffix`、`if_empty` 和三个标准状态宏。二进制资源按原始字节展开为十进制整数列表，受 1 MiB 共享源码缓冲区限制。支持尖括号路径。双引号路径先搜索当前源文件所在目录，两种写法均按命令行顺序搜索 `-I目录` 或 `-I 目录` 指定的目录。未实现厂商扩展参数。
- 所有内置头文件优先使用用户提供的头文件，不会自动搜索宿主系统头文件。内置头文件文本和按需编译的复数／检查算术运行时 C 源码压缩存储，在首次使用时解压；主要文本源位于 `src/headers.txt` 和 `src/runtime_sources.txt`，修改后运行 `python3 tools/pack_headers.py` 重新生成 `src/header_text.h`（正常构建不需要 Python）。`<uchar.h>` 提供 `char8_t`／`char16_t`／`char32_t`、`mbstate_t` 和转换函数声明；`<wchar.h>` 与 `<wctype.h>` 提供 Linux x86-64 兼容的 `wchar_t`／`wint_t`／`wctype_t`／`wctrans_t`、限制宏和常用宽字符、宽字符串、区域映射函数声明；`<iso646.h>` 提供替代运算符宏。`<float.h>` 包含 `DEC32_*`／`DEC64_*`／`DEC128_*` 十进制宏；`<complex.h>` 提供 `complex`、`I`、`CMPLX`／`CMPLXF`／`CMPLXL`、`creal`／`cimag`／`conj` 系列及复变函数声明，`-lc` 模式可动态链接 libm。`offsetof` 支持嵌套成员、匿名成员和常量数组下标。
- `__has_c_attribute` 可探测 `fallthrough`、`maybe_unused`、`deprecated`、`nodiscard` 和 `noreturn`。支持属性列表和带命名空间的未知属性跳过。基础警告覆盖弃用的全局标识符、直接调用语句丢弃返回值和不返回函数中的显式返回。尚未覆盖所有属性位置、诊断及控制流分析。
- 支持相对路径的双引号 `#include`、对象宏、定参与变参函数宏、`#undef` 和条件分支。`#if` / `#elif` 支持宏展开、`defined`、整数算术、移位、比较、位运算、短路逻辑和条件运算符，按 64 位有符号或无符号整数求值。支持 `#warning`。还支持 `#ifdef`、`#ifndef`、`#elifdef`、`#elifndef`、`#else` 和 `#endif`。支持参数预展开、字符串化、记号拼接和 `__VA_OPT__`。支持 LF 和 CRLF 反斜杠续行，保留原始物理行号。续行后、识别指令前将注释处理为空白。重复定义宏时检查参数名、替换记号和记号间空白位置。条件表达式仅允许在未求值的子表达式中使用逗号运算符。支持 `__VA_OPT__` 与字符串化、双侧记号拼接组合，保留间接字符串化时的空白信息。重扫描支持跨替换列表边界的调用和预展开时被抑制的自引用。每个宏最多 127 个具名参数，每个输入文件共用 16,384 个参数槽。
- 支持宏展开后的 `#line` 和动态 `__FILE__`、`__LINE__`。映射文件名不改变相对路径搜索。每次编译以同一 UTC 时间生成 `__DATE__` 和 `__TIME__`。预定义 `__STDC_VERSION__` 为 `202311L`，`__STDC_HOSTED__` 为 `0`，表示目标是独立环境的 C23，标准覆盖仍不完整。当前忽略 `#pragma` 和语法有效的 `_Pragma`；运行时浮点环境控制由 `<fenv.h>` 和硬件舍入模式提供。
- 支持 `const`、`volatile`、`restrict` 和数组形参的括号内限定符及固定 `static` 下界。检查只读对象修改、指针丢弃限定符和多级指针的不安全转换。参数顶层限定符仅保留在函数体内。
- 检查赋值、函数实参和返回值中的隐式指针转换。支持对象指针与 `void *` 互转、条件表达式中的指针类型合并，以及整数零常量表达式向指针的转换。
- 支持 C23 函数定义中省略参数名，支持 `int (*ops[2])(int)` 函数指针数组和 `int (*ops[])(int)` 参数。支持 `int (*callback)(int)`、函数类型 `typedef`、函数参数到指针的调整、回调参数、间接调用和兼容的函数指针转换。支持以函数名或函数地址初始化静态函数指针，包括数组和聚合体成员。已验证 ELF 的 GOT 与数据重定位，以及 GCC PIE 和原生 glibc 动态导入。支持递归嵌套声明符，例如返回函数指针的函数 `int (*choose(int))(int)` 和返回数组指针的函数 `int (*rows(void))[3]`。支持固定长度数组的 `typedef`、`typeof`、按行指针运算、嵌套花括号和多级下标指定初始化。一般的不完整数组类型仍待实现。
- 支持块作用域多维变长数组（如 `int a[n][m]`）、VLA 的 `typedef` 和 `typeof`、运行时 `sizeof` 和空初始化器。数组长度在声明时求值，退出作用域时恢复栈指针，禁止跳入 VLA 作用域。支持动态行步长、变长数组指针的转换和运算、原型中的 `[*]` 和函数入口处的形参边界求值。已验证与 GCC 双向调用。
- `-c` 生成包含符号表和 x86-64 重定位的 ELF64 `ET_REL`。已验证 GCC 与 AtomCC 双向调用，以及由系统链接器解析的函数、全局变量和字符串引用。
- `float` 和 `double` 支持十进制与十六进制字面量（有效数部分最多 1024 位数字）、基本算术、比较、标量转换及部分常量折叠。SysV 调用支持 XMM 参数和返回、溢出到栈的参数以及变参默认提升。可用 `python3 tests/float.py build/stage3` 对照宿主编译器检查字面量舍入。
- Linux x86-64 的 `long double` 采用 x87 80 位扩展格式，尾数精度 64 位，对象大小和对齐均为 16 字节。支持十进制、十六进制 `L` / `l` 字面量、静态初始化、`constexpr`、算术、比较和标量转换。常量求值使用同一扩展格式，每次编译最多保存 16,383 个扩展精度常量和中间结果。SysV 调用按 16 字节对齐在栈上传参，通过 ST(0) 返回，支持变参和仅含单个 `long double` 的结构体。已验证 GCC 双向调用。当前按默认舍入环境工作，尚未覆盖浮点环境控制和一般混合浮点聚合体的 ABI 分类。
- 支持 `float _Complex`、`double _Complex` 和 `long double _Complex`，包括十进制与十六进制虚数字面量（`i`／`j` 后缀）、声明、指针、数组、结构体成员、`sizeof`、`alignof`、`_Generic`、`constexpr`、静态初始化、实数与复数之间以及三种复数类型之间的转换、四则运算、复合赋值、自增自减、条件表达式、逻辑与真值转换、`==`／`!=`、一元共轭 `~` 和 `__builtin_complex`。复数乘法和除法按 IEEE/Annex G 规则处理无穷大、NaN、带符号零以及溢出和下溢时的缩放，常量折叠与运行时结果一致。SysV ABI 支持 `float`／`double` 复数通过一个或两个 XMM 寄存器传参和返回，`long double` 复数在栈上传参并通过 ST(0)/ST(1) 返回；变参 `va_arg` 支持三种复数类型。运行时辅助函数在首次需要时由 AtomCC 自身从内置 C 源码生成，不依赖宿主编译器。可用 `python3 tests/complex.py build/stage3` 对照宿主编译器检查运算结果。尚不支持含复数的聚合体 SSE 分类。
- `-lc` 直接生成 Linux x86-64 glibc 的 ELF 解释器、动态表与函数重定位，适用于已声明且使用当前支持类型的函数。原生链接尚未加载外部目标文件、任意共享库或静态库。常规输出和自举版无需动态加载器。当前 AMD64 System V ABI 支持至多 16 个参数，涵盖整数、指针、标量浮点、复数及仅含整数和指针的聚合体。支持寄存器和栈传参、寄存器及隐藏指针返回，并可调用接收这些类型的外部变参函数。内置 `<stdarg.h>` 支持 `va_list`、`va_start`（可省略最后一个具名参数）、`va_copy`、`va_arg` 和 `va_end`。可读取整数、指针、`double`、`long double`、三种复数类型和整数类聚合体变参，支持仅含 `...` 的参数列表。已验证与 GCC 双向调用和向 glibc `vprintf` 转交参数。尚未实现含浮点成员的聚合体 SSE 分类 和完整的数组类型 `va_list` 语义。
- 支持 `_Generic` 的类型匹配、默认分支、嵌套选择和左值结果。控制表达式与未选分支不执行。每次选择最多列出 128 个类型，匹配范围受现有类型系统限制。
- 二元表达式先生成带操作数类型和常量标记的 `struct BinaryIR` 流式记录，再做整数常量折叠、恒等式化简和 x86-64 降低。`--emit-ir` 将操作符、类型编号及去向打印到标准输出。去向 `constant` 表示已折叠，`left` 表示保留左操作数，`imm8` 表示使用 8 位立即数完成比较、加减或位运算，`x64` 表示正常降低。类型编号见 `src/atom.h`。诊断保留文件名和行号，`--tokens` 可以查看词法输出。
- `-Oz`（默认）还启用短指令、字符串字面量合并、跳转优化和静态 ELF 紧凑布局。ELF 仍使用独立的 RX 和 RW 映射。`-O0` 关闭可选优化，静态断言和 `constexpr` 仍在编译期求值。

完整 C23 仍待实现，包括系统头文件、限定符的完整边界语义和更完整的声明语义。现有 IR 覆盖二元表达式，控制流目前通过后端布局记录处理，全函数 IR 和跨基本块数据流优化待实现。

## 文件体积

同一台 Linux x86-64 机器，GCC 14.2 构建。体积为可执行文件的磁盘字节数。

| 构建 | 字节 |
| --- | ---: |
| AtomCC 宿主种子，`-Oz -flto`，去符号 | 185,776 |
| AtomCC Stage 2 和 Stage 3，`-Oz` | 306,731 |
| AtomCC Stage 2，`-O0` | 557,233 |
| AtomCC Stage 3，`tar.xz` 发布包 | 85,600 |
| TinyCC 0.9.27，`-Oz`，去符号 | 183,144 |

TinyCC 对照来自 `release_0_9_27`（`d348a9a51d32cece842b7885d27a411436d7887b`），使用 `./configure --extra-cflags=-Oz`、`make tcc` 和 `strip tcc`。可用 `make size TCC=/path/to/tcc` 复测文件大小。AtomCC 的语言和链接能力目前远小于 TinyCC，因此这组数据只比较二进制体积。加入复数、十进制浮点、原子／TLS、Unicode、静态地址常量、存储类／链接、标准库头文件和多翻译单元支持后，当前宿主种子和 Stage 2 均略大于 TinyCC。体积优化包括非动态模式对象地址改用 5 字节立即数加载、十进制运行时文本、内置头文件文本和按需运行时 C 源码的 LZSS 压缩。

原始 Stage 3 比同源码的 `-O0` 产物小约 45%。`make dist` 使用 XZ 的 x86 BCJ 与 LZMA2 过滤器生成约 83.6 KiB 的发布包。解压后获得原始 ELF，可直接执行。

```sh
tar -xJf build/atomcc-linux-x86_64.tar.xz
./atomcc --help
```

## 路线图进度

| 计划 | 当前状态 |
| --- | --- |
| 基础设施、最小编译器 | 词法输出、诊断、整数控制流、递归和原生 ELF 已验证 |
| 基础类型、预处理器 | 已支持标量、指针、数组、简单类型别名、双引号包含及部分宏和条件预处理 |
| ABI、链接与 C23 覆盖 | 已实现 ELF64 目标文件、原生 glibc／libm 函数与数据链接、原子操作、线程局部存储、Unicode、静态地址常量、存储类和内部／外部链接，以及 C23 标准库头文件与运行库协作接口，验证 GCC 标量、复数、十进制浮点、TLS、Unicode 符号、局部符号及地址重定位互操作 |
| IR、优化器 | 已实现流式二元表达式 IR、常量折叠、恒等式化简和后端分支松弛 |
| 自举 | Stage 2、Stage 3 和在 `PATH` 无可用工具时生成的 Stage 4 逐字节一致 |
| 真实项目验证 | 已有 GCC 对照、回归测试和宿主编译器 ASan / UBSan 检查，真实项目测试待实现 |
| 体积 | 已记录不同构建选项和 TinyCC 对照；压缩内置头文件与运行时文本并优化地址常量加载 |
