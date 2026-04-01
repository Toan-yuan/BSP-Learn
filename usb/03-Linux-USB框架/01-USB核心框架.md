# Linux USB 核心框架

## 一、子系统分层：USB Core → HCD → 硬件

**USB Core（drivers/usb/core）** 负责 **设备模型、枚举、sysfs、URB 管道、配置与接口生命周期**。**HCD（Host Controller Driver）** 实现 **主机控制器接口**（xHCI/EHCI 等），将 **URB** 映射为 **硬件调度**。**硬件** 包括 **控制器 IP、PHY、Type-C 逻辑**。

设备侧另有一套 **Gadget 框架（drivers/usb/gadget）** 与 **UDC 驱动**，与 Host 栈通过 **Kconfig** 与 **编译选项** 可独立启用。许多 **DRD** SoC 同时包含 **HCD 与 UDC** 驱动，由 **extcon/role** 切换。

## 二、核心对象：usb_device / usb_interface / usb_endpoint

**struct usb_device** 表示物理设备实例，含 **描述符缓存、地址、速度、配置指针、端点数组** 等。**struct usb_interface** 表示 **配置中的逻辑接口**，是 **usb_driver.probe** 的绑定单位。**struct usb_host_endpoint** 描述 **主机侧端点上下文**（urb_list、hcpriv 等）。

驱动通常不直接操作 **usb_endpoint_descriptor** 的裸指针，而是通过 **usb_pipe* 系列** 或 **interface_to_usbdev** 取得 **usb_device** 后调用 **usb_*msg**、**usb_alloc_urb**。

## 三、驱动模型：usb_driver 与 usb_device_driver

**usb_driver** 绑定 **接口**（**USB_INTERFACE**），是大多数 **类设备驱动** 的基类。**usb_device_driver** 绑定 **整个设备**（**USB_DEVICE**），用于 **USB 层 MUSB/HUB 特殊** 或 **整设备独占** 场景。匹配规则包括 **id_table** 的 **VID/PID**、**bcdDevice**、**接口类/子类/协议**、**driver_info** 等；**动态 ID** 可通过 **sysfs** 注入。

**probe** 中常 **usb_set_interface** 选 **alternate setting**，**usb_alloc_coherent** 准备 **DMA 缓冲**，注册 **字符设备** 或 **input/net** 子系统。**disconnect** 必须 **取消未决 URB**、**usb_free_urb**、释放 **DMA**，避免 **use-after-free**。

## 四、URB：分配、填充、提交与完成

**usb_alloc_urb** 分配 **URB** 与 **iso_packet_desc**（同步传输）。填充字段：**dev、pipe、transfer_buffer、transfer_dma、transfer_flags、complete、context、transfer_buffer_length** 等。**PIPE** 由 **usb_rcvctrlpipe** 等宏从 **endpoint address** 构造。

**usb_submit_urb** 异步提交，完成回调在 **软中断/tasklet** 上下文运行，**禁止阻塞**。返回 **0** 仅表示入队成功；**实际结果** 看 **urb->status**（**0、-ENOENT、-ECONNRESET、-EPIPE** 等）。**usb_kill_urb / usb_unlink_urb** 用于 **卸载与超时**。

**usb_control_msg / usb_bulk_msg** 为 **同步包装**，内部仍用 **URB** 与 **wait_for_completion**，**不可在 atomic 上下文** 滥用。

## 五、电源管理与 PM

**usb_autopm_* ** 与 **interface** 的 **runtime PM** 协调 **自动挂起**。**usb_disable_autosuspend** 用于调试 **枚举掉线**。系统休眠路径上 **HCD** 与 **设备驱动** 需实现 **suspend/resume**；**remote wakeup** 依赖 **设备能力** 与 **主机允许**。

## 六、sysfs 与 debugfs

