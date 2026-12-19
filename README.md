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

默认输出 `a.out`。可传入多个 C 文件，后续文件可以定义先前声明的函数。多个文件共享编译期符号表，调用前必须可见函数原型或定义。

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
- 已实现受支持类型上的 `typeof` 和 `typeof_unqual`，部分整数常量表达式中的 `static_assert` 和 `_Static_assert`，以及 C23 的二进制字面量、数字分隔符、`true` 和 `false`。支持整数标量 `constexpr`、块作用域的 `auto` 推导、`nullptr` 和固定大小数组或标量的空初始化器 `{}`。
- 支持双引号路径及展开为双引号路径的宏，可用于 `#include`、`#embed`、`__has_include` 和 `__has_embed`。嵌入支持 `limit`、`prefix`、`suffix`、`if_empty` 和三个标准状态宏。二进制资源按原始字节展开为十进制整数列表，受 1 MiB 共享源码缓冲区限制。支持尖括号路径。双引号路径先搜索当前源文件所在目录，两种写法均按命令行顺序搜索 `-I目录` 或 `-I 目录` 指定的目录。未实现厂商扩展参数。
- 内置 `<stddef.h>`、`<stdint.h>`、`<limits.h>`、`<stdbool.h>` 和 `<stdarg.h>` 的常用定义，优先使用用户提供的头文件。`offsetof` 支持嵌套成员、匿名成员和常量数组下标。不会自动搜索宿主系统头文件。
- `__has_c_attribute` 可探测 `fallthrough`、`maybe_unused`、`deprecated`、`nodiscard` 和 `noreturn`。支持属性列表和带命名空间的未知属性跳过。基础警告覆盖弃用的全局标识符、直接调用语句丢弃返回值和不返回函数中的显式返回。尚未覆盖所有属性位置、诊断及控制流分析。
- 支持相对路径的双引号 `#include`、对象宏、定参与变参函数宏、`#undef` 和条件分支。`#if` / `#elif` 支持宏展开、`defined`、整数算术、移位、比较、位运算、短路逻辑和条件运算符，按 64 位有符号或无符号整数求值。支持 `#warning`。还支持 `#ifdef`、`#ifndef`、`#elifdef`、`#elifndef`、`#else` 和 `#endif`。支持参数预展开、字符串化、记号拼接和 `__VA_OPT__`。支持 LF 和 CRLF 反斜杠续行，诊断行号按拼接后的逻辑行计算。完整重扫描及 `__VA_OPT__` 与拼接组合仍待完善。
- 支持 `const`、`volatile`、`restrict` 和数组形参的括号内限定符及固定 `static` 下界。检查只读对象修改、指针丢弃限定符和多级指针的不安全转换。参数顶层限定符仅保留在函数体内。
- 检查赋值、函数实参和返回值中的隐式指针转换。支持对象指针与 `void *` 互转、条件表达式中的指针类型合并，以及整数零常量表达式向指针的转换。
- 支持 C23 函数定义中省略参数名，支持 `int (*ops[2])(int)` 函数指针数组和 `int (*ops[])(int)` 参数。支持 `int (*callback)(int)`、函数类型 `typedef`、函数参数到指针的调整、回调参数、间接调用和兼容的函数指针转换。支持以函数名或函数地址初始化静态函数指针，包括数组和聚合体成员。已验证 ELF 的 GOT 与数据重定位，以及 GCC PIE 和原生 glibc 动态导入。支持递归嵌套声明符，例如返回函数指针的函数 `int (*choose(int))(int)` 和返回数组指针的函数 `int (*rows(void))[3]`。支持固定长度数组的 `typedef`、`typeof`、按行指针运算、嵌套花括号和多级下标指定初始化。一般的不完整数组类型仍待实现。
- 支持块作用域多维变长数组（如 `int a[n][m]`）、VLA 的 `typedef` 和 `typeof`、运行时 `sizeof` 和空初始化器。数组长度在声明时求值，退出作用域时恢复栈指针，禁止跳入 VLA 作用域。支持动态行步长、变长数组指针的转换和运算、原型中的 `[*]` 和函数入口处的形参边界求值。已验证与 GCC 双向调用。
- `-c` 生成包含符号表和 x86-64 重定位的 ELF64 `ET_REL`。已验证 GCC 与 AtomCC 双向调用，以及由系统链接器解析的函数、全局变量和字符串引用。
- `float` 和 `double` 支持十进制与十六进制字面量（有效数部分最多 1024 位数字）、基本算术、比较、标量转换及部分常量折叠。SysV 调用支持 XMM 参数和返回、溢出到栈的参数以及变参默认提升。可用 `python3 tests/float.py build/stage3` 对照宿主编译器检查字面量舍入。
- `-lc` 直接生成 Linux x86-64 glibc 的 ELF 解释器、动态表与函数重定位，适用于已声明且使用当前支持类型的函数。原生链接尚未加载外部目标文件、任意共享库或静态库。常规输出和自举版无需动态加载器。当前 AMD64 System V ABI 支持至多 16 个参数，涵盖整数、指针、标量浮点及仅含整数和指针的聚合体。支持寄存器和栈传参、寄存器及隐藏指针返回，并可调用接收这些类型的外部变参函数。内置 `<stdarg.h>` 支持 `va_list`、`va_start`（可省略最后一个具名参数）、`va_copy`、`va_arg` 和 `va_end`。可读取整数、指针、`double` 和整数类聚合体变参，支持仅含 `...` 的参数列表。已验证与 GCC 双向调用和向 glibc `vprintf` 转交参数。尚未实现含浮点成员的聚合体 SSE 分类 和完整的数组类型 `va_list` 语义。
- 支持 `_Generic` 的类型匹配、默认分支、嵌套选择和左值结果。控制表达式与未选分支不执行。每次选择最多列出 128 个类型，匹配范围受现有类型系统限制。
- 二元表达式先生成带操作数类型和常量标记的 `struct BinaryIR` 流式记录，再做整数常量折叠、恒等式化简和 x86-64 降低。`--emit-ir` 将操作符、类型编号及去向打印到标准输出。去向 `constant` 表示已折叠，`left` 表示保留左操作数，`imm8` 表示使用 8 位立即数完成比较、加减或位运算，`x64` 表示正常降低。类型编号见 `src/atom.h`。诊断保留文件名和行号，`--tokens` 可以查看词法输出。
- `-Oz`（默认）还启用短指令、字符串字面量合并、跳转优化和静态 ELF 紧凑布局。ELF 仍使用独立的 RX 和 RW 映射。`-O0` 关闭可选优化，静态断言和 `constexpr` 仍在编译期求值。

