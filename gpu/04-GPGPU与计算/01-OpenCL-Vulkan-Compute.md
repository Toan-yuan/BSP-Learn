# OpenCL、Vulkan Compute 与通用计算

## 概述

**GPGPU**（General-Purpose computing on GPU）利用 **着色器** **核心** **执行** **非图形** **负载**。**OpenCL** 提供 **跨厂商** **C** **语言** **内核** **模型**；**Vulkan** **compute** **管线** 以 **SPIR-V** **为** **IR**，与 **图形** **共享** **队列** 与 **同步** **原语**。**嵌入式** **场景** 中 **CV**、**图像** **滤波**、**物理** **模拟** 常 **落地** **在** **compute** **或** **fragment** **路径**；**选型** **需** **权衡** **驱动** **成熟度**、**功耗** 与 **内存** **带宽**。

## 核心概念

### OpenCL 运行时

**ICD** **加载** **厂商** **或** **PoCL** **等** **实现**。**Buffer**、**Image**、**Kernel**、**NDRange** **构成** **基本** **API**。**与** **EGL** **共存** **时** **注意** **同一** **设备** **多** **上下文** **竞争**。

### Vulkan Compute

**VkPipeline** **仅** **含** **compute** **stage**。**descriptor set** **绑定** **SSBO**、**UBO**、**storage image**。**workgroup** **大小** **受** **硬件** **限制** **查询**。**subgroup** **操作** **需** **扩展** **支持**。

### 与图形互操作

**同一** **queue** **交错** **graphics** **与** **compute** **需** **pipeline barrier** **或** **event**。**不同** **queue** **用** **semaphore**。**dma-buf** **可** **在** **Camera** **与** **GPU** **compute** **间** **共享** **YUV** **平面**。

## 架构图（ASCII）

```
        +------------------+
        |   Application    |
        +--------+---------+
                 |
     +-----------+-----------+
     v                       v
+----+-----+           +------+------+
| OpenCL   |           | Vulkan      |
| API      |           | vkCmdDispatch|
+----+-----+           +------+------+
     |                       |
     +-----------+-----------+
                 v
          +------+------+
          | DRM / Mesa  |
          +------+------+
                 v
            [ GPU CUs ]
```

## 代码示例（Vulkan compute 伪代码）

```c
vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, compute_pipeline);
vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &desc_set, 0, NULL);
vkCmdDispatch(cmd, group_count_x, group_count_y, group_count_z);
```

## 命令示例

```bash
clinfo 2>/dev/null | head -40
```

## 实用技巧

- **首次** **dispatch** **慢** **排查** **pipeline** **cache** **与** **shader** **编译** **缓存**。  
- **local memory** **超** **限** **在** **部分** **驱动** **上** **返回** **成功** **但** **内核** **异常**；**务必** **查询** **limit**。  
- **Android** **上** **OpenCL** **非** **所有** **机型** **启用**；**Vulkan** **compute** **更** **通用**。

### 功耗与温升

**持续** **满载** **compute** **易** **触发** **thermal** **throttling**；**与** **CPU** **big.LITTLE** **策略** **协同** **测试** **整机** **场景**。

### NPU 分流

**矩阵** **乘** **密集** **算子** **可** **评估** **NPU** **Delegate**；**混合** **流水线** **注意** **格式** **转换** **成本**。

---

**关键术语：** **GPGPU**、**OpenCL**、**Vulkan Compute**、**NDRange**、**workgroup**、**SSBO**、**SPIR-V**、**ICD**。
