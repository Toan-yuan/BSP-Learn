# 存储 BringUp 流程

## 概述

**存储 BringUp** 指从 **裸板** 到 **可挂载文件系统、可跑业务负载** 的完整闭环。与 **显示/相机** 不同，存储问题往往在 **量产后期** 才暴露（**寿命、掉电、高温**），因此 **前期流程化** 尤为重要。建议将 **硬件检查 → DTS → 驱动 → 分区 → 性能 → 稳定性** 六步 **文档化、脚本化**，每步 **签字验收**。

## 核心概念

**硬件确认**：核对 **供电轨**、**上电时序**、**复位极性**、**参考时钟**、**UFS 通道数** 与 **阻抗**。使用 **示波器** 确认 **CLK** 与 **数据眼图**（高阶项目）。

**DTS/ACPI**：**compatible**、**reg**、**interrupts**、**clocks**、**resets**、**phys**、**vmmc/vqmmc**（MMC）等。**pinctrl** 状态 **default/sleep** 完整。

**驱动适配**：**厂商补丁** 与 **主线差异** 对齐；**Kconfig** 打开 **对应 HCI、PHY、SMMU**。**dmesg** 无 **超时/CE** 为最低标准。

**分区与镜像**：**GPT** 与 **Android super** 一致；**fastboot** 能 **全量刷机**；**AB 槽** 可切换。

**性能基线**：**fio** 矩阵（**seq/rand × bs × QD**）与 **iostat** 原始数据 **归档**。

**稳定性**：**重启/休眠/掉电/高温** 四类用例；**错误注入**（若可）验证 **文件系统恢复**。

## 架构图（ASCII）

```
 HW check --> DTS --> Kernel boot --> Block dev present?
                         | no --> PHY/clk/IRQ
                         v yes
               Partition --> FS mkfs --> Mount test
                         |
                         v
                    fio baseline
                         |
                         v
                 Soak / power-loss
```

## 代码示例（自检脚本片段）

```bash
#!/bin/bash
set -euo pipefail
lsblk
dmesg | egrep -i "mmc|ufshcd|nvme|error" | tail -n 50
```

## 命令示例

```bash
sudo badblocks -n -v /dev/mmcblk0p10   # 慎用，耗时
stress-ng --hdd 4 --hdd-bytes 2G --timeout 60m
```

## 实用技巧

- **版本冻结**：BringUp 阶段 **冻结内核与固件版本**，避免 **无声回退**。
- **双机对比**：**好板 vs 坏板** 对换 **存储器件** 快速 **隔离硬件**。
- **长日志**：**串口日志** 打开 **时间戳**，便于与 **电源事件** 对齐。

## 小结

**BringUp** 的核心是 **可重复证据链**。六步每步 **产出物明确**（日志、截图、脚本），可显著降低 **跨团队沟通成本**。
