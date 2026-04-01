# Qualcomm 平台 USB 架构概要

## 一、控制器：DWC3 与整合方式

高通 **Snapdragon** 系列普遍集成 **Synopsys DWC3** 双角色 **USB 控制器**，通过 **USB SS PHY** 与 **USB2 HS PHY（常称 QUSB2）** 连接 **Type-C 口**。**Host 模式** 下对外表现为 **xHCI 兼容** 或 **内嵌 platform xhci**（依代际与内核版本）；**Peripheral 模式** 走 **UDC / Gadget**。

**DRD** 由 **QMP PHY + QUSB PHY**、**Type-C 子系统** 与 **软件 role** 协同完成。**PMIC** 提供 **VBUS 检测、OTG boost、快充路径**。

## 二、PHY：QUSB2 与 QMP

**QUSB2** 负责 **HS/FS/LS** 模拟前端；**QMP（Quad Multi PHY）** 常为多协议 **SerDes**，其中一路做 **USB3 SuperSpeed**。**校准（Tune）参数** 存在 **DTS 或 NVMEM**，与 **PCB 批次** 相关。**眼图失败** 时厂商常发 **PHY tuning guide**。

## 三、Type-C 与 TCPM

**PMIC 内 TCPC** 或 **外置 FUSB302** 等芯片通过 **I2C** 连接；**TCPM** 驱动与 **extcon**、**USB role switch** 绑定 **DWC3**。**DisplayPort Alt Mode** 走 **MSM DRM + MUX** 路径，需 **同步 USB 禁用/启用** 防 **互斥崩溃**。

## 四、设备树与属性要点

常见节点：**qcom,dwc3**、**qcom,usb-ssphy-qmp**、**qcom,usb-hs-phy**。**dr_mode = "otg"**、**maximum-speed**、**snps,dis_u2_susy_phy**、**snps,has-lpm-erratum** 等 **snps,* 属性** 为 **DWC3 绑定**。**usb-phy**、**phys** 句柄必须 **成对**。

**Android DTBO** 覆盖 **产品形态**（**仅设备、主机、OTG**）。

## 五、调试与文档

**高通开发者网络**、**LKML 邮件列表** 与 **Code Aurora Forum** 历史帖中有大量 **DWC3 + PMIC** 讨论。**dmesg** 关键字：**dwc3、msm_hsusb、pm8150b tcpm**。**QACT** 等工具读 **寄存器**（受 **许可** 限制）。

## 六、小结

高通 USB **主线 = DWC3 + 双 PHY + PMIC Type-C**。排障时 **DTS → PHY 供电 → TCPM 事件 → Gadget/Host 切换** 顺序展开。其他 SoC 见 `02-其他平台参考.md`。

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

## 附：推荐的内核阅读顺序

第一遍可只读头文件与 probe、disconnect，第二遍再读 URB 完成路径与错误恢复。遇到 -EPROTO 不要立刻怀疑软件，先换线换口；遇到 -EPIPE 先查协议状态机是否 STALL。Gadget 与 Host 建议各实现一个最小可运行范例：Host 用 usb-skeleton 思路读批量端点；Gadget 用 ConfigFS 加 ACM 虚拟串口。两者对连成功后，再扩展到复合设备与 UVC、UAC。

平台相关 DTS 细节请以《07-平台参考》各篇为索引，再回到芯片 TRM 精读。若涉及安全场景，可了解恶意设备与 BadUSB 的基本概念，但工程重点仍应放在描述符正确性、电源完整性与合规测试上。

## 附：与本节衔接的实战建议

在真实项目中，USB 问题很少孤立出现：电源、时钟、热设计、外壳开口与线缆库存都会改变结论。建议把复现步骤写成一页纸，包含主机型号、内核版本、lsusb -v 摘要、dmesg 时间线、是否经 Hub、线缆是否带 eMarker。当需要向芯片原厂提 Case 时，这些信息比“偶发不识别”更有价值。若你正在做 Type-C，请同时打开《02-USB协议/03-USB-PD与Type-C.md》与《06-USB调试与问题排查/01-常用调试工具.md》，交叉验证 CC 与 PD 事件和 USB 枚举的先后关系。

阅读内核代码时，建议固定一个 LTS 版本对照，不然 API 名称可能已迁移。对驱动工程师而言，dynamic_debug 打开 usbcore 与对应 HCD 后再复现一次，往往比盲目加 printk 更快定位。量产前尽量安排矩阵测试覆盖 Windows、macOS、Linux 与不同线长。
