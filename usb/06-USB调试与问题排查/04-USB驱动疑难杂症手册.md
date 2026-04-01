# USB 驱动疑难杂症手册（实战调试）

本文面向 Linux/Android 嵌入式 USB Host、Gadget、Type-C/PD 与高通 DWC3 场景的实战排障，强调**工具链、关键日志、典型故障闭环**。

---

## 一、调试工具与用法要点

### 1. `lsusb` / `lsusb -v`

- **用途**：快速确认设备是否被枚举、VID/PID、bcdUSB、配置/接口/端点拓扑。
- **实战**：`lsusb -t` 看树形拓扑与速度（480M/5000M 等）；`lsusb -v -d vid:pid` 拉全量描述符，核对 **bMaxPacketSize0、bConfigurationValue、端点类型（Bulk/Interrupt/Isoch）** 是否与固件一致。
- **注意**：无设备节点时先看 `lsusb` 是否为空，区分「控制器未工作」与「设备未响应」。

### 2. `usbmon`（内核 USB 流量）

- **启用**：`modprobe usbmon`，读 `/sys/kernel/debug/usb/usbmon0u`（或按总线编号选择）。
- **解读**：URB 提交/完成、状态码、长度；配合 **timestamp** 看超时与重试。
- **局限**：高速/超高速下数据量大，建议先 **过滤特定总线/设备** 或缩短复现步骤。

### 3. Wireshark USB 抓包

- **场景**：需要图形化过滤、与上层协议（Mass Storage、CDC 等）对照时。
- **要点**：Linux 上常结合 usbmon 导出；关注 **SETUP 包、状态阶段、STALL、NAK 风暴**。
- **技巧**：先锁定 **控制传输失败** 还是 **Bulk 断流**，再下钻端点。

### 4. `/sys/kernel/debug/usb/` 与 `devices`

- **devices**：`cat /sys/kernel/debug/usb/devices` 得文本化拓扑与驱动绑定（`Driver=`）。
- **其他**：部分平台有 **usb_hcd** 相关统计；DWC3 还可结合 **PHY/模式** 的 debugfs（视内核版本与 Kconfig）。

### 5. `cat /sys/bus/usb/devices/usb*`

- **典型路径**：`authorized`、`speed`、`urbnum`、`removable`、`product/manufacturer`（若可读）。
- **用途**：脚本化巡检 **当前速度、授权策略、是否 root hub**；与 `dmesg` 中枚举顺序交叉验证。

---

## 二、关键日志与关注点

| 类别 | 典型关键字 / 行为 | 说明 |
|------|-------------------|------|
| **枚举** | `new full-speed USB device`、`config #1`、`interface`、`binding` | 地址分配、SET_ADDRESS、GET_DESCRIPTOR |
| **描述符** | `can't read descriptors`、`invalid descriptor`、`bogus` | 长度/类型错误、固件或电气问题 |
| **Reset** | `reset`、`USB disconnect`、`port reset` | 端口/设备复位、EMI/供电不稳可诱发 |
| **Suspend/Resume** | `suspend`、`resume`、`remote wakeup` | 电源管理、Type-C 角色与 PHY 状态联动 |

建议 **`dmesg -w`** 复现同时开 **`logcat`（Android）** 中与 **UsbDeviceManager、charging** 相关 tag。

---

## 三、疑难杂症（现象 → 日志 → 排查 → 解决）

### 1. 枚举失败

- **现象**：设备上电后 `lsusb` 无对应项，或反复 `unable to enumerate`。
- **日志**：`device not accepting address`、`error -71/-110`、描述符读取超时。
- **排查**：换线/换口/测电压；`usbmon` 看是否无响应；Host 口测量 **D+/D-**；检查 **VBUS 能力与负载**；核对 **时钟/PHY refclk** 与 DTS `dr_mode`。
- **解决**：修复供电与信号完整性；更新固件描述符；修正 **extcon/Type-C** 路由使 Host 模式与 VBUS 一致；DWC3 上确认 **USB2/SS PHY** 初始化顺序。

### 2. 传输中断 / 随机断开

