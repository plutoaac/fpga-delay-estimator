# FPGA 布线延时估计器

这张 FPGA 布线图有近 **3,000 万个端口节点**。为了在单核、2 GB 内存下处理 **10 亿条最短路延时查询**，估计器在启动时预计算共享距离，查询时根据端口、位移和障碍修正结果。

| 隐藏评测总分 | 隐藏精度分 | 公开 10 亿条 CPU 均值 | 资源限制 |
| :---: | :---: | :---: | :---: |
| **98.34 / 100** | **98.86 / 100** | **53.5415 s** | 单核 · 2 GB |

2026 中国研究生创“芯”大赛 EDA 精英挑战赛 · 赛题一　[评测记录](docs/results.md) · [算法与代码导读](docs/design.md) · [完整源码](src/) · [编译说明](docs/build.md)

## 为什么要记住路径从哪个端口进来？

![两条路径到达同一格。先北后东的总延时是 127 加 71 等于 198 ps，先东后北是 129 加 68 等于 197 ps。](docs/routes.svg)

从 `A_BQ1` 出发，蓝色路径先到达目标格，却要多付 3 ps 才能接上 `A_A3`。如果每个格子只保留最早到达的时间，最优路径就丢了。求解器把**相对位置和到达端口**一起作为状态，接上末段后才比较总延时。

## 运行这个例子

在 x86-64 Linux 上使用 GCC 11 或更新版本和 GNU Make。示例直接调用比赛源码里的 [BandSolver](src/o27/c100_band.hpp#L61)，无需下载器件数据。

```bash
git clone https://github.com/plutoaac/fpga-delay-estimator.git
cd fpga-delay-estimator
make demo
./build/kernel-demo
```

```text
ISEB[1]   127 + 71 = 198 ps
ISNA[1]   129 + 68 = 197 ps  *
ISNB[1]   130 + 68 = 198 ps
K = 197 ps
```

把第二条路径的末段从 68 调到 69 ps，运行 `./build/kernel-demo --last-arc 69`，三条路径就会打平。`make test` 会在这个小图上用标量 Dijkstra 逐状态核对求解器。

## 10 亿次查询怎么做

| 问题 | 实现 | 源码入口 |
| --- | --- | --- |
| 逐条搜索整张图太慢 | 把格内 Arc 与确定的跨格 Net 合成一条边，启动时在有限窗口里按行松弛。远距查询复用周期结构。 | [收缩建图](src/o27/c100_kernel.hpp#L1523) · [按行求解](src/o27/c100_band.hpp#L454) |
| 障碍两端的最短片段未必能拼接 | 在同一列、车道和 12 行周期相位上组合两端费用，再比较候选路线。 | [接口选择](src/o27/c100_strip_hub.inc#L293) · [跨带绕行](src/o27/c100_band_hub.inc#L211) |
| 单核查询受访存限制 | 把近距核值与首末连接修正编码进同一条 32 位记录。每批处理 512 行，按 8 行组织预取与计算。 | [连接修正](src/o27/c100_inner_floor.inc#L227) · [批处理](src/o27/c100_field_pipeline.inc#L319) |

## 从源码构建

```bash
make verify
make -j2 estimator
./build/estimate --help
```

仓库包含 **o27 的全部 119 个源文件及 8 个跨目录依赖头文件**。示例、测试和完整估计器都可以从源码构建。运行完整预测还需匹配的器件描述与模型资产，详见[运行条件与文件格式](docs/build.md)。

[从 main.cpp 开始阅读](src/o27/main.cpp#L2907) · [查看可运行示例](examples/kernel_demo.cpp) · [查看源码校验清单](config/source.sha256)
