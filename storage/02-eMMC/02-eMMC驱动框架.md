# eMMC 驱动框架

## 概述

Linux **eMMC** 软件栈可概括为：**主机控制器驱动（HCI）** → **MMC 核心** → **块设备（mmc_blk）**。**HCI** 负责 **寄存器/DMA/中断**，**mmc_core** 处理 **协议状态机**、**命令排队** 与 **卡枚举**，**mmc_blk** 对接 **块层**，向 **VFS** 暴露 **分区**。BringUp 阶段问题多集中在 **HCI 与板级资源（时钟/复位/供电）** 的衔接，以及 **电容调谐（tuning）** 与 **模式协商**。

## 核心概念

**mmc_host**：每个 **eMMC 控制器** 对应一个 **`struct mmc_host`**，描述 **频率范围**、**能力位**、**ocr 电压掩码** 等。**`mmc->ops`** 指向 **HCI 实现** 的 **`request`**、**`set_ios`**、**`get_ro`** 等回调。

**mmc_request / mmc_command**：核心将 **读写/擦除** 转化为 **mmc_request**，包含 **命令**、**数据**、**停止** 与 **完成回调**。**HCI** 在 **中断或轮询** 路径上报告完成。

**SDHCI 与厂商 IP**：**`sdhci`** 提供通用框架；**Qualcomm、MediaTek** 等以 **`sdhci-pltfm`** + **专用 quirk** 扩展 **寄存器布局**、**DLL 调谐**、**电压切换**。**DTS** 中 **`compatible`** 选择具体驱动。

**调谐（Tuning）**：**HS200/HS400** 下采样窗口依赖 **tuning 模式** 扫描 **最佳采样点**；失败常表现为 **CRC 错误**、**超时**，需检查 **布线等长**、**驱动强度** 与 **OCR 电压**。

## 架构图（ASCII）

```
  read/write (VFS)
        |
        v
  +------------+
  | 文件系统    |
  +-----+------+
        | BIO
        v
  +------------+      +----------------+
  | mmc_blk    |----->| blk-mq queue   |
  +-----+------+      +----------------+
        | mmc_request
        v
  +------------+
  | mmc_core   |  状态机 / 重试 / R1b 忙等
  +-----+------+
        | ops->request
        v
  +------------+
  | SDHCI/厂商 |  MMIO / ADMA / IRQ
  +------------+
```

## 代码示例（platform 数据与 caps）

```c
/* 主机 probe 片段（示意） */
host = mmc_alloc_host(sizeof(*priv), dev);
host->ops = &sdhci_ops;
host->caps = MMC_CAP_8_BIT_DATA | MMC_CAP_4_BIT_DATA;
host->caps2 = MMC_CAP2_HS400_1_8V | MMC_CAP2_HS200_1_8V_SDR;
host->f_max = 200000000; /* 依 IP 与板级 */
mmc_of_parse(host);
```

## 命令示例

```bash
# 查看 mmc host 与 caps（路径因内核版本略有差异）
ls /sys/class/mmc_host/

# dmesg 中过滤 MMC
dmesg | grep -i mmc

# 触发重新扫描（谨慎）
echo 1 | sudo tee /sys/class/mmc_host/mmc0/rescan
```

## 实用技巧

- **对比参考机 dtsi**：**non-removable**、**vmmc/vqmmc**、**broken-cd** 等属性遗漏会导致 **枚举失败** 或 **1.8V/3.3V** 切换异常。
- **DMA 一致性**：**SDHCI ADMA** 对 **缓冲区对齐** 有要求；**unmap 错误** 可能表现为 **随机文件损坏**。
- **runtime PM**：休眠唤醒路径需验证 **IOS 电源模式** 与 **时钟门控** 是否与 **eMMC 器件** 要求一致。

## 调试清单（probe 失败）

当 **mmc_host** 注册成功但 **无 mmcblk** 时：检查 **OCR 电压** 是否与 **硬件 LDO** 一致；检查 **cap 位** 是否打开 **DDR/HS400** 但 **硬件未布线 8bit**；检查 **GPIO 卡检测** 是否误配置为 **removable**。当 **完全无 mmc 日志** 时：回溯 **时钟是否使能**、**reset 是否释放**、**pinctrl default 是否选中正确功能脚**。

## 与块层衔接

**mmc_blk** 创建 **gendisk** 后，**分区扫描** 由 **内核 partition 子系统** 完成。**GPT** 损坏时可能出现 **全盘不可见** 或 **仅首个分区可见**。此类问题 **非 MMC 协议层** 独有，但常在 **存储 BringUp** 阶段首次暴露，应与 **分区工具链** 联合排查。

## 小结

**eMMC 驱动** 的重点是 **HCI 正确性** 与 **mmc_core 协商**。掌握 **`mmc_host`/`mmc_request`** 数据流后，阅读 **`drivers/mmc/host/*.c`** 会显著加速 **平台移植** 与 **信号问题** 定位。