- **现象**：大文件拷贝中断、UAC 卡顿、CDC 断连。
- **日志**：`usb X-Y: reset`、`I/O error`、`URB status -32/-104`。
- **排查**：`usbmon` 看 **NAK/超时** 比例；检查 **USB 隔离与线缆质量**；CPU 频率与 **DMA 一致性**；是否 **autosuspend** 过早。
- **解决**：调整 **usbcore autosuspend**；关省电实验验证；驱动层 **重试/清零 halt**；硬件上加强屏蔽与端接。

### 3. Gadget 配置失败

- **现象**：ConfigFS 写入失败，`/dev/usb_gadget/...` 无法 bind UDC。
- **日志**：`UDC not found`、`can't bind`、`composite` 注册失败。
- **排查**：`ls /sys/class/udc`；`configfs` 是否挂载；**function 与 maxpacket/端点冲突**；是否已有 **占用 UDC** 的 legacy g_ 模块。
- **解决**：卸载冲突模块；按顺序 **mkdir/config/link**；核对 **bMaxPacketSize** 与 **isoc 带宽**；Android 上检查 **USB 角色** 与 **init 脚本**。

### 4. Type-C 角色切换异常

- **现象**：OTG 不识别外设、DRP 卡在 device、插入方向敏感。
- **日志**：`tcpm`、`typec`、`extcon` 状态跳变；`dwc3` role 打印。
- **排查**：`cat /sys/class/typec/.../data_role`、`power_role`；CC 引脚与 **Rp/Rd**；**firmware** 与 **PD policy**。
- **解决**：修正 **设备树 extcon 映射**；更新 **Type-C 控制器固件**；DWC3 **otg 配置** 与 **SS 切换** 与 schematics 对齐。

### 5. PD 协商失败

- **现象**：充电功率不对、反复重协商、Source/Sink 不稳定。
- **日志**：`pd`、`tcpm`、`ucsi` 错误码；充电器能力 **PDO** 不匹配。
- **排查**：抓 **PD 日志**（平台相关 debugfs）；确认 **cable eMarker**；温度与 **Rds(on)** 导致压降。
- **解决**：调整 **PDO/PPS** 策略；修线材；驱动侧 **重试与 debounce**；硬件 **VBUS 过流保护** 阈值。

### 6. USB 3.0 降速（只跑在 High-Speed）

- **现象**：`lsusb -t` 显示 **5000M** 未生效，仅 **480M**。
- **日志**：`LTSSM`、`link training`、`warm reset`、**SS 禁用** 相关打印。
- **排查**：**SS 通道** SI；**redriver/retimer**；BIOS/设备树 **usb3_disable**；**hub** 级联深度；**LPM/U1U2** 兼容性。
- **解决**：硬件 SI 调参；关闭实验性 **U1/U2**；更新 **hub 固件**；DWC3 检查 **SSP PHY** 与 **pipe_clk**。

---

## 四、高通 DWC3 调试要点

1. **双 PHY 模型**：USB2 PHY + SSP PHY（或组合 PHY）；确认 **初始化与 power sequencing** 与 QMP/Combo 文档一致。
2. **模式**：Host/Device/OTG 由 **DRD + extcon** 决定；异常时优先 **角色与 VBUS 一致性**。
3. **时钟**：`bus_clk`、`ref_clk`、`pipe**` 缺失会导致 **间歇枚举**；用 **clk summary** 与 **debugfs** 核对。
4. **Errata**：查阅对应 **SoC 勘误表**，部分版本需 **quirks**（复位时序、LPM 等）。
5. **软件栈**：Android 上 **UsbPortManager + Type-C** 与内核 **dwc3-qcom** 需版本匹配；升级 **kernel + modem 侧无直接替代**，但 **TZ/XBL** 中 USB 相关策略可能影响启动枚举。

---

## 五、排障流程速查

1. `dmesg` 定阶段：**供电 → 检测 → 枚举 → 类驱动绑定 → 传输**。
2. `lsusb -t` + `/sys/bus/usb/devices` 定 **速度与拓扑**。
3. **usbmon** 定 **控制传输 vs 批量/中断**。
4. **硬件二分**：线、口、HUB、目标设备。
5. **DWC3/Type-C**：**extcon + tcpm + dwc3** 三角对齐后再改驱动参数。

