# Clang 资源头文件开发记录

## A0 基线

重新从 origin 获取 work，实际基线为 `0a650a6b8631dc635b807a5b80805cfea33a9bdc`。Debian 13 x86-64 上的默认构建为种子 263208、Stage 2 和 Stage 3 各 405175 字节。两级自举产物逐字节相同。种子和 Stage 3 的既有回归通过，普通及严格符合性矩阵各运行 50 项，零失败和已知缺口。

源码以输入文件为单位隔离预处理及声明可见性，使用全局表解析外部链接。README 已按实际实现澄清。合并重写聚合分类时丢失了历史分类器中的 NO_CLASS 处理。带 16 字节对齐的单 double 成员结构体在调用时错误消耗一个整数参数寄存器。GCC 双向回归现在检查这个边界。修复沿用当前分类器，保留 SSEUP 与 x87 重叠处理。修复后种子 263208、Stage 2 和 Stage 3 各 405479 字节。

现有搜索支持源目录、-I 与内建头文件，后者包括 stddef、stdarg、stdint、limits、float、stdatomic、fenv、complex、string 和 stdlib 等。现有探测为 __has_c_attribute、__has_include 和 __has_embed。内建实现包括 SysV 可变参数、offsetof、复数、浮点环境和原子操作。驱动直接生成 Linux x86-64 ELF 或可重定位对象，-lc 直接导入 glibc。链接其他库可使用系统链接器处理 AtomCC 的可重定位对象。

## A1–A2 资源与搜索

默认保留 freestanding 模式。使用 `-fhosted` 启用系统目录及 Clang 资源发现。使用 `-resource-dir DIR` 指定包含 `include/` 的资源目录，可用于未安装 Clang 可执行文件的环境。自动发现检查 sysroot 下的 `/usr/lib/clang` 和 `/usr/local/lib/clang` 版本目录，无需启动工具链进程。发现失败时输出诊断，继续使用其余头文件。显式资源目录独立于 sysroot。

引号包含先搜索当前文件所在目录。之后按 `-I`、Clang 资源、sysroot 下的本机系统目录、内建头文件顺序搜索。尖括号跳过当前目录。`#include_next` 从当前头文件所在搜索项的下一项开始。`-nostdinc` 禁用外部资源和系统目录，显式 `-I` 及内建头文件仍然可用。`#pragma once` 按文件设备号与 inode 在当前翻译单元去重。

两级自举产物相同。种子 267320、Stage 2 和 Stage 3 各 409333 字节。合成测试验证了 include_next、同一文件的符号链接、目标平台 sysroot 目录和缺少资源时的系统目录回退。

## A3–A5 实际头文件适配

使用 Debian 13 的 glibc 2.41 与 Clang 19.1.7 资源。新增预处理器探测不宣称 GNU 或 Clang 编译器身份。模块查询返回否定，GNU 属性查询当前保守返回否定。Clang 的 max_align_t 使用成员对齐属性，编译器按实际布局实现了该声明形式，不能识别的 GNU 成员属性会报错。Clang 资源中的 limits.h 和 float.h 需要额外目标宏，因此跳过这两个资源文件，继续搜索 libc 或已有内建头文件。独立模式显式使用资源目录时，stdint.h 和 stdatomic.h 也由已有内建头文件提供。

Clang stdarg.h 复用现有 SysV 可变参数实现。glibc assert.h 使用的 __func__ 按函数生成静态 const char 数组。Clang stdckdint.h 使用的三个算术内建函数计算完整宽度的结果，再按目标整数类型存储并检查溢出。组合 glibc 头文件源文本与宏展开超过旧 1 MiB 容量，源缓冲区现为 4 MiB BSS，普通编译产生的文件体积不因此增加 3 MiB。

glibc 的 tgmath.h 要求编译器扩展，Clang 版本依赖函数重载。最初将其记录为兼容限制，后续适配见下节。

## A6–A7 验收

Debian 13 x86-64 的 glibc 2.41 与 Clang 19.1.7 组合中，31 个标准头文件中的 30 个通过独立包含及代表性类型、宏或声明检查，`tgmath.h` 报告为扩展依赖。glibc 按编译器版本隐藏的接口（例如 `complex.h` 中的 CMPLX）不属于本矩阵的通过范围。glibc 未提供独立的 stdckdint.h，Clang 资源与 AtomCC 独立模式均可通过已实现的内建函数提供检查算术。可选或安装缺失的头文件由矩阵报告为 UNAVAILABLE。系统 libc 未实现的其他 C23 接口未计为编译器缺陷。

`make test-headers RESOURCE_DIR=...` 对种子和 Stage 3 运行矩阵。两个小型程序在 -O0 和 -Oz 下均直接由 AtomCC 生成可执行 ELF，覆盖 Hello World、分配、字符串、文件读写、整数限制、原子操作、可变参数、检查算术，以及调用 libm 后在另一个翻译单元排序。-lm 将 libm.so.6 加入已有动态表。sysroot 用于寻找头文件，动态 ELF 仍使用本机 glibc 加载器。

| 阶段 | 宿主种子（字节） | Stage 2（字节） | Stage 3（字节） |
| --- | ---: | ---: | ---: |
| 远端基线 | 263208 | 405175 | 405175 |
| ABI 修复 | 263208 | 405479 | 405479 |
| 资源发现与搜索 | 267320 | 409333 | 409333 |
| 预处理与语言适配 | 271904 | 415549 | 415549 |
| 头文件外挂初版 | 271904 | 417026 | 417026 |
| 加入 tgmath 适配 | 276000 | 421650 | 421650 |

头文件外挂初版的种子和 Stage 3 的既有回归通过，普通与严格符合性矩阵各次运行均为 50 项全通过。Stage 2 与 Stage 3 逐字节相同。

## tgmath.h 适配

Hosted 搜索从自动系统目录或 Clang 资源中找到 tgmath.h 时，使用 AtomCC 的轻量适配。引号包含的本地头文件和用户的 `-I` 目录仍优先。适配包含 libc 的 math.h 和 complex.h，以现有 `_Generic` 和通常算术转换选择 libm 函数。整数实参按 double 参与选择，实际实参只求值一次。支持传统 C99 泛型函数族中的普通实数和复数类型。十进制浮点、扩展浮点和位精确整数暂不覆盖。

31 个头文件均通过基础矩阵。tgmath 专项用例在 -O0 和 -Oz 下检查整数、三种实数精度、实数与复数混合实参、参数只求值一次和带指针输出参数的函数。矩阵也检查实数专用宏拒绝复数实参、用户目录可覆盖适配。

## C23 tgmath 扩展

glibc 公开相应 C23 声明时，适配启用普通二进制浮点的窄化运算、`sinpi` 等函数，以及 `roundeven` 和 `fmaximum` 等宏。窄化宏直接选择 libm 的窄化入口，保留操作数精度。专项用例检查了长双精度抵消、返回类型及实参求值次数。宿主种子 280144 字节，Stage 2 与 Stage 3 各 424642 字节。
