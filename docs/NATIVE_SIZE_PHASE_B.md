# AtomCC Phase B 原生体积交接

开发分支为 `perf/native-size`。起始提交为远端实测 HEAD `e2068c11db0809e2f48252bd1de0014777b46d3b`。最终代码提交为 `47ec82f5a82c54b5b9c1982825338d65deb13c30`。验收提交 `c148b5c22b20f537016e55ae34a83c4f9cf87869` 补齐测试中的可选参考链接器和 glibc 探测。本报告单独提交。

Stage 3 从 311058 B 降至 **294875 B（287.96 KiB）**。本轮减少 16183 B（5.20%），比 288 KiB 低 37 B。相对 Phase A 前的 424642 B 累计减少 129767 B（30.56%）。距离 256 KiB 还有 32731 B。

| 产物 | 起始 B | 最终 B | 变化 B |
| --- | ---: | ---: | ---: |
| 宿主种子 | 197056 | 197056 | 0 |
| Stage 2 | 311058 | 294875 | −16183 |
| Stage 3 | 311058 | 294875 | −16183 |
| ELF RX LOAD | 271513 | 255221 | −16292 |
| ELF 文件内 RW LOAD | 39538 | 39643 | +105 |
| 两个 LOAD 之间的填充 | 7 | 11 | +4 |
| 发布 tar.xz | 99748 | 96264 | −3484 |

环境为 Debian 13 x86-64、GCC 14.2、glibc 2.41、Binutils 2.44、XZ 5.8.1。头文件矩阵使用 Clang 19.1.7 的资源目录。两级构建均使用默认 Makefile 参数。基线的产物大小与交接记录一致。

## 逐提交净收益

| 提交 | 改动 | Stage 3 B | 本步减少 B |
| --- | --- | ---: | ---: |
| `65debfd` | 在数组访问中合并帧基址或独立 ELF 的符号基址与下标 | 303202 | 7856 |
| `99bfaeb` | RIP 相对右操作数直接进入整数 ALU | 302178 | 1024 |
| `0b4563a` | 独立 ELF 高频直接调用经 RX 地址表发射 | 296610 | 5568 |
| `6216464` | 将结构体成员位移折入间接和带下标内存操作数 | 296162 | 448 |
| `952877c` | 合并全局声明的初始化及链接处理路径 | 295378 | 784 |
| `47ec82f` | 用共享描述表发射 ET_REL 节头属性 | 294875 | 503 |

下标优化在固定基址纯取址时省掉基址的栈暂存。帧内常量下标可以直接使用帧内位移。独立 ELF 的绝对 disp32 在布局后绑定符号，成员偏移作为加数保留。RIP 相对 ALU 保持左表达式先求值，只在右侧完整地由一次同宽读取组成时折叠。它也适用于符合原有重定位规则的 ET_REL。

调用表复用已有的代码布局与偏移映射。启动代码将 RX 表的中点放入 RBX，最热入口位于零位移槽。最终 Stage 3 中有 3218 处表调用，32 项占 256 B，入口初始化占 5 B。这些字节和优化器自身的代码均已计入净收益。调用保持原有实参与栈布局。独立 ELF 的 R13–R15 继续承载原有 BSS 窗口，ET_REL 和 glibc ELF 沿用原调用路径。

节头描述表的净收益出现在编译器自身的代码中。用优化前后两个编译器对相同自举源码及混合 TLS 重定位用例生成的 ET_REL 均逐字节一致。发布包解包所得的可执行文件与 Stage 3 一致。

## 热点重新归因

使用 `tests/frontend_size.py` 生成带符号 ET_REL，并使用 `objdump -dw -Mintel` 按助记符统计字节。下表中的 MOV 只计 `mov`，`movsx`、`movzx` 等有独立计数。ET_REL 的 `.text` 为 280312 → 278827 B，独立 ELF 的 RX 包括文件头、启动代码和新调用表。固定基址与调用表在独立 ELF 中的收益因此远大于 ET_REL 同类助记符的变化。

| ET_REL 指令 | 起始 B | 最终 B |
| --- | ---: | ---: |
| MOV | 71846 | 71090 |
| PUSH | 31325 | 30738 |
| CALL | 28915 | 28855 |
| LEA | 24665 | 24588 |
| CMP | 19011 | 19992 |
| POP | 14284 | 13792 |
| TEST | 11979 | 12006 |

最终最大的 ET_REL 函数代码跨度包括 `write_elf`（6345 B）、`write_object`（5191 B）、`global_declarator`（4951 B）、`real_token`（4930 B）、`unary_inner`（4843 B）、`binary_ir`（4768 B）、`primary`（4525 B）、`fold_div_l`（4312 B）、`aggregate_specifier`（4142 B）和 `call_signature`（4056 B）。跨度按下一符号的地址估算。

独立 Stage 3 的反汇编中有 2216 处 R13–R15 窗口内存操作数。按最终 ET_REL 中尺寸不超过 8 B 的 BSS 对象统计，前三组各 16 个对象分别有 1564、449、297 处带 `REX.W` 的 RIP 相对内存操作数，下一组只有 205 处。这组数据用于判断边际访问密度。原有三窗口的寄存器分配和容量在本轮沿用。

## 试验及后续方向

- 让具名非 volatile 标量的前后缀自增使用内存更新，并按表达式值的用途保留一次结果读取。Stage 3 实测从 302178 B 增至 302354 B。发射和回收结果的代码抵消了收益，实验已撤回。
- 让复合赋值复用完整的二元 IR 路径，并省掉固定目标地址的暂存。Stage 3 实测从 302178 B 降至 302130 B，仅节省 48 B，实验已撤回。交接中的丢弃 qword 赋值融合仍有效。
- 第三项优化之后，成员寻址、全局声明和 ET_REL 节头合计节省 1735 B，低于当时 296610 B 的 1%。按交接规定结束本轮。

