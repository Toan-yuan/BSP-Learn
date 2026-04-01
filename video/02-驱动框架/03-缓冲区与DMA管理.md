# 缓冲区与 DMA 管理

## 1. videobuf2 在编解码中的角色

**videobuf2（vb2）** 是 V4L2 的缓冲区抽象层，管理 **分配、映射、排队、同步**。M2M 设备上存在 **两个 `vb2_queue`**，分别绑定 OUTPUT 与 CAPTURE。驱动实现 **`struct vb2_ops`**：

- **`queue_setup`**：根据格式与 buffer 数量计算 **plane size、buffer 数量上限**。  
- **`buf_prepare`**：在 QBUF 时检查 **payload 长度、偏移**，解码侧可在此做 **cache flush**（写码流后）。  
- **`buf_queue`**：buffer 进入驱动队列，最终调用 **`v4l2_m2m_buf_queue`**。  
- **`wait_prepare/finish`**：与 `mmap` 锁相关，避免死锁。

## 2. 内存类型：MMAP / USERPTR / DMABUF

| 类型 | 含义 | 典型场景 |
|------|------|----------|
| **V4L2_MEMORY_MMAP** | 内核分配，用户 `mmap` 映射 | 默认、简单 |
| **V4L2_MEMORY_USERPTR** | 用户态指针，驱动 pin 或 copy | 特殊框架 |
| **V4L2_MEMORY_DMABUF** | fd 来自 dma-buf | **零拷贝** Pipeline |

编解码 **输出到显示** 或 **Camera 直接进编码器** 时，**DMABUF** 最关键：同一物理页多个 fd 引用。

## 3. DMA-BUF 零拷贝共享

**dma-buf** 由 **exporter**（如 V4L2、DRM、ION heap）创建，**importer** 通过 **`dma_buf_attach` + `dma_buf_map_attachment`** 获得 **SG 表或连续 IOVA**。V4L2 侧通过 **`VIDIOC_EXPBUF`** 导出已排队 buffer 的 fd，或 **`QBUF`** 时传入 importer 的 fd。

与 **DRM/GBM** 配合时：解码器 CAPTURE → **导出 dmabuf** → **EGLImage/KHR_stream** 或 **Wayland** 直接扫描出屏。

## 4. CMA 与连续内存

部分 VPU 的 **FW DMA** 或 **旧版 IP** 需要 **物理连续** 内存。内核 **CMA（Contiguous Memory Allocator）** 在启动时预留一块 **连续区域**，供 **dma_alloc_coherent** 或 **vb2 dma-contig** 使用。设备树常见：

```dts
reserved-memory {
    #address-cells = <2>;
    #size-cells = <2>;
    ranges;
    vpu_cma: vpu-cma {
        compatible = "shared-dma-pool";
        reusable;
        size = <0x0 0x10000000>;
        linux,cma-default;
    };
};
```

若 CMA 过小，高分辨率多缓冲会出现 **`alloc failed`** 或 `vb2` 报错。

## 5. ION 与 dma-heap（Android）

**ION** 是 Android 历史堆分配器；新内核趋向 **dma-heap**（`/dev/dma_heap/system`、`cma` 等）。应用通过 **AHardwareBuffer** 间接拿到 **dma-buf fd**，再交给 **Codec2/Surface**。主线 Linux 编解码 BringUp 更常直接 **v4l2 dmabuf**。

## 6. Scatter-Gather DMA

现代 **IOMMU** 下，buffer 可 **物理不连续**、**IOVA 连续**。驱动使用 **`dma_map_sg`** 映射 scatterlist。vb2 的 **dma-sg** 队列模型与此对应。需确认 VPU 是否支持 **全 SG** 或仅 **线性区域**（读 TRM）。

## 7. 缓冲区生命周期

1. **REQBUFS** 分配 → `mmap` 或 `dmabuf` 导入。  
2. **QBUF** 交给驱动 → 进入 **driver 队列**。  
3. **硬件完成** → `vb2_buffer_done` → **DONE** 队列。  
4. **DQBUF** 用户取走 → 再次 QBUF 复用。

**STREAMOFF** 须 **回收所有 buffer**，驱动 `stop_streaming` 中 **`vb2_wait_for_all_buffers`** 避免 UAF。

## 8. 多平面缓冲区（MPLANE）

NV12 等可描述为 **两个 plane**（Y 与 UV）。API 使用 **`VIDIOC_QUERYBUF`** 的 `_MPLANE` 变体、`v4l2_plane` 数组。驱动中 **`bytesused[0/1]`** 需分别填写。零拷贝路径上 **两 plane 可同一 dmabuf 不同 offset** 或 **两个 fd**（依实现）。

示例（v4l2-ctl）：

```bash
v4l2-ctl -d /dev/video10 --set-fmt-video=width=1920,height=1080,pixelformat=NV12 \
  --set-fmt-video-out=width=1920,height=1080,pixelformat=H264
```

## 9. Cache 一致性

CPU 写入 **码流缓冲** 后，若设备无 **IO 一致性**，需在 **`buf_prepare` 或 `prepare_streaming`** 中 **`dma_sync_single_for_device`**。解码 **CAPTURE** 完成后 **`dma_sync_single_for_cpu`** 再读像素。ARM64 SoC 上 **non-coherent** 路径尤其要注意。

## 10. 页大小与 hugepage

**4K/16K 页** 影响 **TLB** 与 **scatter 数量**；部分 **NPU/VPU** 测试 **hugepage** 分配降低 **页表开销**，需 **驱动支持**。

## 11. 调试：dma_buf 列表

```bash
ls -l /sys/kernel/debug/dma_buf
```

（内核配置 **`CONFIG_DEBUG_FS`**）可查看 **泄漏** 倾向。

## 12. 自测题

- USERPTR 模式在 **安全** 上相对 DMABUF 有何劣势？  
- 多 plane 下 **单 fd** 与 **双 fd** 对 **Importer** 实现各有什么要求？

---

缓冲区与 DMA 是花屏、卡顿、SIGBUS 的高发区；BringUp 时优先确认 **CMA/IOMMU/MPLANE** 与 **cache 操作** 是否与设计一致。
