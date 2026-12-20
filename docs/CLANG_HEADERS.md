# Clang 资源头文件开发记录

## A0 基线

重新从 origin 获取 work，实际基线为 `0a650a6b8631dc635b807a5b80805cfea33a9bdc`。Debian 13 x86-64 上的默认构建为种子 263208、Stage 2 和 Stage 3 各 405175 字节。两级自举产物逐字节相同。种子和 Stage 3 的既有回归通过，普通及严格符合性矩阵各运行 50 项，零失败和已知缺口。

源码以输入文件为单位隔离预处理及声明可见性，使用全局表解析外部链接。README 已按实际实现澄清。合并重写聚合分类时丢失了历史分类器中的 NO_CLASS 处理。带 16 字节对齐的单 double 成员结构体在调用时错误消耗一个整数参数寄存器。GCC 双向回归现在检查这个边界。修复沿用当前分类器，保留 SSEUP 与 x87 重叠处理。修复后种子 263208、Stage 2 和 Stage 3 各 405479 字节。

现有搜索支持源目录、-I 与内建头文件，后者包括 stddef、stdarg、stdint、limits、float、stdatomic、fenv、complex、string 和 stdlib 等。现有探测为 __has_c_attribute、__has_include 和 __has_embed。内建实现包括 SysV 可变参数、offsetof、复数、浮点环境和原子操作。驱动直接生成 Linux x86-64 ELF 或可重定位对象，-lc 直接导入 glibc。链接其他库可使用系统链接器处理 AtomCC 的可重定位对象。