完整 C23 仍待实现，包括系统头文件、`long double`、复数、十进制浮点、限定符的完整边界语义和更完整的声明语义。现有 IR 覆盖二元表达式，控制流目前通过后端布局记录处理，全函数 IR 和跨基本块数据流优化待实现。

## 文件体积

同一台 Linux x86-64 机器，GCC 14.2 构建。体积为可执行文件的磁盘字节数。

| 构建 | 字节 |
| --- | ---: |
| AtomCC 宿主种子，`-Oz -flto`，去符号 | 88,144 |
| AtomCC Stage 2 和 Stage 3，`-Oz` | 135,128 |
| AtomCC Stage 2，`-O0` | 269,192 |
| AtomCC Stage 3，`tar.xz` 发布包 | 34,744 |
| TinyCC 0.9.27，`-Oz`，去符号 | 183,144 |

TinyCC 对照来自 `release_0_9_27`（`d348a9a51d32cece842b7885d27a411436d7887b`），使用 `./configure --extra-cflags=-Oz`、`make tcc` 和 `strip tcc`。可用 `make size TCC=/path/to/tcc` 复测文件大小。AtomCC 的语言和链接能力目前远小于 TinyCC，因此这组数据只比较二进制体积。

原始 Stage 3 比同源码的 `-O0` 产物小约 50%。`make dist` 使用 XZ 的 x86 BCJ 与 LZMA2 过滤器生成约 33.9 KiB 的发布包。解压后获得原始 ELF，可直接执行。

```sh
tar -xJf build/atomcc-linux-x86_64.tar.xz
./atomcc --help
```

## 路线图进度

| 计划 | 当前状态 |
| --- | --- |
| 基础设施、最小编译器 | 词法输出、诊断、整数控制流、递归和原生 ELF 已验证 |
| 基础类型、预处理器 | 已支持标量、指针、数组、简单类型别名、双引号包含及部分宏和条件预处理 |
| ABI、链接与 C23 覆盖 | 已实现 ELF64 目标文件和原生 glibc 函数链接，验证 GCC 标量调用互操作 |
| IR、优化器 | 已实现流式二元表达式 IR、常量折叠、恒等式化简和后端分支松弛 |
| 自举 | Stage 2、Stage 3 和在 `PATH` 无可用工具时生成的 Stage 4 逐字节一致 |
| 真实项目验证 | 已有 GCC 对照、回归测试和宿主编译器 ASan / UBSan 检查，真实项目测试待实现 |
| 体积 | 已记录不同构建选项和 TinyCC 对照 |
