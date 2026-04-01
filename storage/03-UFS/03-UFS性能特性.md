# UFS 性能特性

## 概述

**UFS** 的性能不仅取决于 **Gear/Lane 理论带宽**，还受 **队列深度**、**命令聚合**、**FTL 策略**、**热节流** 与 **主机侧调度** 影响。器件与规范层面的 **Turbo Write（SLC 缓存）**、**HPB（Host Performance Booster）**、**多 LU 并行** 等特性，会在 **基准测试** 中呈现 **非线性曲线**。本章从 **现象** 到 **观测方法** 归纳。

## 核心概念

**顺序与随机**：**顺序大块** 易吃满 **总线带宽**；**随机小 IO** 更考验 **命令时延** 与 **FTL 映射**。**fio** 应分别配置 **`--rw=read/write/randread/randwrite`** 与 **`--bs`**、**`--iodepth`**。

**队列深度（QD）**：**UFS** 支持 **TCQ**；过低 **QD** 无法发挥 **并行性**，过高可能增加 **调度开销** 与 **器件内部拥塞**。一般以 **延迟百分位（p99）** 与 **IOPS** 联合评估。

**Turbo Write**：内部 **SLC 模式区域** 吸收 **突发写入**，缓存耗尽后 **写带宽** 回落至 **TLC 直写**。**长时间顺序写** 测试可观察 **两级平台**。

**HPB**：主机缓存 **L2P** 映射热点，减少 **读路径** 上 **设备侧查表**。**需主机栈与固件双端支持**；未开启时讨论 **HPB 收益** 无意义。

**热与节流**：**高温** 触发 **降频/降 Gear** 或 **写限速**，表现为 **性能断崖**。**温升实验** 应记录 **壳温与芯片结温**。

## 架构图（ASCII）

```
  fio / 应用
      |
      v
 +----+----+   nr_requests, scheduler
 | blk-mq  |
 +----+----+
      |
      v
 +----+----+   TCQ, UPIU 流水线
 | SCSI    |
 +----+----+
      |
      v
 +----+----+   Gear x Lane; H8 进入/退出延迟
 | UFS 链路 |
 +----+----+
      |
      v
 +----+----+   SLC cache; GC; 并行 Die
 | FTL/NAND |
 +----------+
```

## 代码示例（fio job 片段）

```ini
[global]
ioengine=libaio
direct=1
runtime=120
time_based=1
group_reporting=1

[seq-write]
rw=write
bs=128k
iodepth=32
filename=/data/fio/test.bin

[rand-read]
rw=randread
bs=4k
iodepth=128
filename=/data/fio/test.bin
```

## 命令示例

```bash
# 实时观察
iostat -xz 1

# blktrace（需额外分析工具）
sudo blktrace -d /dev/sda -o - | blkparse -i -
```

## 实用技巧

- **对比前清空缓存**：**`echo 3 > /proc/sys/vm/drop_caches`**（**谨慎**：影响系统），**O_DIRECT** 可绕过 **Page Cache**。
- **关注 p99 延迟**：均值掩盖 **长尾**；**UI 卡顿** 常与 **p99** 相关。
- **分区与文件系统**：**f2fs** 对 **闪存友好**；**加密（fscrypt）** 引入 **CPU 开销**，需与 **存储瓶颈** 区分。

## 多 LU 与后台任务

部分方案将 **日志分区** 与 **userdata** 分 **LU**，以减少 **元数据写** 对 **大块顺序读** 的干扰；亦有 **厂商工具** 在后台执行 **固件升级（FFU）** 或 **健康扫描**，表现为 **偶发 IO 抖动**。压测时应记录 **是否有后台服务**，并在 **飞行模式/最小系统** 下做一次 **对照基线**。

## 小结

**UFS 性能** 是 **链路 + 协议 + FTL + 主机栈** 的乘积项。以 **fio 矩阵** 建立 **基线**，以 **Gear/温度/调度器** 做 **单变量对比**，是工程上最稳妥的 **调优路径**。
