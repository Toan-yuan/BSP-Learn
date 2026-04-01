# DRM GPU 驱动框架

## 概述

**Linux DRM**（Direct Rendering Manager）是内核中统一管理 **GPU** 与 **KMS** 的子系统。**drm_device** 代表一张 **逻辑** **显卡**；**drm_driver** 注册 **特性**（**DRIVER_GEM**、**DRIVER_MODESET**、**DRIVER_RENDER** 等）、**ioctl** 表、**GEM** **回调** 与 **prime** **导入导出**。**嵌入式 SoC** 常见 **单芯片** **集成 GPU**，驱动多为 **platform_driver**，与 **时钟**、**电源域**、**复位**、**IOMMU** 强绑定。理解 **file_operations** 与 **drm_ioctl** 分发，是阅读 **Freedreno**、**Panfrost**、**v3d** 等开源驱动的基础。

## 核心概念

### drm_device 生命周期

**devm_drm_dev_alloc** 或 **drm_dev_alloc** 分配 **私有结构** 内嵌 **drm_device**。**drm_dev_register** 创建设备节点 **/dev/dri/cardN** 与 **renderDN**。**drm_dev_unregister** 与 **drm_dev_put** 成对释放。热插拔在 **SoC** 上不常见，但 **GPU** **复位** 与 **subsystem** **重启** 路径需避免 **UAF**。

### ioctl 与 UAPI

用户态通过 **libdrm** 封装调用 **DRM_IOCTL_***。**标准 ioctl** 包括 **GEM** **创建**、**prime** **fd** **导入导出**、**syncobj**、**sched** 相关扩展。**厂商私有 ioctl** 应谨慎设计 **版本** 与 **结构体** **布局**，避免破坏 **ABI**。**DRM_CAP** 查询告知 **Mesa** 是否支持 **特定** **特性**。

### KMS 与 render 分离

仅 **3D** **能力** 时可注册 **DRIVER_RENDER**；带 **显示** 则叠加 **DRIVER_MODESET**。**drm_client**、**fbdev** **兼容**、**simpledrm** 等 helper 可加速 **最小** **可启动** **系统**。**Atomic** **KMS** 是现代 **主线** **默认** **路径**。

## 架构图（ASCII）

```
  userspace                kernel (DRM)
 +---------+             +---------------------------+
 | libdrm  |-- ioctl --> | drm_ioctl()               |
 | Mesa    |             |   +-> drm_gem_*             |
 +---------+             |   +-> drm_mode_* (KMS)      |
                         |   +-> driver private      |
                         +------------+--------------+
                                      |
                         +------------v--------------+
                         | drm_driver / drm_device   |
                         |  GEM / KMS / IRQ / PM     |
                         +------------+--------------+
                                      |
                         +------------v--------------+
                         | SoC GPU IP + clocks + IOMMU|
                         +---------------------------+
```

## 代码示例（drm_driver 骨架）

```c
static struct drm_driver mygpu_driver = {
	.driver_features = DRIVER_GEM | DRIVER_RENDER | DRIVER_MODESET,
	.open = drm_helper_open,
	.fops = &mygpu_fops,
	.name = "mygpu",
	.desc = "My SoC GPU",
	.major = 1,
	.minor = 0,
	.ioctls = mygpu_ioctls,
	.num_ioctls = ARRAY_SIZE(mygpu_ioctls),
};
```

## 命令示例

```bash
# 查看 DRM 节点与 client
ls -l /dev/dri/
cat /sys/kernel/debug/dri/0/clients 2>/dev/null
```

## 实用技巧

- **BringUp** 阶段先用 **dumb buffer** + **最小 KMS**（若适用）验证 **GEM** **路径**，再接入 **复杂** **submit**。  
- **debugfs** 下 **clients**、**gem_names**（若实现）可快速判断 **泄漏** **handle**。  
- 对照 **内核** **版本** 阅读 **drm-misc** **changelog**，**ioctl** **编号** 与 **struct** **扩展** 常以 **EXT** **链** 追加。

### 与 Mesa 的衔接

**Mesa** 通过 **loader** 打开 **render** 节点，查询 **DRM_VERSION** 与 **cap**，选择 **Vulkan** **ICD** 或 **GL** **驱动**。内核 **驱动** **name** 与 **mesa** **pci id** **table** 或 **kernel** **模块** **别名** 需一致。**固件** **路径** 与 **CONFIG_FW_LOADER** 影响 **首帧** **时间**。

### 常见陷阱

未正确实现 **dma_fence** **信号** 会导致 **用户态** **死锁** 在 **eglSwapBuffers**。**GPU hang** 后未 **scheduler** **恢复** 会使 **后续** **submit** **永久** **失败**。**IOMMU** **fault** 若仅 **打印** 不 **上报** **fault** **cookie**，**调试** **地址** **非常困难**。

---

**关键术语：** **DRM**、**drm_device**、**drm_driver**、**ioctl**、**render node**、**KMS**、**GEM**、**dma_fence**。
