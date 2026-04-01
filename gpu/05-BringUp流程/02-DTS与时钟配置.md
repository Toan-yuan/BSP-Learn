# DTS 与时钟配置

## 概述

**Device Tree** 描述 **GPU** **硬件** **连接**：**reg**、**interrupts**、**clocks**、**clock-names**、**resets**、**power-domains**、**iommus**、**interconnects**。**时钟** **频率**、**parent** **选择** **与** **gate** **顺序** **错误** **是** **BringUp** **最高** **频** **问题** **之一**。**OPP** **表** **定义** **可用** **频** **点**；**interconnect** **节点** **用于** **带宽** **投票**。**本文** **强调** **与** **GPU** **驱动** **probe** **路径** **强** **相关** **的** **检查** **项**。

## 核心概念

### clocks 与 phandle

**GPU** **常** **需** **多路** **时钟**：**核心**、**总线**、**shader**（**因** **IP** **而异**）。**clock-names** **与** **驱动** **devm_clk_get** **字符串** **严格** **一致**。**assigned-clocks** **可** **在** **DTS** **固定** **boot** **频** **便于** **早期** **调试**。

### power-domains

**PMIC** **或** **SCMI** **提供** **power** **domain**。**上电** **顺序** **由** **内核** **genpd** **与** **驱动** **runtime PM** **协同**。**状态** **卡住** **在** **OFF** **时** **寄存器** **读** **为** **全** **FF** **或** **bus** **fault**。

### IOMMU 与 sid

**iommus** **属性** **绑定** **SMMU** **stream ID**。**错误** **SID** **导致** **IOMMU** **fault** **storm**。**FW** **若** **绕过** **IOMMU** **需** **单独** **评估** **安全** **策略**。

## 架构图（ASCII）

```
  DTS (gpu node)
      |
 +----+------------------+
 | reg / interrupts      |
 | clocks / resets       |
 | power-domains         |
 | iommus / interconnect |
 +-----------+-----------+
             v
      [ clk / genpd / smmu ]
```

## 代码示例（设备树片段）

```dts
gpu@de000000 {
	compatible = "vendor,gpu-model";
	reg = <0x0 0xde000000 0x0 0x8000>;
	interrupts = <GIC_SPI 70 IRQ_TYPE_LEVEL_HIGH>;
	clocks = <&ccu CLK_GPU_CORE>, <&ccu CLK_GPU_AXI>;
	clock-names = "core", "bus";
	resets = <&ccu RST_GPU>;
	power-domains = <&pd_gpu>;
	iommus = <&smmu 0x34>;
	interconnects = <&noc MASTER_GPU &noc SLAVE_DDR>;
};
```

## 命令示例

```bash
# 查看时钟是否 enable（路径因内核版本而异）
ls /sys/kernel/debug/clk 2>/dev/null | grep -i gpu
```

## 实用技巧

- **对比** **参考** **板** **DTS** **diff**，**逐项** **合并** **勿** **批量** **复制** **遗漏** **属性**。  
- **第一次** **上电** **可** **临时** **注释** **interconnect** **属性** **隔离** **问题**（**若** **驱动** **允许** **optional**）。  
- **测量** **芯片** **脚** **上** **时钟** **是否** **起振**，**排除** **软件** **配置** **错误**。

### OPP 与 devfreq

**GPU** **devfreq** **依赖** **OPP** **表** **合法** **性**。**电压** **缺** **失** **或** **重复** **频** **点** **会** **导致** **注册** **失败** **静默** **或** **打印** **警告**。

### 复位时序

**某些** **IP** **要求** **先** **assert** **reset** **再** **调** **时钟**；**查阅** **TRM** **复位** **章节** **勿** **凭** **经验**。

---

**关键术语：** **DTS**、**clocks**、**power-domains**、**OPP**、**interconnect**、**IOMMU**、**genpd**、**reset**。
