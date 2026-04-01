# Mesa 与用户态驱动

## 概述

**Mesa** 是开源 **3D** **图形栈** 的核心实现，提供 **OpenGL**、**OpenGL ES**、**Vulkan**、**EGL** 等 **API**。**Gallium** 将 **状态机式** **GL** 映射到 **TGSI** 或 **NIR** **中间表示**，再由 **各厂商** **驱动** 后端 **翻译** 为 **硬件** **ISA**。**Vulkan** **驱动** 则多采用 **直接** **提交** **模型**（**ANV**、**RADV**、**Turnip**、**Freedreno** 等）。**嵌入式** 产品常携带 **vendor** **闭源** **用户态**，但 **内核 DRM** 接口仍应尽量遵循 **主线** **语义**，以便 **调试工具** 与 **合规** **审计**。

## 核心概念

### NIR 与着色器编译

**NIR**（New Intermediate Representation）承载 **优化**、**lower**、**specialize** 与 **后端** **codegen**。**shader** **缓存**（**disk cache**）显著影响 **冷启动**；**OTA** 后首次 **启动** **卡顿** 常与此相关。**Vulkan** **SPIR-V** 经 **spirv_to_nir** 进入 **同一** **管线**。

### winsys 与 buffer 共享

**winsys** 层负责与 **内核** **对话**：**GEM handle**、**dma-buf**、**explicit sync**。**GBM**（Generic Buffer Management）为 **Wayland**、**EGL** **平台** 提供 **分配** **接口**。**Android** 则走 **Gralloc4** **metadata** 与 **mapper**。

### Turnip / Freedreno 等 SoC 后端

**Qualcomm** **Adreno** 在 **Mesa** 中由 **Freedreno**（**GL**）与 **Turnip**（**VK**）覆盖。**ARM Mali** 有 **Panfrost**（**Midgard/Bifrost**）与 **Asahi** **无关**。**Broadcom** **v3d** 用于 **树莓派**。选择 **后端** **名称** 与 **版本** 需与 **内核** **驱动** **feature** **位** 对齐。

## 架构图（ASCII）

```
 App (GL/Vulkan)
       |
       v
 +-----+------+
 |   Mesa     |
 | API + state|
 +-----+------+
       |
 +-----v------+      ioctl / prime fd
 | winsys     | <-------------------> DRM (kernel)
 +-----+------+
       |
 +-----v------+
 | GPU backend|
 | codegen/IB |
 +------------+
```

## 代码示例（环境变量）

```bash
export MESA_LOADER_DRIVER_OVERRIDE=zink   # 强制加载指定驱动（调试用）
export TU_DEBUG=noconform                 # Turnip 调试开关示例
export FD_MESA_DEBUG=submit               # Freedreno 提交日志
```

## 命令示例

```bash
glxinfo -B 2>/dev/null | head
vulkaninfo --summary 2>/dev/null | head -40
```

## 实用技巧

- **渲染错误** 优先用 **MESA_DEBUG=info** 或 **各后端** **专用** **DEBUG** **位** 定位 **是** **编译** **问题** 还是 **提交** **问题**。  
- **版本** **错配**（**Mesa** 新、**内核** 旧）会导致 **ioctl** **EINVAL**；保持 **BSP** **发布** **矩阵** **一致**。  
- **CI** 中对 **shader-db** **或** **vkpipeline** **缓存** **命中率** **做** **统计**，可 **预防** **性能** **回归**。

### 与闭源栈对比

闭源 **GL/VK** **驱动** 可能绕过 **部分** **标准** **ioctl**，改用 **私有** **通道**；**抓取** **帧** 时 **工具链** 需 **厂商** **版本**。**开源** **栈** 更利于 **长期** **维护** 与 **安全** **审查**。

### 典型联调流程

1. **确认** **/dev/dri/renderD*** **权限** 与 **selinux** **标签**。  
2. **kmscube** / **glmark2** **验证** **基础** **渲染**。  
3. **RenderDoc** **抓帧** **分析** **barrier** 与 **pipeline** **状态**。  
4. **内核** **侧** **trace** **drm** **sched** **事件** **对照** **用户态** **submission** **时间线**。

---

**关键术语：** **Mesa**、**NIR**、**Gallium**、**winsys**、**GBM**、**SPIR-V**、**Turnip**、**Freedreno**、**Vulkan ICD**。