---

## 六、枚举日志分段解读（实战）

**阶段一：端口检测。** 主机控制器在 D+/D- 上检测到上拉后，打印低速/全速/高速能力相关提示；若此处无任何打印，优先怀疑 **VBUS、连接器、PHY 未上电** 或 **dr_mode 配成 device-only**。**阶段二：地址分配。** `SET_ADDRESS` 成功后才会进入稳定地址；若反复 `device descriptor read/64, error -71`，多为 **信号完整性差、设备固件卡死、或主机端口供电不足**。**阶段三：GET_DESCRIPTOR。** 标准设备描述符、配置描述符、字符串依次读取；`wTotalLength` 不匹配会导致 `skipped invalid configuration`。**阶段四：SET_CONFIGURATION 与驱动绑定。** 类驱动（`usb-storage`、`cdc_acm` 等）claim 接口；若枚举完成但无 `/dev` 节点，需看 **权限、udev 规则、与接口 altsetting**。

将 **`dmesg -T`** 时间戳与 **usbmon** 同一时间段对齐，可快速判断是 **主机无发包** 还是 **设备无应答**。Android 上建议同时保留 **`bugreport`** 中的 **last kernel log**，避免复现后环形缓冲被冲掉。

---

## 七、USB reset 与 suspend/resume 联合分析

**端口复位（port reset）** 常见于 **EMI、接触不良、设备内部看门狗**；日志里常紧跟 **重新枚举**。若复位仅发生在 **屏幕关闭或 CPU 降频** 后，需怀疑 **PHY 供电域** 与 **runtime PM** 的竞态，可临时 `echo on > /sys/bus/usb/devices/.../power/control` 做对比试验。**设备级 reset** 可能由类驱动发起（例如 Mass Storage 的 `Bulk-Only Reset`），要与 **总线复位** 区分。

**Suspend** 路径上，若设备声明 **remote wakeup**，主机应在 **resume** 后恢复管道；部分 Gadget 在 **UDC stop** 时未正确 **flush**，会导致 Host 侧 **URB -ENOENT**。**Resume 慢** 常与 **Type-C mux** 切换、**SSP PHY retrain** 相关；可在 `dmesg` 中搜索 **resume complete** 与 **USB3** 关键字比对耗时。高通 **DWC3** 平台若同时启用 **DisplayPort Alt Mode**，注意 **SBU/CC** 与 **USB3 lane** 复用策略是否在固件层一致。

---

## 八、工具组合与脚本化建议

日常巡检可脚本化读取 **`/sys/bus/usb/devices/*/speed`** 与 **`authorized`**，发现 **未授权设备** 或 **速度异常降级** 即告警。抓包时先用 **`lsusb -t` 锁定总线号**，再 `cat /sys/kernel/debug/usb/usbmon<X>u`，避免全总线刷屏。Wireshark 中过滤 **URB 状态** 非零项，可迅速定位 **STALL** 与 **协议违规**。

---

## 九、补充案例：Hub 级联与供电预算

**现象**：单设备直连正常，经 **无源 Hub** 后枚举不稳。**日志**：`Not enough power`、`device descriptor read/8, error -110`。**排查**：计算 **各下游设备单位负载** 是否超过 Hub **per-port budget**；测 **VBUS 跌落**。**解决**：换 **自供电 Hub**；减少级联深度；在固件侧降低 **远程唤醒** 与 **高功耗接口** 同时开启的概率。

---

## 十、分层调试思想与批次性缺陷

现场调试 USB 主机兼容性时，建议把现象拆成 **物理层、链路层、协议层、类驱动层** 四类问题分别验证。物理层先看 **供电是否稳定、参考地是否干净、D+/D- 共模噪声** 是否异常；链路层观察 **复位、速度协商、挂起与恢复** 是否成对出现；协议层用 **标准描述符与类请求** 对照规范，必要时用 **usbmon** 核对每一个控制传输的阶段；类驱动层则关注 **端点队列、URB 生命周期与错误恢复路径**。高通平台的 **Type-C 与 PMIC** 常常参与 **VBUS 过流检测与路径切换**，若忽略 PMIC 侧记录，容易误判为纯软件问题。

