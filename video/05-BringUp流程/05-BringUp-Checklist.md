# BringUp Checklist

## A. 文档与计划

- [ ] TRM 摘录：基址、IRQ、时钟、电源域、IOMMU、固件名  
- [ ] 目标标准与最大规格（分辨率/帧率/Profile）书面确认  
- [ ] 参考 DTS 与 upstream 驱动路径已记录  

## B. 设备树

- [ ] `compatible` 与驱动匹配  
- [ ] `reg` 范围覆盖全部寄存器块  
- [ ] `interrupts` 与 `interrupt-names` 完整  
- [ ] `clocks` / `resets` / `power-domains` 无拼写错误  
- [ ] `iommus` 与 master 绑定正确  
- [ ] `memory-region` 或 CMA 大小 ≥ 计算值  
- [ ] `dtb` 编译无 warning，`fdtget` 抽查关键属性  

## C. 内核配置

- [ ] `CONFIG_VIDEO_xxx` 对应驱动 = m/y  
- [ ] `CONFIG_CMA` / 大小  
- [ ] `CONFIG_DMABUF` / `CONFIG_SYNC_FILE`（若需 fence）  
- [ ] 固件加载 `CONFIG_FW_LOADER`  
- [ ] `CONFIG_V4L2_FWNODE`（若使用 fwnode 连接）  

## D. 文件系统

- [ ] 固件文件部署到 `/lib/firmware/...`  
- [ ] udev 规则（若多 `/dev/video` 需固定 symlink）  

## E. 驱动行为

- [ ] `probe` 成功，`dmesg` 无 ERR  
- [ ] `/dev/video*` 与 `media0` 存在  
- [ ] `media-ctl -p` 拓扑合理  
- [ ] `v4l2-ctl --all` 默认格式合法  
- [ ] `v4l2-compliance` 关键项通过  

## F. 功能

- [ ] H.264 1080p 解码  
- [ ] HEVC（若支持）4K 或标称最大  
- [ ] 分辨率切换流  
- [ ] Seek / 快进  
- [ ] 编码（若需要）码率与 IDR 周期正确  

## G. 稳定性

- [ ] 8h 循环播放  
- [ ] 低内存场景（缩小 CMA）错误可恢复  
- [ ] 模块卸载/重载无 crash  

## H. 交付

- [ ] 已知问题列表（格式、路数、HDR）  
- [ ] 推荐用户态命令与 GStreamer pipeline  
- [ ] 版本冻结：内核 + 固件 + 工具链  

## I. 版本归档

- [ ] Git tag：**内核 commit**、**DT overlay 版本**、**固件 md5**  
- [ ] 样片库 **URL 或 NAS 路径** 记录  

## J. 安全

- [ ] 无 **world-writable** debugfs  
- [ ] 生产镜像关闭 **内核调试接口**（若政策要求）  

## K. 自测题

- Checklist 中哪三项最容易被跳过却导致量产问题？  
- 「v4l2-compliance 全通过」是否意味着所有片源可播？

---

建议将本 Checklist 导入项目管理工具，每项指派 **Owner** 与 **日期**。
