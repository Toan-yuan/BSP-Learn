# Qualcomm SDHCI（eMMC）参考

## 概述

**Qualcomm** 平台 **eMMC** 常由 **SDHCI 兼容控制器** 或 **专用 MSM SDHCI IP** 驱动，配合 **GCC 时钟**、**TLMM pinctrl**、**电压调节器** 与 **DLL 调谐**。**DTS** 节点名随 **SoC 代际** 变化（如 **`sdhc_1` / `sdhc_2`**），**属性** 需对齐 **BSP 发布文档**。本章归纳 **BringUp 关注点**，**非替代官方手册**。

## 核心概念

**时钟与总线**：**`core_bus`**、**`iface`** 等 **clock 名称** 在 **DTS** 中绑定错误会导致 **probe 失败** 或 **卡在识别**。

**8bit 与非移除**：**`bus-width = <8>`** 与 **`non-removable`** 为 **eMMC 标配**；**CD/WP** GPIO 通常 **不需要**。

**调谐与 DLL**：**HS400** 依赖 **tuning**；**厂商驱动** 可能提供 **私有属性** 控制 **DLL 相位**。**CRC 错误** 优先 **SI 与 tuning**。

**regulator**：**`vmmc`**、**`vqmmc`** 对应 **IO 电平** 与 **1.8V 切换**；**OCR mask** 与 **硬件 LDO** 能力一致。

**与 UFS 共存**：部分平台 **SDHCI 与 UFS** 共享 **电源域** 或 **仲裁**，**休眠唤醒** 顺序需查 **PM 文档**。

## 架构图（ASCII）

```
 sdhci-msm (example)
    |-- clocks (gcc)
    |-- pinctrl (TLMM)
    |-- vmmc / vqmmc
    |-- DLL / phy regs (SoC specific)
    v
  mmcblk0
```

## 代码示例（DTS 片段示意）

```dts
&sdhc_2 {
    bus-width = <8>;
    non-removable;
    mmc-ddr-1_8v;
    /* vmmc-supply = <&pm8953_l5>; 示例占位 */
};
```

## 命令示例

```bash
dmesg | grep -i sdhc
dmesg | grep -i mmc
```

## 实用技巧

- **对照参考机 BSP**：**同一 SoC 不同 PCB** 主要差在 **pinctrl 与供电**。
- **抓取 EXT_CSD**：确认 **器件版本** 与 **模式协商** 是否达到 **HS400**。
- **热插拔 SD 卡槽**：若与 **eMMC 控制器复用 IP**，勿混淆 **DTS 节点**。

## 小结

**Qualcomm eMMC** BringUp **以 DTS + 供电 + tuning 三角** 为主。遇到 **疑难 SI** 问题时，**示波器 + 参考板** 比 **盲目改驱动** 更高效。
