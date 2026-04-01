# Linux USB 主机控制器驱动（HCD）

## 一、HCD 抽象与 usb_hcd 生命周期

**Linux** 将 **主机控制器** 抽象为 **struct usb_hcd**，其核心操作由 **struct hc_driver** 提供，包括 **reset、start、stop、urb_enqueue、endpoint_disable、hub_status_data、hub_control、bus_suspend、bus_resume、get_frame_number** 等。**usb_add_hcd** 完成 **DMA 掩码、中断注册、内存池、root hub 枚举**；**usb_remove_hcd** 逆序释放资源。**Root Hub** 在软件中呈现为 **标准 Hub 设备**，其 **端口状态位** 与 **控制器硬件寄存器** 保持同步，**USB Core** 通过 **hub 驱动** 轮询与复位下行设备。

在 **嵌入式 Bring-up** 阶段，**HCD probe** 之前必须确保 **USB PHY 参考时钟、复位管脚、供电域、总线时钟** 已就绪；否则会出现 **MMIO 读写超时、PHY 无法进入 U0、端口无连接中断** 等现象。**设备树** 中 **phys、phy-names、clocks、resets、power-domains、interconnects** 等属性需要与 **SoC 参考设计** 严格一致，任何一行遗漏都可能导致 **间歇性掉线**。

## 二、EHCI 与 Companion 架构

**EHCI** 面向 **USB 2.0 高速**，内部以 **异步调度队列** 与 **周期调度队列** 管理 **QH、qTD**。**Companion Controller** 模型下，**全速与低速设备** 由 **OHCI 或 UHCI** 承担，**EHCI** 通过 **分割事务** 与 **Companion** 协同完成 **速度转换**。虽然 **xHCI** 已在新平台取代 **EHCI+Companion**，但在 **工业计算机、老版本内核维护、特定 FPGA 软核** 场景中仍会遇到 **EHCI**。

阅读 **ehci-hcd.c** 时，可重点关注 **端口复位时序、iso 传输调度、qh 环形链表维护** 与 **TD 错误统计**。这些概念迁移到 **xHCI** 后对应 **TRB 环、插槽上下文、端点上下文**，有助于建立 **URB 到硬件描述符** 的完整映射。

## 三、xHCI：统一 USB 2.0 与 SuperSpeed

**xHCI** 使用 **命令环** 提交 **上下文配置、端口控制** 等命令；**事件环** 上报 **传输完成、端口状态变化、设备连接**；每个设备的每个端点对应 **传输环 TRB**。**Bulk Stream** 为 **UASP** 等多流协议提供硬件基础。**MSI/MSI-X** 降低 **共享 IRQ 的尾延迟**；**PPC** 决定 **是否支持按端口断电**。

**常见故障** 包括：**BIOS 独占 xHCI** 导致 **Linux 看不到控制器**；**USB3 端口路由错误** 导致 **设备始终以 USB2 枚举**；**U1/U2 链路电源管理过于激进** 引起 **存储设备随机断开**。调试可启用 **dynamic_debug**、**trace_event xhci**、核对 **PCI BAR 与 ACPI _CRS** 资源。

## 四、DWC3：移动与嵌入式主战场

**Synopsys DWC3** 在 **手机、平板、网关** 中极为常见。**Host 侧** 往往表现为 **platform xhci** 子节点或 **寄存器兼容 xhci 的 glue**；**Device 侧** 走 **UDC**。**dwc3-core** 负责 **模式、时钟、复位、USB2/3 PHY 绑定**；**平台文件**（如 **qcom-dwc3**）处理 **extcon、VBUS、ID、Type-C role**。

**设备树** 中 **snps,dis_u2_susy_phy、snps,has-lpm-erratum、maximum-speed、dr_mode** 等属性直接对应 **IP 勘误表**。**SuperSpeed 眼图** 问题除 **PCB** 外，常需调整 **TX 去加重、SSC 开关** 等 **PHY 参数**。**Type-C** 方案下 **MUX、Redriver、Retimer** 的 **GPIO/I2C 控制** 必须与 **TCPM** 状态机一致，否则 **PD 协商成功但 USB3 无链路**。

