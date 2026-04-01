# GPU 调试工具

## 概述

**GPU** **调试** **工具** **分** **内核** **侧** **与** **用户态** **侧**。**debugfs**、**sysfs**、**ftrace**、**tracepoints** **用于** **观察** **驱动** **状态** **与** **时序**。**RenderDoc**、**apitrace**、**gfxreconstruct** **用于** **API** **级** **抓帧**。**厂商** **profiler** **提供** **计数器** **与** **流水线** **stall** **信息**。**嵌入式** **环境** **常** **受** **存储** **与** **权限** **限制**，**需** **提前** **规划** **可** **交付** **工具** **集**。

## 核心概念

### debugfs / sysfs

**DRM** **子系统** **在** **/sys/kernel/debug/dri/** **下** **暴露** **clients**、**state**、**驱动** **自定义** **文件**。**cat** **前** **确认** **挂载** **debugfs**。**生产** **镜像** **可能** **关闭** **debug**，**需** **工程** **版** **内核**。

### Ftrace 与 tracepoints

**drm:drm_vblank_event**、**scheduler** **相关** **事件** **可** **拼接** **帧** **节奏**。**function_graph** **慎用** **于** **热路径** **开销** **大**。

### 抓帧工具

**RenderDoc** **支持** **Vulkan** / **GLES**（**视** **驱动**）。**Android** **上** **需** **调试** **构建** **或** **厂商** **开关**。**apitrace** **记录** **GL** **调用** **序列** **可** **回放** **复现**。

## 架构图（ASCII）

```
 +----------+     +-----------+     +--------------+
 | RenderDoc|     | debugfs   |     | vendor GPU   |
 | API trace|     | DRM state |     | profiler     |
 +-----+----+     +-----+-----+     +------+-------+
       |                |                  |
       +----------------+------------------+
                        v
                 [ 交叉验证结论 ]
```

## 代码示例（启用 trace）

```bash
mount -t debugfs none /sys/kernel/debug
echo 1 > /sys/kernel/debug/tracing/events/drm/enable
```

## 命令示例

```bash
cat /sys/kernel/debug/dri/0/name
renderdoccmd capture # 视平台安装情况而定
```

## 实用技巧

- **先** **用** **最小** **用例** **缩小** **抓** **帧** **范围**，**再** **上** **完整** **应用**。  
- **内核** **与用户态** **时间线** **对齐** **用** **BOOTTIME** **或** **同一** **触发** **GPIO**。  
- **保存** **缺陷** **现场** **完整** **包**：**dmesg**、**gpu** **state**、**应用** **版本**、**抓** **帧** **文件**。

### Android 特有条目

**dumpsys SurfaceFlinger**、**dumpsys gfxinfo** **辅助** **看** **合成** **与** **jank**。**bugreport** **体积** **大** **按需** **裁剪**。

### 安全与合规

**抓** **帧** **可能** **含** **用户** **隐私**；**内部** **流转** **需** **脱敏** **与** **访问** **控制**。

---

**关键术语：** **debugfs**、**ftrace**、**tracepoint**、**RenderDoc**、**apitrace**、**profiler**、**DRM state**。
