# USB Power Delivery 与 Type-C 生态

## 一、PD 消息体系与 BMC 物理层

**USB Power Delivery** 在 **Type-C** 的 **CC 引脚** 上使用 **BMC（双相标记编码）** 在 **约 300 kHz** 基带上承载 **半双工数字信令**。消息前缀 **SOP** 区分通信对象：**SOP** 对端 **端口伙伴**，**SOP'** 常指向 **有源线缆中的芯片**，**SOP''** 用于 **扩展场景**。消息大类包括 **控制消息、数据消息、扩展消息**；接收方以 **GoodCRC** 确认，保证 **链路层可靠性**。

**Source** 与 **Sink** 通过 **Source_Capabilities** 与 **Request** 序列协商 **电压与电流**。**Dual-Role Power（DRP）** 端口可在连接后通过 **PR_SWAP** 交换供电角色，但受 **线缆能力、温度、策略** 限制。**Data Role** 亦可 **DR_SWAP**，与 **USB 数据栈** 的 **USB_ROLE_DEVICE/HOST** 需通过 **软件状态机** 对齐，否则会出现 **“已供电但不能枚举”** 的割裂现象。

## 二、PDO、RDO、PPS 与电源策略

**PDO（Power Data Object）** 描述一档 **固定电源**、**可调电源**、**电池**、**增强型固定电源** 或 **PPS** 等。**Fixed Supply PDO** 给出 **标称电压与最大电流**；**PPS PDO** 允许在 **一定范围内** 以 **20 mV** 步进调节 **输出电压**，利于 **锂电池充电曲线** 与 **直充芯片** 协同。**Sink** 发送 **RDO** 选择具体一档；**Accept/Reject/Wait** 与 **PS_RDY** 构成完整握手。

**策略层** 需考虑 **USB 数据电流、线缆 eMarker、端口温度、多口功率分配**。笔记本 **C 口** 与 **扩展坞** 同时接负载时，**PDO 收缩** 可能导致 **显卡坞掉电**；手机 **亮屏快充** 与 **游戏负载** 并存时，**PMIC** 与 **PD 控制器** 的 **协商频率** 影响用户体验。

## 三、Type-C 连接器、CC、Rp/Rd 与 VCONN

**Type-C** 插座含 **对称引脚**；电缆 **仅接通一根 CC**，故插座通过 **比较 CC1/CC2** 电压判定 **插入方向** 与 **角色**。**DFP** 通常提供 **Rp** 上拉，**UFP** 提供 **Rd** 下拉。**DRP** 在 **未连接** 时在 **Rp 与 Rd** 间切换广播 **可协商性**。**VCONN** 为 **电子标签线缆** 或 **有源配件** 供电，由 **未用于通信的 CC 引脚** 经 **MUX** 提供；**VCONN 交换** 错误会导致 **高功率 PDO 无法与线缆通信**。

**SBU** 用于 **DisplayPort Alt Mode** 的 **AUX** 等边带；**SuperSpeed 差分对** 在 **Alt Mode** 下可能被 **复用为 DP 通道**，此时 **USB 数据** 可能降速或走 **USB2 线** 维持基本功能，取决于 **协商结果**。

## 四、Alternate Mode、DisplayPort 与 Thunderbolt

**Structured VDM（厂商定义消息）** 在 **PD 环境** 下协商 **进入/退出 Alternate Mode**。**DisplayPort Alt Mode** 将 **DP 主链路** 映射到 **Type-C 高速引脚**；操作系统需 **DRM 驱动、MUX 控制、TCPC** 协同。**Thunderbolt** 与 **USB4** 在 **隧道化** 层面关系紧密，**Retimer** 链路与 **认证线缆** 对 **稳定性** 影响极大。

嵌入式 **纯 Device** 产品若无 **DP 输出**，仍需正确实现 **CC 与基本 Rp/Rd**，否则 **充电器** 可能拒绝 **大电流**。

## 五、TCPM、TCPC 与 Linux 驱动边界

**TCPC** 芯片（如 **FUSB302、TPS6598x**）实现 **CC 采样、VBUS 监测、PD PHY、部分 MUX**。**TCPM** 作为内核模块，实现 **Type-C 状态机** 与 **策略接口**，通过 **power_supply、extcon、USB role switch** 与 **USB 控制器** 联动。**DWC3** 常通过 **extcon_cros_ec** 或 **属性** 监听 **OTG 状态**。

设备树中 **typec-tcpci**、**connector** 子节点与 **USB 控制器 phandle** 的绑定决定 **热插拔** 是否 **自动切换 dr_mode**。调试时除 **dmesg** 外，**I2C 寄存器 dump** 与 **PD 分析仪** 可快速区分 **硬件不响应** 与 **策略拒绝**。

## 六、与 USB 数据栈的时序与 Android 实践

典型 **Type-C 连接** 顺序：**CC 建立 → VBUS 有效 → （可选）PD 协商 → USB 拉线与枚举**。若 **PD Hard Reset** 后 **软件未重建 USB 路由**，会表现为 **充电正常、ADB 断开**。**Android init** 脚本在 **sys.usb.config** 变化时，应保证 **先 UDC 解绑再改供电角色**，避免 **内核竞态**。

## 七、工程补充：合规与测试

**USB-IF** 对 **PD 与 Type-C** 提供 **Compliance** 流程；**硬件** 需覆盖 **过压、过流、温度、CC 短路** 等保护。**固件** 应正确处理 **Hard Reset、Cable Reset、Source/Sink 超时**，避免 **死锁在 Wait 状态**。车载与工业场景常叠加 **ISO 7637** 等 **浪涌标准**，**TVS 与共模电感** 选型与 **PD 前端** 共享。

## 八、小结

**PD** 管 **功率与电压**，**Type-C** 管 **物理与角色**，**TCPM/TCPC** 是 Linux 中 **衔接硬件与 USB Core** 的关键层。硬件电气细节见 `01-USB基础/01-USB硬件架构.md`，供电与 BC1.2 关系见同章。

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
