# DTS 配置详解

## 1. VPU 设备节点骨架

```dts
vpu_dec: video-codec@ff9a0000 {
    compatible = "vendor,vpu-dec";
    reg = <0x0 0xff9a0000 0x0 0x10000>;
    interrupts = <GIC_SPI 99 IRQ_TYPE_LEVEL_HIGH>;
    interrupt-names = "vdpu", "vdpu_mmu";
    clocks = <&cru CLK_VPU_DEC>, <&cru CLK_VPU_DEC_BUS>;
    clock-names = "clk_core", "clk_bus";
    resets = <&cru SRST_VPU_DEC>;
    reset-names = "rst_core";
    power-domains = <&power PD_VPU>;
    iommus = <&vdec_mmu>;
    operating-points-v2 = <&vpu_opp_table>;
};
```

**compatible** 必须与驱动 `of_match_table` 一致，否则 **probe 不走**。

## 2. 时钟与电源域

- **多路时钟**：核心、总线、AXI 可能分离；漏配会导致 **读写超时** 或 **硬挂**。  
- **power-domains**：PMIC 供电；注意 **上电顺序** 与 **runtime PM** 是否已在驱动启用。

## 3. 中断

多中断时 **`interrupt-names`** 与驱动 **`platform_get_irq_byname`** 对应。若 DT 只写一个 IRQ 而硬件有两个，可能 **MMU fault 无处理**。

## 4. IOMMU

```dts
iommus = <&vdec_mmu>;
```

**mmu 设备** 需在 IOMMU 控制器下注册 **master port**。错误配置表现为 **解码启动即 fault** 或 **页表全 0**。调试：`/sys/kernel/debug/iommu/...`。

## 5. Reserved Memory

```dts
reserved-memory {
    vpu_region: vpu@10000000 {
        compatible = "shared-dma-pool";
        reg = <0x0 0x10000000 0x0 0x08000000>;
        no-map;
    };
};

&vpu_dec {
    memory-region = <&vpu_region>;
};
```

**no-map** 避免内核把该区域当通用 RAM。**CMA** 与 **专用 reserved** 二选一或并存策略依 BSP。

## 6. 编码器独立节点

解码与编码 **IP 独立** 时各有 **compatible** 与 **reg**；注意 **时钟树** 是否共享 PLL，避免 **同频争用**。

## 7. 验证 DT

```bash
dtc -I dtb -O dts /boot/dtb/xxx.dtb | less
```

启动后：

```bash
ls -l /sys/bus/platform/devices/*vpu*
cat /sys/kernel/debug/clk/clk_summary | grep -i vpu
```

## 8. pinctrl 与 GPIO 复位

少数 VPU 使用 **GPIO 硬复位** 引脚；需在 **`pinctrl`** 子节点声明 **default** 与 **sleep** 状态，并在驱动 **`probe`** 中 **`devm_pinctrl_get_select_default`**。

## 9. 热插拔与模块绑定

调试期使用 **`modprobe`** 反复加载时，注意 **DMA 池** 是否在 **`remove()`** 中释放；**DTS 不变** 也可能因 **泄漏** 导致第二次 **probe 失败**。

## 10. 自测题

- `memory-region` 与 `linux,cma` 同时存在时，驱动应如何选物理池？  
- 为何 IOMMU 节点错误有时表现为 **用户态 SIGBUS** 而非内核 panic？

---

DTS 的本质是把 **TRM 的 Chapter: Clock/Reset/Interrupt** 翻译成 **可绑定驱动** 的属性；任何一项拼写错误都会表现为 **silent failure** 或 **probe -ENOENT**。