下一轮优先测量下面三个方向。

1. 统计常见直接调用中可直接发射到整数实参寄存器的末尾实参。优先覆盖单条静态读取和常量，保留实参求值顺序、嵌套调用和变参的 AL 约定。按自举实测扣除识别器与编码器的成本。
2. 检查 `write_elf` 的 TLS 模板复制和重定位路径是否能共享。用静态 TLS、glibc 动态 TLS 及带 TLS 数据重定位的 ET_REL 样本逐字节校验。
3. 检查 `aggregate_specifier` 和 `global_declarator` 对标签、作用域和不完整声明的重复处理。先测小型共享路径，保留聚合 ABI 和初始化顺序。

## 验收

`make test conformance conformance-strict test-headers bootstrap dist` 全部通过。宿主种子和 Stage 3 通过既有回归，覆盖 ABI、原子和任意大小原子、多翻译单元、TLS、ET_REL 和 glibc 动态链接。普通矩阵的种子和 Stage 3 以及严格矩阵的 Stage 3 各通过 50 项，零失败和已知缺口。两个编译器各通过 31 个头文件基础用例及 tgmath 和 Hosted 专项。Stage 2 与 Stage 3 逐字节相同。

两套编译器均通过 Unicode 的 284 个 NFC 标识符及 90 个无效拼写检查、183 个十进制字面量，以及 `-O0` 和 `-Oz` 的十进制算术和复数宿主差分。

## 性能

各组交错运行，丢弃第一次预热，比较墙钟、CPU 时间和峰值 RSS 的中位数。固定自举用例统一使用起始提交的合并源码和头文件。Hosted 统一使用同一 Clang 资源目录。

| 用例 | 每版次数 | 墙钟 ms 起始 → 最终 | CPU ms 起始 → 最终 | RSS KiB 起始 → 最终 |
| --- | ---: | ---: | ---: | ---: |
| 启动并打印帮助 | 31 | 0.247 → 0.224 | 0.147 → 0.145 | 268 → 188 |
| 最小程序编译 | 21 | 1.498 → 1.204 | 1.215 → 0.975 | 524 → 444 |
| Unicode 密集编译 | 21 | 13.734 → 14.699 | 13.632 → 14.289 | 908 → 828 |
| Hosted tgmath 和 stdio 编译 | 9 | 591.732 → 573.796 | 591.333 → 572.635 | 1932 → 1852 |
| 固定自举源码编译 | 7 | 1278.193 → 1268.037 | 1278.035 → 1224.286 | 3468 → 3388 |
| 生成的整数和全局更新程序 | 15 | 78.431 → 75.953 | 78.323 → 75.606 | 128 → 128 |

生成程序使用 `tests/native_size_workload.c` 和 `-Oz`，两版均为 568 B。另用全部七个构建版本交错编译固定自举输入，每版 7 次。按起始及逐提交顺序，墙钟中位数为 1283.711、1262.097、1235.863、1247.862、1263.209、1230.905、1251.470 ms。

第二轮完整基准的 Unicode 墙钟中位数为 13.658 → 13.436 ms。最小程序的墙钟中位数为 0.911 → 1.038 ms，CPU 中位数为 0.827 → 0.871 ms。固定自举该轮为 1323.350 → 1469.711 ms，随后换用另一 CPU 核心，交错比较基线、调用表前一版和最终版，每版 18 次。三版墙钟中位数为 1296.434、1261.623、1249.892 ms，CPU 中位数为 1296.095、1259.722、1247.148 ms。最终版相对基线的成对墙钟比中位数为 0.9557。两组较短用例及自举的个别轮次有波动，在重复样本中未见稳定超过 5% 的退化。

## 复现

```sh
mkdir -p build/phase-b-base
git archive e2068c11db0809e2f48252bd1de0014777b46d3b > build/phase-b-base.tar
tar -xf build/phase-b-base.tar -C build/phase-b-base
base="$PWD/build/phase-b-base"
resource=/path/to/clang/resource-dir
make -C "$base" bootstrap dist
make test conformance conformance-strict test-headers bootstrap dist RESOURCE_DIR="$resource"
for phase in "$base" "$PWD"; do
    (
        cd "$phase"
        wc -c build/atomcc build/stage2 build/stage3 build/atomcc-linux-x86_64.tar.xz
        readelf -lW build/stage3
        python3 tests/frontend_size.py build/stage3
        build/stage3 -Isrc -Oz -c build/seed.c -o build/seed.o
        objdump -dw -Mintel build/seed.o > build/seed.asm
    )
done
for compiler in build/atomcc build/stage3; do
    for script in unicode decimal complex; do
        python3 "tests/$script.py" "$compiler"
    done
done
python3 tests/frontend_bench.py "$base/build/stage3" build/stage3 "$base/build/seed.c" \
    -I "$base/src" --resource-dir "$resource"
"$base/build/stage3" -Oz tests/native_size_workload.c -o build/workload-base
build/stage3 -Oz tests/native_size_workload.c -o build/workload-final
```

`resource` 指向含 `include/` 的 Clang 19 资源目录。比较编译性能时两个编译器使用同一份基线合并源码、头文件、参数和输出路径。在空闲 CPU 上交错运行。生成程序单独预热一次，再交错计时各 15 次，并验证每次返回 0。
