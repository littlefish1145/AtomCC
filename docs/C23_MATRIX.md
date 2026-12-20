# C23 条款测试矩阵

开发基线为 work 分支的 ca92e0b。矩阵入口是 tests/c23/matrix.json，执行器是 tests/c23/run.py。

矩阵按 ISO/IEC 9899:2024 的条款索引组织。当前索引覆盖到章节或条款层级，库用例暂归入第 7 章。后续需要继续细化到具体库条款、段落及约束。这是初始测试集，不代表已枚举完整标准，也不能用通过比例宣称 C23 完成度。

## 执行

    make conformance
    make conformance-strict
    python3 tests/c23/run.py build/atomcc-sanitize --report build/c23-sanitize.json

Python 仅用于开发测试。普通构建、自举和生成程序都不依赖 Python。执行器直接调用 AtomCC，要求 AtomCC 自行预处理、编译和生成可执行文件，不调用 GCC、Clang 或外部链接器。

正向运行用例在 -O0 和 -Oz 下检查退出值。负向约束用例要求编译器返回错误、有诊断并且不生成产物，不限定诊断措辞。已知缺口只有匹配明确诊断或用例指定的运行失败退出值时才记为 XFAIL，崩溃、超时及其他错误均记为 FAIL。已知缺口通过时记为 XPASS 并使测试失败，要求开发者核实实现后移除缺口标记。

普通模式允许已知缺口，以便日常回归。严格模式要求没有 FAIL、XPASS 或 XFAIL，可作为此矩阵的验收门槛。通过严格模式仍不能证明矩阵之外的标准要求已经满足。

## 当前覆盖

| 条款索引 | 检查主题 |
| --- | --- |
| 5.1.1.3 | 约束诊断、重复定义拒绝 |
| 5.1.2.1 | 独立环境头文件和库子集 |
| 5.2.4.1 | 127 个参数、127 层块、1023 个 case |
| 6.2.1 | 块作用域 extern 的可见范围 |
| 6.6 | constexpr 聚合对象访问、未求值分支、有符号溢出 |
| 6.7 | 限定符、复合数组类型、inline 声明、聚合类型、属性适用位置 |
| 7 | 原子操作、浮点环境 |

AMD64 System V ABI 和 GCC 双向调用属于平台互操作测试，保留在 tests/check.sh，不能将其当作 ISO C23 自身规定的 ABI。

## 当前覆盖与剩余缺口

atomic-padding-value-compare 已通过。比较交换使用值表示掩码忽略填充位，并以实际观测字节进行原子比较交换；仅填充位变化时重试。tests/check.sh 另覆盖匿名位域、小对象硬件路径、long double 填充及系统 libatomic 互操作。

atomic-wide-floating-compound 已通过。浮点原子复合赋值及自增、自减使用比较交换重试，地址和右操作数只求值一次。失败尝试的异常被清除，成功尝试的异常合并到调用者环境。tests/check.sh 覆盖 float、double、long double、舍入模式和强制 CAS 失败。

atomic-24-bytes 的基本存储和载入现已通过。另有 tests/check.sh 覆盖交换、比较交换、直接赋值、非二次幂大小对象、pthread 并发快照和 GCC／libatomic 双向链接。
freestanding-library-subset 已验证 string.h、stdlib.h 的有限声明和 memcpy 的原生运行。该用例通过只证明这个子集，不代表全部独立环境头文件及库要求已经完成。

atomic-complex-compound 和 atomic-decimal-compound 已通过。三种复数和三种十进制浮点类型复用现有算术及原子重试路径。整数原子对象与浮点右操作数的组合也使用同一异常隔离路径。回归覆盖 GCC／libatomic 混合线程访问，以及强制 CAS 失败时清除尝试异常、保留右操作数异常。整数目标另通过内存保护强制硬件 CAS 失败，验证失败的浮点到整数转换不会遗留异常。

atomic-storage-alignment 验证原子对象在全局、TLS、静态局部、自动存储、数组及结构成员中的实际地址满足声明对齐要求。全局分配保留原子限定符参与对齐计算，另以 GCC 的原子访问验证平台 ABI。

上述用例仅覆盖已经验证的边界。不能据此认为其他标准要求已经完成。还需扩大常量表达式和聚合对象访问、限定符传播、声明组合、合法内存序、标准属性位置、浮点环境、全部最低翻译容量和独立环境库要求的覆盖。

系统头文件、第三方库和标准库完整接口将通过后续工具链兼容层接入。此处独立环境子集的验收不意味着重写完整系统 libc。