## 五、CDNS3、MUSB 与其余 IP

**Cadence CDNS3** 驱动位于 **drivers/usb/cdns3**，在 **汽车电子、FPGA SoC** 中可见。**MUSB（Mentor OTG）** 以 **FIFO 与 DMA 双模式**、**dual_role** 与 **ULPI PHY** 绑定复杂著称，在 **部分 Allwinner、TI、老 MTK** 平台仍有维护负担。遇到 **legacy IP** 时，应优先 **对照厂商 BSP 补丁** 与 **内核主线差异**，再决定 **合并策略**。

## 六、PHY 与 Type-C 前端协同

**USB2 PHY** 提供 **HS/FS/LS** 模拟前端；**USB3 PIPE PHY** 提供 **SuperSpeed SerDes**。**Generic PHY** 框架统一 **power_on、init、exit**；**Type-C** 侧 **TCPC** 负责 **CC、VBUS、PD BMC**；**高速模拟开关** 完成 **正反插路由**。**probe defer** 链若未正确建立，会出现 **USB 驱动无限重试** 或 **-EPROBE_DEFER** 级联。

## 七、IRQ、DMA、IOMMU 与调试清单

**中断风暴** 可能来自 **PHY 失锁** 或 **错误状态寄存器未清除**。**IOMMU** 开启时需注意 **DMA 映射** 与 **usb 缓冲区对齐**。**debugfs**、**usbmon**、**ftrace** 联合使用，可判断瓶颈在 **控制器** 还是 **设备协议栈**。量产前建议 **长时间 Bulk 压测、插拔循环、温箱试验**。

## 八、小结

**HCD** 将 **URB** 落实为 **硬件调度**；**xHCI** 与 **DWC3** 是当前最值得深入的两条主线。**PHY、Type-C、电源** 问题常被误判为 **上层类驱动缺陷**。下一篇《03-USB设备驱动开发.md》从 **usb_driver** 作者视角继续展开。

## 附：与本节衔接的实战建议

在真实项目中，USB 问题很少孤立出现：电源、时钟、热设计、外壳开口与线缆库存都会改变结论。建议把复现步骤写成一页纸，包含主机型号、内核版本、lsusb -v 摘要、dmesg 时间线、是否经 Hub、线缆是否带 eMarker。若你正在做 Type-C，请同时对照 PD 日志与 USB 枚举时间线。阅读内核代码时建议固定 LTS 版本，避免 API 漂移；量产前安排多主机、多线缆矩阵测试。

## 附：知识点串联与常见误区

勿将 **端口不识别** 简单归因于 **驱动版本**；先排除 **供电不足、Hub 兼容性、线缆仅 USB2**。**xHCI 端口禁用** 有时来自 **BIOS Policy** 或 **ACPI 方法**。更多工具与案例见《06-USB调试与问题排查》各篇。

## 附：寄存器级排障与厂商支持边界

当 **软件日志** 无法解释 **端口间歇失效** 时，可在 **遵守 NDA** 前提下对照 **TRM** 检查 **PORTSC、USBSTS、USBINTR**（以具体 IP 为准）等寄存器，确认 **CCS、PED、PR、PP** 等位的变化是否与 **热插拔** 同步。若 **硬件状态机** 卡在 **Polling/Disabled**，应回到 **PHY LOS、SSC、参考时钟抖动** 等模拟域。**厂商 FAE** 通常需要 **最小复现镜像、寄存器快照、示波器截图** 三件套；在邮件中附 **内核版本、defconfig 片段、设备树节点** 可显著缩短往返次数。切记 **随意写 PHY 校准 OTP 或 fuse** 可能影响 **量产一致性**，务必在 **EVT/DVT** 阶段完成 **统计样本**。

## 附：xHCI 端口与路由排障备忘录

**USB3 端口** 在 **xHCI** 中由 **协议速度、链路训练、端口电源策略** 共同决定。若 **dmesg** 反复出现 **unable to enumerate USB device** 而 **USB2 可见**，应检查 **主板布线是否将 TX/RX 接反**、**Retimer 固件版本**、**DTS 中 usb3-hub 下游口是否被禁用**。部分笔记本 **USB4 控制器** 与 **xHCI** 共享 **PCIe 带宽**，高负载 **NVMe** 可能造成 **iso 传输抖动**，需在 **系统架构** 层评估而非仅调 USB 驱动参数。

