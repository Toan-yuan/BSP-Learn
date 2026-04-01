# UFS 驱动框架（UFSHCD）

## 概述

Linux **UFS** 主机侧核心为 **`ufshcd`（UFS Host Controller Driver）**：向上注册 **SCSI Host**，向下操作 **主机控制器 MMIO**、**DMA**、**中断** 与 **UIC 层**。平台相关部分常由 **`ufshcd-pltfrm`** 或 SoC 厂商驱动补充 **时钟、复位、PHY、电压**。本章梳理 **数据结构**、**probe 流程** 与 **variant_ops** 扩展点，并与本目录 **`04-ufs_driver_template.c`** 模板对应。

## 核心概念

**struct ufs_hba**：描述 **主机全局状态**：**寄存器基址**、**命令列表/UCD**、**活动请求表**、**链路状态**、**电源模式**、**clk scaling** 配置等。**`priv`** 指向 **平台私有数据**。

**UCD / UTRD / UPIU**：**命令描述符** 与 **传输请求描述符** 在内存中布局，由 **主机 DMA** 读取。**UPIU** 为 **协议数据单元**，承载 **命令/数据/响应**。

**SCSI 绑定**：**ufshcd** 在 **`scsi_add_host`** 后启动 **设备扫描**，**UFS 器件** 表现为 **scsi_device**，块层生成 **`sdX`**。**错误处理** 走 **SCSI eh（error handler）** 与 **`ufshcd_eh`** 协同路径。

**ufs_hba_variant_ops**：平台差异化入口：**`setup_clocks`**、**`link_startup_notify`**、**`hce_enable_notify`**、**`pwr_change_notify`**、**`clk_scale_notify`**、**`suspend/resume`** 等。模板文件演示如何 **填充该结构体** 并在 **probe** 中 **绑定**。

**PHY 与 UIC**：**M-PHY** 初始化常由 **独立 PHY 子系统驱动** 完成；**ufshcd** 通过 **`phy_init/phy_power_on`** 或 SoC 定制 **回调** 串起时序。

## 架构图（ASCII）

```
 scsi_mid_layer
      |
      v
 +----+-----+
 | ufshcd   |  scsi_host_template, queuecommand
 +----+-----+
      | MMIO / DMA
 +----+-----+
 | SoC HCI  |  + optional PHY driver
 +----------+
```

## 代码示例（variant_ops 指针表）

```c
static const struct ufs_hba_variant_ops ufs_hba_vendor_vops = {
	.name = "vendor-so",
	.init = vendor_ufs_init,
	.setup_clocks = vendor_setup_clks,
	.link_startup_notify = vendor_link_startup_notify,
	.hce_enable_notify = vendor_hce_enable_notify,
	.pwr_change_notify = vendor_pwr_change_notify,
	.clk_scale_notify = vendor_clk_scale_notify,
	.suspend = vendor_suspend,
	.resume = vendor_resume,
};
```

## 命令示例

```bash
# 模块参数（若编译为模块，视 Kconfig 而定）
modinfo ufshcd

# 查看 scsi host 与块设备映射
lsscsi -g
```

## 实用技巧

- **寄存器 dump**：厂商平台常在 **err_handler** 中打印 **HCI/UFSMMIO** 关键寄存器，建议 **保留一次正常启动基线**。
- **IOMMU/SMMU**：**UFS DMA** 若未正确 **映射**，表现为 **命令超时** 或 **ADMA 错误**。
- **与 mmc 共存**：同芯片 **eMMC+UFS** 注意 **供电域** 与 **时钟树** 文档，避免 **probe 顺序** 导致的 **资源争用**。

## 与模板代码的对应关系

阅读 **`04-ufs_driver_template.c`** 时，可将下列符号与内核 **`drivers/scsi/ufs/ufshcd.c`** 对照：**`ufs_hba_variant_ops`** 各回调触发点；**`link_startup_notify`** 在 **链路训练** 前后如何插入 **DME 属性**；**`clk_scale_notify`** 如何与 ** sysfs 性能模式** 或 **devfreq** 策略联动。模板使用 **`#if 0` 占位 `ufshcd.h`**，便于在 **非内核树环境** 浏览；合入时务必 **删除占位** 并 **接入真实 probe 流程**。

## 小结

**UFSHCD** 是 **SCSI 与 SoC HCI** 的桥梁。**variant_ops** 是 BringUp **最常改** 的面；结合 **模板 .c** 对照 **`drivers/scsi/ufs/ufshcd.c`** 阅读，可快速建立 **修改敏感点** 清单。
