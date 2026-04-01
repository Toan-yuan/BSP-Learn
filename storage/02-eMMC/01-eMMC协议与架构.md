# eMMC 协议与架构

## 概述

**eMMC（embedded MMC）** 将 **NAND Flash** 与 **闪存控制器** 封装在同一 **BGA** 内，对外仅暴露符合 **MMC 标准** 的接口。主机侧通过 **eMMC Host 控制器**（常基于 **SDHCI** 或厂商 IP）以 **并行 8bit** 总线通信。由于 **引脚少、封装标准、供应链成熟**，**eMMC** 长期占据 **中低端手机、平板、机顶盒、车载信息娱乐** 等市场。理解 **总线模式**、**分区引导** 与 **与 UFS 的差异** 有助于在 **方案选型** 与 **遗留平台维护** 中快速定位问题。

## 核心概念

**总线与模式**：**eMMC** 使用 **CMD/DAT0-7/CLK** 等信号（具体封装因球数而异）。速率模式从 **legacy** 演进到 **HS200（SDR）**、**HS400（DDR）** 等；模式切换依赖 **CMD6** 切换 **EXT_CSD** 中的 **BUS_WIDTH**、**HS_TIMING** 等字段。**总线宽度** 常见 **4bit/8bit**，**8bit** 在同等时钟下提供更高吞吐。

**EXT_CSD**：扩展寄存器承载 **器件能力**、**分区配置**、**启动分区使能**、**缓存控制** 与 **健康度相关字段**（视版本与厂商）。**Boot Operation** 支持从 **Boot 分区** 或 **User 区** 启动，由 **Boot Configuration** 与 **PARTITION_CONFIG** 协同。

**分区模型**：**User Area** 为主数据区；**Boot Area Partition (BP1/BP2)** 存放 **bootloader**；**RPMB** 提供 **鉴权写**（与 **UFS RPMB** 概念类似但实现路径属 MMC）。**General Purpose Partition (GPP)** 在部分器件可用。

**与主机软件映射**：Linux 中 **mmc_core** 枚举 **mmc_card**，**mmc_blk** 创建 **`/dev/mmcblk0`** 及 **`mmcblk0boot0`** 等 **块设备**。分区表多为 **GPT** 或 **Android sparse** 镜像由下载工具写入。

## 架构图（ASCII）

```
  +---------------------------+          +---------------------------+
  |        SoC eMMC Host       |          |        eMMC Package        |
  |  (SDHCI / 专用 IP)         |   CMD    |  +---------------------+   |
  |                           +----------->|  |  MMC 接口控制器     |   |
  |  DMA / FIFO / 时序        |   DATx   |  +----------+----------+   |
  +---------------------------+----------+             |              |
                                                       v              |
                                            +---------------------+   |
                                            |  FTL + ECC + NAND   |   |
                                            +---------------------+   |
```

## 代码示例（内核 mmc 层思路）

主机驱动注册 **mmc_host**，在 **`mmc_attach_mmc`** 后识别 **card type**。块设备层由 **mmc_blk_probe** 创建：

```c
/* drivers/mmc/core/block.c 路径（概念） */
/* mmc_blk_alloc 分配 mmc_blk_data，关联 request_queue */
/* mmc_queue 将 BIO 转为 mmc_request */
```

厂商平台常在 **`.probe`** 中配置 **`mmc->ops`**、**`caps2`**（如 **`MMC_CAP2_HS400`**）、**`f_min/f_max`** 与 **regulator OCR**。

## 命令示例

```bash
# 查看 eMMC 设备与分区
lsblk | grep mmc

# mmc-utils（若已安装）：读 extcsd
mmc extcsd read /dev/mmcblk0

# sysfs：部分字段
cat /sys/block/mmcblk0/device/cid
cat /sys/block/mmcblk0/device/name
```

## 实用技巧

- **CMD 线超时**：检查 **供电时序**、**上拉**、**CLK 稳定性** 与 **DTS 中 bus-width** 是否与硬件一致。
- **HS400 失败回退**：可临时限制 **caps** 为 **HS200** 对比，区分 **PHY/时序** 与 **信号完整性** 问题。
- **boot 分区写保护**：量产前确认 **PARTITION_SETTING_COMPLETED**，避免现场误刷 **boot**。

## 可靠性与健康度

**eMMC** 在 **EXT_CSD** 中可能提供 **PRE_EOL_INFO**、**LIFE_TIME** 等字段，用于 **预估剩余寿命** 与 **EOL 阶段**。内核 **sysfs** 暴露情况因 **版本与驱动** 而异。解读时应注意：**百分比为区间档** 而非精确计数；**与温度、写入模型** 强相关。现场若出现 **CE 激增**，应同时查 **供电噪声** 与 **布线反射**，避免 **误判为单纯磨损**。

## 与 UFS 的选型对比

在 **同一代工项目** 中，**eMMC** 往往 **BOM 与 LAYOUT 成本更低**，**UFS** 提供 **更高随机性能** 与 **更低协议开销**。若产品 **CPU 很强但存储随机差**，用户体验仍可能卡在 **应用安装与更新**；若 **带宽需求不高**，盲目上 **UFS** 可能 **浪费接口引脚** 与 **测试认证成本**。

## 小结

**eMMC** 是 **并行 MMC 生态** 的集大成者，**协议成熟**、**BOM 友好**。掌握 **EXT_CSD**、**分区** 与 **mmcblk 设备拓扑** 后，可平滑过渡到 **UFS** 的 **SCSI/LU** 思维，并对比 **性能瓶颈** 来自 **总线** 还是 **介质**。