**平台 xhci** 与 **PCI xhci** 的 **quirks** 表项不同：前者常依赖 **firmware 提供的硬编码地址**，后者需处理 **FLR（Function Level Reset）** 与 **ASPM**。在 **虚拟化** 场景下，**VFIO 直通** USB 控制器时 **MSI 路由** 错误会导致 **完成环不消费**，表现为 **URB 永久挂起**。

## 附：DWC3 双角色切换与电源域

**DRD** 切换不仅是 **寄存器位** 的翻转，更涉及 **VBUS 供电责任、PHY common mode、时钟门控** 的协同。**gadget 未卸载即写 dr_mode** 是常见 **内核 panic** 诱因；推荐流程为：**echo 空字符串到 UDC → 等待 bind 解除 → 切换 extcon → 加载 host 栈**。**电池供电** 下 **OTG boost** 与 **PMIC 限流** 可能导致 **大容量硬盘启动电流** 不足，需在 **硬件** 上增加 **电容** 或 **缓启动**，而非单纯调大 **软件超时**。

## 附：与知识库其他章节的映射

阅读本章时，建议并行打开《02-USB协议》理解 **链路层与事务**，《06-USB调试与问题排查》掌握 **usbmon 过滤表达式**，《07-平台参考》核对 **具体 SoC 的 PHY 节点命名**。当问题落在 **Hub 芯片** 而非 **SoC 根口** 时，应切换到 **USB Hub 驱动与 TT** 相关内核文档，避免在 **dwc3** 上无效调参。

## 附：MUSB 与 CDNS3 维护者笔记

**MUSB** 的 **DMA 引擎绑定** 因平台而异：**PIO 模式** 下 **CPU 占用** 高但 **调试直观**；**DMA 模式** 需处理 **FIFO 阈值、短包对齐、缓存一致性**。遇到 **ISO 传输丢包** 时，优先核对 **DMA burst 长度** 与 **endpoint fifo 深度** 是否匹配 TRM 建议值。**CDNS3** 在 **汽车域** 常与 **ASIL 要求** 相伴，**错误注入与超时** 行为可能比 **消费类 IP** 更保守；升级主线内核前请跑 **厂商回归套件**。

## 附：电源域、时钟与 ESD 的交叉影响

**USB 控制器** 挂错 **电源域** 会导致 **休眠唤醒后寄存器自清除**；**时钟门控** 过早关闭会使 **PHY 无法完成 rx/tx 极性训练**。**ESD 放电** 后 **端口锁死** 若仅 **软件复位** 无法恢复，需 **掉电重启 PHY** 或 **插拔电缆**；此类现象在 **干燥冬季产线** 更常见，应在 **硬件** 上加强 **TVS 与共模电感**，而非无限延长 **软件重试**。

## 附：从现象到层的定位口诀

**“全无设备”** 先看 **控制器是否 probe 成功、PHY 是否上电、Type-C CC 是否 attach**；**“仅 USB2”** 先看 **SS 线、MUX、Redriver、描述符**；**“随机断开”** 先看 **供电、线材、UASP、LPM**；**“固定 VID/PID 不绑驱动”** 回到 **接口类与 id_table**。把口诀写进团队 Wiki，可显著降低 **新人上手时间**。

## 附：性能与延迟的粗粒度预算

**中断合并、NUMA 远端内存、IOMMU 旁路** 都会影响 **USB 完成回调到用户态唤醒** 的延迟。对 **低延迟 HID 或音频**，可考虑 **将处理线程绑定到小核或大核**、减少 **完成回调内的日志输出**、避免 **在软中断上下文做复杂解析**。对 **高吞吐存储**，关注 **块层队列深度** 与 **UASP** 是否启用；若强制 **BOT**，CPU 占用与 **随机 IOPS** 往往显著变差。以上预算需用 **同一套测试夹具** 量化，而不是依赖 **单次手工体验**。
