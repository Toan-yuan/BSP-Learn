# USB 接口知识库总览

本知识库面向嵌入式 Linux、Android 与驱动开发人员，系统整理 USB 硬件、协议、Linux 子系统、Gadget、常见 Host 类驱动、调试方法与平台差异。所有正文路径前缀为 `usb/`，建议按章节顺序阅读，也可按岗位（Host 驱动 / Gadget / 协议 / 平台）跳转。

---

## 目录树

```
usb/
├── README.md                          # 本文件：总览、学习路径、术语表
├── usb-knowledge-map.html             # 知识图谱（四标签页可视化）
├── 01-USB基础/
│   ├── 01-USB硬件架构.md
│   └── 02-USB版本演进.md
├── 02-USB协议/
│   ├── 01-USB协议基础.md
│   ├── 02-USB数据传输.md
│   └── 03-USB-PD与Type-C.md
├── 03-Linux-USB框架/
│   ├── 01-USB核心框架.md
│   ├── 02-USB-Host控制器驱动.md
│   └── 03-USB设备驱动开发.md
├── 04-USB-Gadget驱动/
│   ├── 01-Gadget框架详解.md
│   ├── 02-ConfigFS配置.md
│   └── 03-自定义Function开发.md
├── 05-USB-Host驱动/
│   ├── 01-USB存储驱动.md
│   ├── 02-USB串口驱动.md
│   └── 03-USB网络与音视频.md
├── 06-USB调试与问题排查/
│   ├── 01-常用调试工具.md
│   ├── 02-常见问题与解决方案.md
│   └── 03-实战问题案例集.md
├── 07-平台参考/
│   ├── 01-Qualcomm-USB架构.md
│   └── 02-其他平台参考.md
└── 08-参考资料/
    └── 参考链接与文档.md
```

---

## 推荐学习路径

### 路径 A：从零到能读内核 USB 代码

1. `01-USB基础/`：建立物理层与版本概念，理解 Type-C 与供电。
2. `02-USB协议/`：掌握枚举、描述符、四种传输类型与 USB3 差异。
3. `03-Linux-USB框架/`：理解 Core、HCD、设备驱动与 URB 生命周期。
4. `06-USB调试与问题排查/01`：配合 `lsusb`、`dmesg` 验证理解。

### 路径 B：做 USB 设备端（Gadget / Android USB）

1. `01-USB基础/` + `02-USB协议/01`（描述符与枚举）。
2. `04-USB-Gadget驱动/` 全书。
3. `06-USB调试与问题排查/` 中 Gadget、枚举相关章节。
4. 按需阅读 `07-平台参考/` 对应 SoC。

### 路径 C：做 Host 类驱动（存储 / 串口 / 网卡 / UVC 等）

1. `02-USB协议/01-02`。
2. `03-Linux-USB框架/03`（端点与 URB 实践）。
3. `05-USB-Host驱动/` 对应小节。
4. `06-USB调试与问题排查/` 工具与案例。

### 路径 D：Type-C / PD / 角色切换

1. `01-USB基础/01`、`02-USB协议/03`。
2. `03-Linux-USB框架/02`（PHY、控制器与框架衔接）。
3. `07-平台参考/`（TCPM、TCPC、DTS）。

---

## 术语表（速查）

| 术语 | 说明 |
|------|------|
| **USB 1.1** | 全速 12 Mbps、低速 1.5 Mbps；已基本被 2.0 取代但概念仍见于兼容描述。 |
| **USB 2.0** | 高速 480 Mbps；与 1.x 共用同一套事务与帧/微帧模型。 |
| **USB 3.x** | 超高速链路：3.0（5G）、3.1（10G）、3.2（含双通道可达 20G）；新增 SuperSpeed 协议栈。 |
| **USB4** | 基于 Thunderbolt 3 协议隧道化 USB3/DisplayPort/PCIe；与 USB 2.0 并存于 Type-C。 |
| **Host** | 总线主控方，发起调度与枚举；PC、手机 Host 模式、嵌入式主控均为 Host。 |
| **Device / Peripheral** | 从设备，响应 Host 请求；Gadget 侧即 Device 角色。 |
| **OTG** | On-The-Go：同一端口可在 Host/Device 间切换；依赖 ID 脚或协议协商。 |
| **DRD** | Dual-Role Device：双角色设备，常与 Type-C 的 DRP 结合。 |
| **EHCI** | Enhanced Host Controller Interface，USB 2.0 高速主机控制器标准。 |
| **OHCI** | Open HCI，多用于全速；现多见于旧 IP 或特定场景。 |
| **xHCI** | eXtensible HCI，统一支持 USB 2.0/3.x 的主机控制器接口。 |
| **DWC3** | Synopsys DesignWare USB 3.0 双角色控制器 IP，广泛用于手机与嵌入式。 |
| **CDNS3** | Cadence USB 3.0 控制器。 |
| **MUSB** | Mentor USB OTG 控制器，全速/高速，常见于旧 SoC。 |
| **URB** | USB Request Block，Linux 中表示一次 USB 传输的异步请求块。 |
| **Endpoint** | 端点：设备上的单向或双向数据终点，有地址、类型与最大包长。 |
| **Pipe** | 主机视角下 Host 与某 Endpoint 之间的逻辑连接（概念层）。 |
| **Interface** | 接口：某类功能的端点集合，可有多接口（如 UVC 视频 + 音频）。 |
| **Configuration** | 配置：一种功耗/功能组合；设备可有多配置，同时仅激活一个。 |
| **Descriptor** | 描述符：设备以结构化数据自描述（设备/配置/接口/端点/字符串等）。 |
| **Gadget** | Linux 中 USB 设备功能软件栈（相对 Host 栈）。 |
| **UDC** | USB Device Controller 硬件及对应内核 UDC 驱动。 |
| **ConfigFS** | 基于 configfs 在用户空间组合 Gadget 与 Function 的配置方式。 |
| **FunctionFS** | 将部分端点数据面放到用户空间的 Gadget Function 机制。 |
| **USB Mass Storage** | 大容量存储类，常见 BOT/BBB 与 UAS。 |
| **CDC ACM** | 通信设备类抽象控制模型，常呈现为 `/dev/ttyACM*`。 |
| **RNDIS** | Remote NDIS，微软系 USB 网络模型，Linux 有 `rndis_host` 等。 |
| **ADB** | Android Debug Bridge，可基于 USB 复合设备与厂商自定义接口。 |
| **MTP** | Media Transfer Protocol，基于 PTP 扩展，常用于手机媒体同步。 |
| **PTP** | Picture Transfer Protocol，静止图像传输类。 |
| **UVC** | USB Video Class，摄像头标准类驱动 `uvcvideo`。 |
| **UAC** | USB Audio Class，音频类（UAC1/UAC2）。 |
| **HID** | Human Interface Device，键盘鼠标及自定义报表设备。 |

---

## 使用说明

- 各章 `.md` 正文字数控制在约 2000～3000 汉字，便于单次精读。
- 规范与内核接口以官方文档为准；平台寄存器级细节请参考芯片手册与厂商 BSP。
- 打开 `usb-knowledge-map.html` 可在浏览器中快速浏览四大主题的结构化关系。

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