**Wireshark** 适合对 **Mass Storage 的 CBW、CSW、BOT reset** 进行帧级对齐；**CDC ACM** 则要关注 **DTR、RTS** 与 **通知端点**。**Gadget 复合设备** 在接口较多时可能出现 **端点资源耗尽**，需在固件里合理分配 **双向端点** 并核对 **bAlternateSetting** 的带宽声明。Host 侧若启用激进的 **USB 自动休眠**，某些大流量设备可能在 **空闲窗口被误睡**，恢复时出现短暂 **STALL**，可通过 **sysfs** 调整 **autosuspend 延迟** 或在驱动里声明 **不适合远程唤醒** 的行为。

量产阶段建议在 **低温、高温、限压** 三种条件下各跑一轮 **热插拔与拷贝耐久**，把失败样本的 **`lsusb`、描述符与 usbmon 片段** 归档。Android 产线还应核对 **init.rc 与 sepolicy** 是否阻止特定 **VID** 访问，用户态常表现为 **权限拒绝** 而非内核报错。保留 **golden 主机与 golden 线缆**，回归测试以同一套硬件为基准，避免 **硬件漂移** 掩盖软件回归。

**DWC3** 寄存器级调试仅在 **厂商支持或文档充分** 时进行；普通项目应优先核对 **时钟树、PHY 模式、电源域释放顺序**。**USB3 训练失败** 除 SI 外，常见疏漏是 **redriver 配置未初始化** 或 **极性翻转与布线不一致**。**PD 协商失败** 有时是 **eMarker 上报电流过低**，Source **主动限功率**，表现为 **充电慢** 而非完全不能充。闭环结论应写明：**根因类别、修复手段、验证范围、残留风险**。

---

## 十一、错误码与 Android 侧注意

**-71** 多指向 **协议或电气异常**；**-110** 多指向 **超时与无响应**；**-32** 常与 **halt、断开** 相关；**-108** 多与 **控制器关闭、模块卸载** 相关。Android 需同步记录 **开发者 USB 选项、默认充电配置、MTP/PTP**，以及 **低温电池保护限流** 导致的 **间接欠压**，此类问题易被误判为 **外设兼容性差**。

---

## 十二、综合演练：从现象到证据链

一次完整的 USB 疑难闭环，建议至少包含：**复现步骤视频或文字**、**三次以上连续 `dmesg` 片段**、**`lsusb -v` 与 `lsusb -t`**、**关键时段 usbmon 文本或 pcap**、**线材与 Hub 型号**、**对比样机编号**。若涉及 **Type-C**，附加 **`/sys/class/typec` 下角色与电源状态导出**。若涉及 **充电功率**，附加 **PDO 列表与温升曲线**。交付给硬件同事时，把 **错误码、发生时刻、是否可二分定位到线/口/设备** 写清，可显著缩短 **来回扯皮** 周期。

---

## 十三、读 `/sys/kernel/debug/usb/devices` 的习惯

该文件把 **拓扑、速度、驱动绑定、端点** 以文本方式展开，适合粘贴到问题单。熟练后可用脚本解析 **`T:`、`B:`、`I:`、`E:`** 行，与 **`lsusb -v`** 互证。若 **`Driver=(none)`** 但枚举已完成，多为 **类驱动未编译进内核或未装载**；若 **`MaxPower` 异常大**，核对 **配置描述符** 是否被固件写错。结合 **`cat /sys/bus/usb/devices/usb*/product`** 可在无图形界面时快速区分 **内置 Hub 与下游设备**。

---

## 十四、Wireshark 与 usbmon 导出协作

将 **usbmon 原始流** 导入 Wireshark 后，善用 **显示过滤器** 缩小到 **特定设备地址** 与 **端点号**，避免在海量 URB 中迷失。对比 **IN 与 OUT** 方向可快速发现 **单向断流**（常见于 **隔离器方向接反** 或 **PHY 半死**）。保留 **一次完整复现** 的 pcap，往往比 **十段零散 dmesg** 更有说服力。

---

*文档版本：实战汇编，可与同目录《常用调试工具》《实战问题案例集》对照阅读。*
