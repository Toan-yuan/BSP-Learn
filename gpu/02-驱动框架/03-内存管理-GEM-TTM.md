# 内存管理：GEM 与 TTM

## 概述

内核 **图形内存** 管理主要分为 **GEM**（Graphics Execution Manager）与 **TTM**（Translation Table Maps）两条脉络。**GEM** 以 **drm_gem_object** 为 **核心**，提供 **handle**、**引用计数**、**mmap**、**dma-buf** **导出**；**drm_gem_shmem_helper** 让 **集成 GPU** 快速获得 **页** **后端** **内存**。**TTM** 更面向 **离散 GPU** 的 **VRAM**、**GTT** 与 **页** **迁移**、**驱逐**。**SoC** **项目** 大量工作集中在 **GEM** + **CMA** + **dma-buf** + **fence** **协同**。

## 核心概念

### drm_gem_object 与 handle

用户态通过 **DRM_IOCTL_GEM_CREATE** 或 **dumb create** 获得 **handle**，**mmap** 需 **实现** **gem_mmap** 或 **shmem** **helper**。**handle** **关闭** **fd** **时** **自动** **解引**；**泄漏** **检测** 可借助 **debugfs**。

### dma-buf 与 prime

**drm_prime_handle_to_fd** / **fd_to_handle** 在 **进程** 间 **传递** **buffer**。**dma_buf_attach** 绑定 **设备** **DMA** **能力**。**dma_fence** 附加到 **reservation** **锁**，实现 **生产者** **消费者** **顺序**。**Android** **GraphicBuffer** **内核** **侧** 即 **dma-buf**。

### TTM 与 VRAM

**ttm_bo** 管理 **placement**（**VRAM**、**GTT**、**CPU**）。**fault** **处理** **页** **迁移**；**eviction** 在 **显存** **紧张** **时** **换出**。**嵌入式** **共享** **UMA** **架构** 往往 **不需要** **完整** **TTM**，但 **理解** **placement** **有助于** **读** **桌面** **驱动** **代码**。

## 架构图（ASCII）

```
  userspace handle                kernel
 +-------------+           +------------------+
 | GEM handle  | --------> | drm_gem_object   |
 +-------------+           |  - size          |
       |                   |  - filp refcount |
       | prime fd          +--------+---------+
       v                            |
 +-------------+           +--------v---------+
 | other       |  import   | dma-buf + fence  |
 | driver V4L2 | <-------->+  reservation     |
 +-------------+           +------------------+
```

## 代码示例（mmap 与导出概念）

```c
/* shmem 路径下常由 drm_gem_shmem_mmap 完成 */
static const struct drm_gem_object_funcs gem_ops = {
	.free = drm_gem_shmem_free,
	.export = drm_gem_shmem_export,
	.vm_ops = &drm_gem_shmem_vm_ops,
};
```

## 命令示例

```bash
# 查看 GEM 对象（依驱动实现 debugfs 条目而定）
grep -R . /sys/kernel/debug/dri/0/ 2>/dev/null | head
```

## 实用技巧

- **modifier** **不匹配** 时 **不要盲目** **memcpy** **大** **图**；优先 **GPU** **blit** 或 **固定** **统一** **格式**。  
- **cache** **一致性**：**CPU** **写**、**GPU** **读** 路径需 **flush** / **invalidate** 或使用 **WC** **映射**。  
- **多** **设备** **attach** **同一** **dma-buf** 时，注意 **exporter** **的** **alloc** **constraints**（**对齐**、**contiguous**）。

### CMA 与 ION/DMA_HEAP

**CMA** **预留** **区域** **大小** **不足** 会导致 **GEM** **alloc** **失败** 或 **频繁** **碎片**。**DMA_HEAP** 是新 **Android** **通用** **堆** **接口**，与 **drm** **prime** **可** **组合** **使用**。

### 调试清单

1. **dmesg** **是否** **有** **OOM** **或** **CMA** **失败**。  
2. **ION** / **heap** **统计** **cat** **节点**。  
3. **进程** **fd** **列表** **是否** **dma-buf** **泄漏**。  
4. **fence** **超时** **日志** **与** **GPU** **hang** **是否** **同源**。

---

**关键术语：** **GEM**、**drm_gem_object**、**dma-buf**、**prime**、**dma_fence**、**TTM**、**CMA**、**modifier**、**reservation**。
