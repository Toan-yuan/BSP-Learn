# USB 系统硬件架构与物理层

## 一、系统级组成：Host Controller → Hub → Device

USB 总线在逻辑上采用**主从结构**。**主机（Host）**负责调度帧/微帧、发起传输、完成枚举与电源管理；**设备（Device）**仅在被寻址与轮询（或超高速下的协议等效机制）下响应。介于二者之间的 **Hub** 提供端口扩展、信号中继与下行端口电源/速度管理，根 Hub 通常集成在主机控制器或 SoC 内部。

从软件视角，**主机控制器（Host Controller）**实现标准寄存器模型（如 xHCI），其下可挂多级 Hub，叶子节点为功能设备。Hub 自身也作为 USB 设备被枚举，但具有类特定描述符以管理下行口。嵌入式系统中，SoC 可能集成 **DRD（Dual-Role Device）** 控制器，同一 PHY 与数字核可在 Host 与 Device 角色间切换，常与 **Type-C** 的 CC 协商、**OTG** 协议协同工作。

## 二、物理连接器形态

**Type-A**：经典矩形口，常见于主机端与充电器；USB 3.x 版本为蓝色舌片并增加一排 SuperSpeed 触点。**Type-B**：方口，多用于打印机与旧外设；**Mini/Micro** 系列在移动设备时代广泛使用，现逐步被 Type-C 替代。**Type-C** 可正反插，单口集成 USB 2.0 差分对、多路 SuperSpeed 差分对、**CC**、**SBU**、**VBUS**、**GND**，并承载 **USB PD** 与多种 **Alternate Mode**。

微型连接器需注意机械寿命与阻抗连续性；高速与超高速对 PCB 走线、ESD、共模扼流与连接器厂商参考设计敏感，不当布局易导致眼图失败或仅能降速工作。

## 三、信号线与电气特性

**VBUS**：典型 5 V（PD 下可升压），为总线供电设备提供能量；系统需考虑过流、浪涌与反向电流保护。**D+ / D-**：USB 2.0 差分对，全速/高速信号；设备端通过上拉电阻（全速在 D+，低速在 D-）向主机声明速度。**GND**：公共地。

**Type-C** 额外引入：**CC1/CC2（Configuration Channel）** 用于连接方向检测、角色（Source/Sink）、电流能力广播与 PD 通信；仅一条 CC 通过电缆接通。**SBU** 用于边带（如 DisplayPort Alt Mode 的 AUX 协商）。SuperSpeed 使用多对差分 TX/RX，支持正反插的 **MUX** 路由。

**阻抗**：高速差分 90 Ω 差分阻抗是 PCB 设计常规目标；超高速对同样需严格控制损耗与串扰。

## 四、供电：BC 1.2 与 USB PD

**Battery Charging 1.2** 定义了专用充电端口（DCP）、充电下行端口（CDP）与标准下行端口（SDP）在 D+/D- 上的检测特征，便于便携设备识别“可大电流充电”的端口。许多手机在插入电脑 SDP 时会限制充电电流并弹出“仅充电/传输文件”提示。

**USB Power Delivery** 在 Type-C CC 上通过 **BMC** 编码的 PD 消息协商电压与电流，并支持 **PPS** 等精细调节。PD 与 USB 数据传输正交：可先建立 Type-C 连接与基本供电，再协商 PD，再枚举 USB。嵌入式主板若仅做 5 V 供电可省略 PD 控制器，但笔记本、显示器与手机普遍需要 **TCPC/TPS** 类芯片与 **TCPM** 软件栈配合。

## 五、Type-C CC 与角色检测

电缆插头仅暴露一根 CC，插座双 CC 用于判断插入方向与是否接入音频配件等。**DFP（Downstream Facing Port）** 通常为 Host 与电源提供方；**UFP（Upstream Facing Port）** 为 Device 与耗电方；**DRP** 可在二者间切换。**Rp/Rd** 电阻表明默认电源角色与初始数据角色；**Try.SRC / Try.SNK** 等机制处理双 DRP 对接场景。

无 PD 时，CC 上的电压仍反映 **电流能力**（如 1.5 A、3 A 广播）。有 PD 时，**SOP** 消息在端口伙伴间交换 **PDO**，由策略层选择合适 **RDO**。驱动层面常通过 **extcon**、**Type-C 类** 或厂商私有接口将 CC/PD 事件同步给 USB 控制器与 **Role Switch**。

## 六、OTG 与 ID 脚（补充）

在 **Micro-AB** 等老式接口上，**ID 脚** 接地表示外接 **A 插头** 一侧为 Host（通常称 **OTG A-device**），悬空或上拉则倾向 Device 角色。硬件上常配合 **OTG PHY** 与 **charge pump** 切换 **VBUS** 供电方向。现代 **Type-C** 以 **CC** 与 **USB PD** 取代单纯 ID 逻辑，但内核仍可见 **otg_state**、**gadget** 与 **host** 并存的电源管理路径。调试双角色板子时，若 **USB2 PHY** 未正确切换 **DRVVBUS** 或 **IDDIG**，会出现“接电脑能充电、接 U 盘无反应”等表象，需在原理图与设备树中核对 **extcon**、**role-switch** 与 **regulator** 绑定。

## 七、嵌入式常见拓扑

**手机/平板 SoC**：片内 **DWC3** + **QMP/QUSB PHY** + **Type-C Switch** + **TCPC**，由 **init** 或 **ueventd** 根据 **USB mode** 属性加载 **host** 或 **peripheral** 栈。**工业网关**：多口 **Hub 芯片** 外挂，根口走 **PCIe USB 卡** 或 SoC **xHCI**。**MCU**：片内 **Full-Speed** 或 **HS OTG**，常仅 **Micro-USB** 与固定 **5 V** LDO。不同拓扑决定你接触的是 **HCD 驱动**、**UDC 驱动** 还是二者合一的 **DRD** 绑定。

## 八、EMC 与可靠性简述

USB 端口的 **ESD** 等级、**共模电感** 与 **TVS** 布局影响量产一致性。高速眼图失败时，除软件 **TX swing** 外，应排查 **连接器回流路径** 与 **stub**。车规与医疗场景常要求 **隔离 USB**（数字隔离 + 独立电源），此时带宽与延迟模型与标准铜缆直连不同。

## 九、小结与延伸阅读

理解 **Host–Hub–Device** 拓扑、**D+/D-/VBUS** 与 **Type-C CC** 分工，是阅读内核 **USB Core / DWC3 / TCPM** 代码与硬件原理图的前提。后续请结合 `02-USB版本演进.md` 与 `02-USB协议/03-USB-PD与Type-C.md` 将电气行为与协议、驱动框架对应起来。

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
