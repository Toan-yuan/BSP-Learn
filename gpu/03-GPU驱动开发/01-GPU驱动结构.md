# GPU 驱动结构

## 概述

**SoC GPU** **内核驱动** 通常以 **platform_driver** 注册，**probe** 阶段完成 **资源** **映射**、**时钟**、**复位**、**IRQ**、**IOMMU**、**固件** **加载** 与 **drm_dev_register**。**私有结构** 常内嵌 **drm_device**，并挂接 **GEM**、**scheduler**、**debugfs**。**UAPI** 设计需兼顾 **Mesa** **既有** **ioctl** **习惯** 与 **厂商** **硬件** **数据包** **格式**。阅读本库 **04-gpu_driver_template.c** 可对 **最小** **闭环** **建立** **直观** **认识**。

## 核心概念

### probe 顺序建议

1. **of_match** / **ACPI** **匹配**。  
2. **devm_platform_ioremap_resource** **映射** **寄存器**。  
3. **platform_get_irq** + **devm_request_threaded_irq**（视 **IP** **要求**）。  
4. **devm_clk_get**、**reset_control_reset**。  
5. **dma_set_mask_and_coherent**。  
6. **request_firmware** **加载** **微码**。  
7. **drm_dev_register**。  

**错误处理** 应 **逆序** **释放** **已** **申请** **资源**；**devm_*** **简化** **大部分** **清理**。

### drm_driver 特性位

**DRIVER_GEM** **必备**；**DRIVER_RENDER** **导出** **render** **节点**；**DRIVER_MODESET** **启用** **KMS**。**DRIVER_SYNCOBJ** 等 **扩展** **随** **内核** **版本** **演进**。**num_ioctls** 与 **ioctls[]** **必须** **一致**。

### 文件操作与 mmap

**drm_ioctl**、**drm_gem_mmap** 为 **常用** **fops** **入口**。**compat_ioctl** 在 **32** **位** **用户态** **仍需** **测试**。

## 架构图（ASCII）

```
 platform_device
        |
        v
 +--------------+
 | probe()      |
 |  regs/clk/irq|
 |  fw + drm_reg|
 +------+-------+
        |
        v
 +--------------+       +---------------+
 | drm_device   |<----->| Mesa / libdrm |
 | + GEM        |       +---------------+
 | + sched(opt) |
 | + debugfs    |
 +--------------+
```

## 代码示例（私有结构）

```c
struct mygpu_gpu {
	struct drm_device drm;
	void __iomem *regs;
	struct drm_gpu_scheduler sched;
	struct work_struct recover_work;
};
#define to_mygpu(p) container_of(p, struct mygpu_gpu, drm)
```

## 命令示例

```bash
modinfo gpu_template 2>/dev/null || true
dmesg | grep -i "drm\|gpu" | tail -30
```

## 实用技巧

- **probe** **分阶段** **打印** **里程碑**，**定位** **卡死** **在** **fw** **还是** **drm_register**。  
- **IRQ** **线程化** 可降低 **硬** **中断** **耗时**，但 **注意** **与** **atomic** **上下文** **互斥**。  
- **将** **寄存器** **dump** **封装** **debugfs**，**现场** **抓取** **比** **手工** **devmem** **安全**。

### 与设备树协作

**power-domains**、**clocks**、**resets** **缺失** **常** **表现为** **间歇** **hang** 或 **极低** **算力**。**interconnect** **节点** **影响** **带宽** **投票**，**Android** **上** **与** **perf** **profile** **强** **相关**。

### 模块参数与调试

**模块** **参数** **控制** **firmware** **路径**、**超时** **门限**、**disable** **某些** **power** **优化**，便于 **A/B** **对比**。**勿** **在** **量产** **默认** **开启** **过量** **日志**。

---

**关键术语：** **platform_driver**、**probe**、**drm_device**、**drm_driver**、**GEM**、**fops**、**固件**、**IOMMU**。
