# 编译与验证

[返回项目首页](../README.md) · [从一条查询看算法](design.md)

## 无数据依赖的示例

使用 Linux x86-64、GCC 11 和 GNU Make。在仓库根目录运行以下命令。

```bash
make CXX=g++-11 demo
./build/kernel-demo
./build/kernel-demo --last-arc 69
make CXX=g++-11 test
```

若系统默认的 `g++` 已是 GCC 11 或更新版本，可以省略 `CXX=g++-11`。示例只依赖 C++17 标准库和仓库里的 x86 SIMD 实现。自测覆盖默认调度、SSE2 扫描、桶队列三种设置。具体的指令路径取决于处理器能力，输出以 `PASS` 开头。

## 完整估计器

```bash
make verify
make -j2 CXX=g++-11 estimator
./build/estimate --help
```

完整目标使用 `-march=x86-64-v3`，运行时需要相应的处理器支持。构建使用 o27 的 106 个预处理开关和 11 个编译单元，普通构建从源码重新生成全部对象文件。比赛版本还使用 LTO 和 PGO，运行反馈与编译器版本都会影响最终机器码。评测成绩对应参赛版本。

| 路径 | 内容 |
| --- | --- |
| [src/o27](../src/o27/) | 冻结清单中的 119 个源文件，保留原始字节 |
| [src/jog2_runtime_v1](../src/jog2_runtime_v1/) | 3 个分组求值所需的头文件 |
| [src/r212_pair45_available_group_v1](../src/r212_pair45_available_group_v1/) | 5 个几何与费用构建所需的头文件 |
| [config/o27.flags](../config/o27.flags) | GCC 响应文件，包含预处理开关 |
| [config/source.sha256](../config/source.sha256) | 以上 127 个源文件的 SHA-256 校验清单 |

源码保留了同一快照中的候选实现和编译开关。实际参与链接的单元以 [Makefile](../Makefile) 的 `UNITS` 为准。测试用的额外环境诊断默认关闭。

## 带资产运行

完整预测需要以下 9 个文件。器件数据、模型和赛题样本不随仓库分发。可把匹配文件放入 `build/c100/`，或用环境变量 `C100_ASSET_DIR` 指向存放它们的目录。程序按[资产绑定逻辑](../src/o27/main.cpp#L2881)查找文件。

```text
c100/
├── SRB_Arc.json
├── SRB_Gap.json
├── SRB_Inst.json
├── SRB_Net.json
├── SRB_Port.json
├── block.bin
├── far.bin
├── near_lower_dict.p45
└── near_nominal.p45
```

```bash
export C100_ASSET_DIR=/path/to/c100
./build/estimate -in requests.csv -out results.csv
```

带表头的输入为 `From,To`，输出为 `From,To,delay`，同一行保持端点及顺序，延时单位为 ps。端点使用器件中的合法标识。大批量运行前可先用一小份自己的输入核对行数与顺序。完整测评需要保持原始输入分布。

## 本仓库的验证范围

在 WSL2 Ubuntu 22.04、GCC 11.4 上完成了全量源码构建。使用匹配的本地资产对 1,024 行输入做了功能检查，输出行数、端点顺序和非负整数格式通过。这个检查不用于比较精度和运行速度。
