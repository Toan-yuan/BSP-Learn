# Qualcomm 网络架构参考

高通平台在移动与物联网领域常见 **WiFi/BT combo（WCN/CNSS）**、**蜂窝基带** 与 **IPA（Internet Packet Accelerator）** 卸载路径。以下为 **架构级导读**，具体寄存器与节点名以 **QCM/QCS 对应 LKB** 与 **内核 BSP** 为准。

## QCA WiFi 与 CNSS

**CNSS（Connectivity Subsystem）** 平台驱动负责 **电源、时钟、复位、内存窗口、固件下载与崩溃恢复**。WiFi 芯片通过 **PCIe 或 SDIO** 连接；**cfg80211** 侧仍见标准 `wlan0`。调试关注 **cnss-daemon 日志**、**QRTR** 消息（若相关子系统使用）与 **固件版本匹配**。

**IPA 与 WiFi 卸载** 在部分方案中协同，数据面可能 **绕过部分传统 netdev 路径**；抓包点需选在 **tap 或 IPA 调试接口**。阅读厂商 **Data Path** 文档确认。

## 蓝牙侧

蓝牙控制器常与 WiFi **共享天线或 2.4 GHz 前端**，**共存策略** 由 **Coexistence 固件** 与 **主机侧 IOCTL** 协同。UART 引脚与 **WL_BT_SEL** 类 GPIO 需在 **PMX** 中正确配置。

## IPA（Internet Packet Accelerator）

**IPA** 为硬件 **包路由与卸载引擎**，连接 **USB RNDIS/ECM、WiFi、Modem** 等多源到 **AP 内存或 RMNET**。驱动位于 `drivers/net/ipa`（主线演进中）。理解 **GSI（Generic Software Interface）通道**、**endpoints** 与 **tethering 数据面** 有助于解释 **USB 网络共享异常** 或 **低功耗下首包延迟**。

## 蜂窝（Modem）

高通 **Modem** 侧走 **QRTR** 与 **RMNET/IPA**；用户空间 **libqmi**、**ModemManager** 或 Android **RIL**。嵌入式 Linux 需注意 **内核 config** 中 **RMNET、IPA、QRTR** 组合与 **USB PID** 的 **composition**。

## 调试建议

保留 **minidump**、**cnss fw crash** 符号与 **IPA 统计**（若 sysfs 暴露）。升级 **WLAN 固件** 前备份 **BDF（board data）** 与 **校准文件**，避免 **射频指标劣化**。

## 电源域与低功耗

**D3Cold、DDR retention** 与 **WiFi 固件侧钟** 交互复杂；suspend/resume 序列若与 **display** 或 **audio** 子系统竞态，可能出现 **首帧延迟** 或 **scan 失败**。建议在 **LPASS/ADSP** 相关发布说明中交叉检索 **WLAN dependency**。

## 开源与合规

部分 **固件与 BDF** 受 **许可证** 限制不可公开分发；产品仓库应 **分离闭源 blob** 与 **GPL 内核源码**，满足 **供应链审计** 要求。

## 与其他子系统联调

**相机/显示/视频编解码** 高带宽 DMA 可能与 **CNSS/PCIe** 争用 **内存带宽**；表现为 **WiFi ping 抖动** 而非断链。此时 **PMQoS**、**bus 频率** 与 **DVFS** 策略需联合调优，而非单独调 **WiFi 发射功率**。

## 版本矩阵维护

建议在项目仓库记录 **WLAN 固件、BDF、CNSS 平台驱动、内核 LTS 版本** 四维矩阵；回退时 **一键检出** 已知稳定组合。客户现场 **禁止仅升级单一组件** 除非厂商发布 **互操作说明**。

## 参考代码路径（主线线索）

主线内核中可检索 `drivers/net/ipa`、`drivers/net/wireless/ath/ath10k`（示例，非高通独占）、`net/qrtr` 等；具体平台以 **CodeLinaro / CAF** 发布为准。阅读时关注 **Kconfig 依赖** 避免 **裁剪掉 IPA 而 RMNET 仍注册** 的半成品配置。

## 小结

高通方案 **软硬件耦合深**，问题常跨 **CNSS + 固件 + IPA**。先确认 **BSP 发布说明** 中的 **已知问题（KNOW ISSUE）** 列表，再深入驱动 diff。与 **非高通平台** 对比时，勿假设 **IPA/QRTR** 存在，应回到 **通用 netdev + QMI** 模型。