**/sys/bus/usb/devices/** 下 **拓扑与描述符** 以文本呈现；**authorized** 控制是否允许绑定驱动。**dynamic_debug** 可对 **usbcore** 打日志。结合 `06-USB调试与问题排查/` 工具章实践。

## 七、小结

**USB Core** 管 **模型与 URB 抽象**，**HCD** 管 **调度**，**接口驱动** 管 **业务**。下一篇 `02-USB-Host控制器驱动.md` 展开 **hc_driver** 与 **xHCI/DWC3**；设备驱动细节见 `03-USB设备驱动开发.md`。

## 附：推荐的内核阅读顺序

第一遍可只读头文件与 probe、disconnect，第二遍再读 URB 完成路径与错误恢复。遇到 -EPROTO 不要立刻怀疑软件，先换线换口；遇到 -EPIPE 先查协议状态机是否 STALL。Gadget 与 Host 建议各实现一个最小可运行范例：Host 用 usb-skeleton 思路读批量端点；Gadget 用 ConfigFS 加 ACM 虚拟串口。两者对连成功后，再扩展到复合设备与 UVC、UAC。

平台相关 DTS 细节请以《07-平台参考》各篇为索引，再回到芯片 TRM 精读。若涉及安全场景，可了解恶意设备与 BadUSB 的基本概念，但工程重点仍应放在描述符正确性、电源完整性与合规测试上。

## 附：与本节衔接的实战建议

在真实项目中，USB 问题很少孤立出现：电源、时钟、热设计、外壳开口与线缆库存都会改变结论。建议把复现步骤写成一页纸，包含主机型号、内核版本、lsusb -v 摘要、dmesg 时间线、是否经 Hub、线缆是否带 eMarker。当需要向芯片原厂提 Case 时，这些信息比“偶发不识别”更有价值。若你正在做 Type-C，请同时打开《02-USB协议/03-USB-PD与Type-C.md》与《06-USB调试与问题排查/01-常用调试工具.md》，交叉验证 CC 与 PD 事件和 USB 枚举的先后关系。

阅读内核代码时，建议固定一个 LTS 版本对照，不然 API 名称可能已迁移。对驱动工程师而言，dynamic_debug 打开 usbcore 与对应 HCD 后再复现一次，往往比盲目加 printk 更快定位。量产前尽量安排矩阵测试覆盖 Windows、macOS、Linux 与不同线长。

## 附：知识点串联与常见误区

许多初学者会把“设备节点出现慢”误判为驱动性能问题，实际是枚举阶段类请求重试或固件等待 VBUS 稳定。另一个误区是忽视 ZLP（零长度包）与短包结束的边界，导致不同主机表现不一致。建议在理解协议时始终画一张 Host—Hub—Device 简图，把控制端点、批量端点、中断端点标在图上，再标注 URB 提交点。

若在 Android 上工作，请记住 init 脚本、ConfigFS、SELinux、USB HAL 四层都可能拦截 USB 行为；仅改内核有时不够。嵌入式 Linux 则要核对 udev 规则是否把设备交给正确用户组。更多案例见《06-USB调试与问题排查/03-实战问题案例集.md》。内核 USB 文档路径随版本变化，请以当前内核树 Documentation 为准。

## 附：推荐的内核阅读顺序

第一遍可只读头文件与 probe、disconnect，第二遍再读 URB 完成路径与错误恢复。遇到 -EPROTO 不要立刻怀疑软件，先换线换口；遇到 -EPIPE 先查协议状态机是否 STALL。Gadget 与 Host 建议各实现一个最小可运行范例：Host 用 usb-skeleton 思路读批量端点；Gadget 用 ConfigFS 加 ACM 虚拟串口。两者对连成功后，再扩展到复合设备与 UVC、UAC。

平台相关 DTS 细节请以《07-平台参考》各篇为索引，再回到芯片 TRM 精读。若涉及安全场景，可了解恶意设备与 BadUSB 的基本概念，但工程重点仍应放在描述符正确性、电源完整性与合规测试上。

## 附：与本节衔接的实战建议

在真实项目中，USB 问题很少孤立出现：电源、时钟、热设计、外壳开口与线缆库存都会改变结论。建议把复现步骤写成一页纸，包含主机型号、内核版本、lsusb -v 摘要、dmesg 时间线、是否经 Hub、线缆是否带 eMarker。当需要向芯片原厂提 Case 时，这些信息比“偶发不识别”更有价值。若你正在做 Type-C，请同时打开《02-USB协议/03-USB-PD与Type-C.md》与《06-USB调试与问题排查/01-常用调试工具.md》，交叉验证 CC 与 PD 事件和 USB 枚举的先后关系。

阅读内核代码时，建议固定一个 LTS 版本对照，不然 API 名称可能已迁移。对驱动工程师而言，dynamic_debug 打开 usbcore 与对应 HCD 后再复现一次，往往比盲目加 printk 更快定位。量产前尽量安排矩阵测试覆盖 Windows、macOS、Linux 与不同线长。

## 附：知识点串联与常见误区

许多初学者会把“设备节点出现慢”误判为驱动性能问题，实际是枚举阶段类请求重试或固件等待 VBUS 稳定。另一个误区是忽视 ZLP（零长度包）与短包结束的边界，导致不同主机表现不一致。建议在理解协议时始终画一张 Host—Hub—Device 简图，把控制端点、批量端点、中断端点标在图上，再标注 URB 提交点。

若在 Android 上工作，请记住 init 脚本、ConfigFS、SELinux、USB HAL 四层都可能拦截 USB 行为；仅改内核有时不够。嵌入式 Linux 则要核对 udev 规则是否把设备交给正确用户组。更多案例见《06-USB调试与问题排查/03-实战问题案例集.md》。内核 USB 文档路径随版本变化，请以当前内核树 Documentation 为准。

## 附：推荐的内核阅读顺序

第一遍可只读头文件与 probe、disconnect，第二遍再读 URB 完成路径与错误恢复。遇到 -EPROTO 不要立刻怀疑软件，先换线换口；遇到 -EPIPE 先查协议状态机是否 STALL。Gadget 与 Host 建议各实现一个最小可运行范例：Host 用 usb-skeleton 思路读批量端点；Gadget 用 ConfigFS 加 ACM 虚拟串口。两者对连成功后，再扩展到复合设备与 UVC、UAC。

平台相关 DTS 细节请以《07-平台参考》各篇为索引，再回到芯片 TRM 精读。若涉及安全场景，可了解恶意设备与 BadUSB 的基本概念，但工程重点仍应放在描述符正确性、电源完整性与合规测试上。

## 附：与本节衔接的实战建议

在真实项目中，USB 问题很少孤立出现：电源、时钟、热设计、外壳开口与线缆库存都会改变结论。建议把复现步骤写成一页纸，包含主机型号、内核版本、lsusb -v 摘要、dmesg 时间线、是否经 Hub、线缆是否带 eMarker。当需要向芯片原厂提 Case 时，这些信息比“偶发不识别”更有价值。若你正在做 Type-C，请同时打开《02-USB协议/03-USB-PD与Type-C.md》与《06-USB调试与问题排查/01-常用调试工具.md》，交叉验证 CC 与 PD 事件和 USB 枚举的先后关系。

阅读内核代码时，建议固定一个 LTS 版本对照，不然 API 名称可能已迁移。对驱动工程师而言，dynamic_debug 打开 usbcore 与对应 HCD 后再复现一次，往往比盲目加 printk 更快定位。量产前尽量安排矩阵测试覆盖 Windows、macOS、Linux 与不同线长。

## 附：知识点串联与常见误区

许多初学者会把“设备节点出现慢”误判为驱动性能问题，实际是枚举阶段类请求重试或固件等待 VBUS 稳定。另一个误区是忽视 ZLP（零长度包）与短包结束的边界，导致不同主机表现不一致。建议在理解协议时始终画一张 Host—Hub—Device 简图，把控制端点、批量端点、中断端点标在图上，再标注 URB 提交点。

若在 Android 上工作，请记住 init 脚本、ConfigFS、SELinux、USB HAL 四层都可能拦截 USB 行为；仅改内核有时不够。嵌入式 Linux 则要核对 udev 规则是否把设备交给正确用户组。更多案例见《06-USB调试与问题排查/03-实战问题案例集.md》。内核 USB 文档路径随版本变化，请以当前内核树 Documentation 为准。
