# NVMe 驱动框架

## 概述

Linux **NVMe 驱动**（**`drivers/nvme/host/`**）负责 **PCIe 枚举**、**控制器初始化**、**队列分配**、**中断注册** 与 **块设备注册**。**多队列 blk-mq** 与 **NVMe SQ/CQ** 映射紧密。**错误恢复**、**重置**、**固件下载** 等路径较长。本章给出 **阅读主线** 与 **常见 sysfs/debugfs** 入口。

## 核心概念

**nvme_dev / nvme_ctrl**：**probe** 发现 **PCI 设备** 后分配 **控制器结构**，映射 **BAR**，配置 **管理员队列（Admin SQ/CQ）**，执行 **IDENTIFY**、**SET_FEATURES** 等 **Admin 命令**。

**nvme_ns**：每个 **命名空间** 对应 **`struct nvme_ns`**，注册 **gendisk**，**队列限制** 来自 **控制器 CAP** 与 **MDTS** 等。

**blk-mq 映射**：**tagset** 管理 **request queue** 与 **硬件队列** 对应关系；**`nr_hw_queues`** 常随 **在线 CPU** 或 **MSI-X 向量数** 调整。

**CMB（Controller Memory Buffer）**：部分控制器提供 **片上内存** 用于 **元数据或数据路径** 加速，驱动有 **专用支持代码**。

## 架构图（ASCII）

```
 pci_driver.probe
       |
       v
 +-----+------+
 | nvme_setup | --> map BAR, pci_enable_msi(x)
 +-----+------+
       |
       v
 +-----+------+
 | nvme_init_ctrl | Admin queue, identify
 +-----+------+
       |
       v
 +-----+------+
 | nvme_scan_work |  discover namespaces
 +-----+------+
       |
       v
 +-----+------+
 | add_disk     |  /dev/nvme0n1
 +--------------+
```

## 代码示例（sysfs 队列数）

```bash
# 观察 blk-mq 与 NVMe 队列关系
cat /sys/block/nvme0n1/mq/0/cpu_list
```

## 命令示例

```bash
nvme show-regs /dev/nvme0
nvme get-feature /dev/nvme0 -f 0x07  # number of queues (示例)
```

## 实用技巧

- **IOMMU**：**DMA 映射失败** 优先查 **SMMU/IOMMU 组** 与 **firmware**。
- **APST**：**自主电源状态转换** 可能引入 **延迟**，性能敏感场景可对比 **开关**。
- **内核日志级别**：**`nvme_core.io_timeout`** 等 **module 参数** 辅助 **超时分析**。

## 小结

**NVMe 驱动** 是 **PCIe + blk-mq + Admin/IO 命令状态机** 的组合。阅读时抓住 **控制器初始化** 与 **namespace 扫描** 两条线，可较快定位 **probe 失败** 与 **IO hang**。
