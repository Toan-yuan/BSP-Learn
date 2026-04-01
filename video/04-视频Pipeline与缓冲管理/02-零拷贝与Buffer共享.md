# 零拷贝与 Buffer 共享

## 1. 为什么需要零拷贝

1080p NV12 约 **3 MB/帧**，60fps 时 **~180 MB/s** 纯复制即占满内存带宽并消耗 CPU。Camera → Codec → Display 全链路使用 **同一 dma-buf** 可显著降低延迟与功耗。

## 2. dma-buf fd 传递

基本步骤：

1. **Exporter**（如 V4L2 CAPTURE）`VIDIOC_EXPBUF` 得到 **fd**。  
2. 将 fd 交给 **Importer**（DRM、另一个 V4L2 队列）作为 **`USERPTR`/`DMABUF` 模式 QBUF**。  
3. 双方通过 **dma_buf_attach** 共享 **物理页**。

注意 **读写方向**：解码 **输出** buffer 对显示为 **只读**，GPU 纹理绑定需 **IMPORT** 权限与 **format modifier** 对齐。

## 3. V4L2 DMABUF 模式

```c
struct v4l2_buffer buf = {
    .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
    .memory = V4L2_MEMORY_DMABUF,
    .m.planes[0].m.fd = dmabuf_fd,
    .length = 1,
};
ioctl(fd, VIDIOC_QBUF, &buf);
```

**plane 数** 与 **fd 个数**：NV12 可能 **单 fd 双 plane** 或 **双 fd**，取决于驱动实现。

## 4. GBM / EGL 与 DRM

Linux 图形栈：**GBM** 分配 **可扫描 buffer** → **EGLImage** 绑定为纹理 → **Wayland/X11** 合成。与 V4L2 结合时，常用 **drmPrime** 或 **EGL_EXT_image_dma_buf_import**。

示例（概念，非完整程序）：从解码器取 fd 后 `eglCreateImageKHR(... EGL_LINUX_DMA_BUF_EXT ...)`。

## 5. Android AHardwareBuffer / Gralloc

Android 上 **Codec2** 输出 **Image** 常基于 **Gralloc** buffer，底层仍是 **dma-buf**。**AHardwareBuffer_lock** 仅调试时用，生产路径用 **Surface** 与 **GPU** 直连。

## 6. ION / dma-heap

分配侧使用 **`/dev/dma_heap/cma`** 等拿到 fd，再导入 V4L2。与 **CMA 预留** 强相关；避免 **过大对齐** 导致碎片。

## 7. 用户态零拷贝播放（思路）

1. 解码器 **dmabuf 输出**（若驱动支持）。  
2. 将 fd 导入 **KMS plane** 或 **EGL**。  
3. 若驱动仅支持 MMAP，可在内核侧增加 **EXPBUF** 路径或 **DMABUF 导入** 支持。

ffmpeg 侧部分平台使用 **`hwaccel`** + **`drm_prime`**，需与内核能力匹配。

## 8. 常见坑

- **Stride 对齐**：Y/UV plane **bytesperline** 与 GPU 要求不一致导致 **绿条/花屏**。  
- **Cache 一致性**：CPU 不访问则不要 map 为 writable。  
- **Fence**：显示侧 **同步** 解码完成需 **dma-fence**（`V4L2_BUF_FLAG_USE_SYNC` 等相关扩展，依内核版本）。

## 9. EGL/Wayland 下的同步

零拷贝路径上，**解码完成** 与 **合成提交** 可能跨进程。**dma-fence**（`sync_file`）用于 **GPU 与 VPU** 之间显式同步。内核若支持 **`V4L2_BUF_FLAG_USE_SYNC`**（依版本），用户态应将 **fence fd** 与 buffer 关联，避免 **读到未完成帧** 出现 **撕裂**。

## 10. 权限与 SELinux

Android 上 **dmabuf fd** 传递受 **SELinux** 与 **跨进程权限** 约束；`EACCES` 不一定是驱动 bug。嵌入式 Linux 若启用 **LSM**，同样检查 **fd 是否可 dup 给另一进程**。

## 11. 性能测量

对比 **拷贝 vs 零拷贝**：用 **`perf stat -e ddr...`**（若平台支持 uncore）或简单 **`/proc/vmstat`**、`fps` 计数。预期 **零拷贝** 在 4K 下 **CPU 占用** 可下降 **数个百分点到更多**。

## 12. 自测题

- 同一 NV12 buffer，为何可能需要两个 dma-buf fd（或单 fd 双 plane）？  
- `VIDIOC_EXPBUF` 得到的 fd 应由谁关闭？关闭过早会发生什么？

---

零拷贝的关键是 **统一对齐的像素格式 + 正确的 fd 生命周期**；排障时优先 `v4l2-ctl --log-status` 与 **DRM debug**。
