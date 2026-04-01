# 蓝牙 BringUp 实战

## 流程概览

上电 → 控制器复位释放 → （可选）固件下载 → **hciattach/btattach** 或内核驱动绑定 → `hciconfig hci0 up` → `bluetoothctl power on` → **scan/pair**。

## DTS 要点

**UART**：`pinctrl` 指定 TX/RX/RTS/CTS，`status` 与 WiFi combo 协调；**clock** 与 ** baud** 与芯片要求一致。**enable-gpios** 控制 BT 电源或 **reg-on**。错误 **rts-gpios** 极性导致 **无法下载固件**。

## hciconfig / hcitool 验证

`hciconfig -a` 看 **UP RUNNING**、`Class`、`ACL MTU`。`hcitool scan` 测 **经典蓝牙** 发现。`hcitool lescan` 测 **BLE**（旧工具；新环境推荐 `bluetoothctl scan on`）。

## 配对与传输测试

`bluetoothctl pair MAC`、`trust`、`connect`。传文件用 **OBEX** 或自定义 **SPP/RFCOMM** 应用。音频测 **A2DP 播放** 是否卡顿；卡顿优先查 **USB 带宽** 或 **WiFi 并发**。

## 常见问题

| 现象 | 排查 |
|------|------|
| hci0 不出现 | 供电、UART 接线、驱动未编进内核 |
| 固件 timeout | 波特率、流控、固件路径 |
| 能 scan 不能 pair | 配对模式、IO capability、SM 配对表 |
| 与 WiFi 同时劣化 | 天线隔离、PTA、驱动共存参数 |

## btmon 使用提示

`btmon` 以人类可读格式打印 **HCI、ACL、SCO** 流量，适合与 **Wireshark 抓空口** 对照。高流量场景注意 **丢日志**；可写入文件后离线分析。

## 量产测试建议

**BD_ADDR 烧录**、**射频一致性**（传导与辐射）、**配对列表擦除** 流程应写入 **产测脚本**。OTA 升级后验证 **蓝牙协议栈版本** 与 **控制器固件** 匹配矩阵。

## 串口参数核对清单

- 初始波特率（常见 115200 或芯片要求值）  
- 8N1 与 **无 XON/XOFF 软件流控**（除非协议要求）  
- **RTS/CTS** 接线与 DTS `rts-gpios` 极性  
- 下载固件阶段是否需 **切换高波特率**  
- **UART DMA** 与 **flush** 是否在驱动中正确处理  

## OTA 后回归项

蓝牙地址、校准、**PID/VID**（USB）是否在升级后被 **错误覆盖**；**配对列表** 是否因 **文件系统格式化** 丢失导致用户感知为「连不上」。建议在 **发布说明** 中明确 **是否需清除配对** 与 **是否更换 BD_ADDR**。

## 与 WiFi 联合压测

同时进行 **WiFi iperf** 与 **BLE 吞吐/音频**，记录 **HCI 超时率** 与 **WiFi retry**。若劣化明显，优先向芯片厂索取 **共存参数包** 与 **推荐天线布局**，而非盲目提高发射功率。

## 经典音频问题备忘

**A2DP 卡顿** 若伴随 **HCI ACL 重传** 上升，多为 **2.4 干扰或 ACL 缓冲区过小**。**HFP 断续** 检查 **eSCO 参数** 与 **时钟漂移**；部分平台需在 **codec 侧** 调 **PLC（丢包隐藏）**。日志中 **SBC bitpool** 协商失败时回退 **更低码率** 可验证。

## 安全与可见性

公共场所测试 **BLE 广播** 时避免广播 **敏感设备名** 或 **可识别 UUID**；产测 **SPP 透传** 默认口令需关闭或仅限 **工厂模式**。合规团队可能要求 **配对日志** 可审计，提前设计 **rotate 与脱敏**。

## 串口控制台与蓝牙复用

同一 UART 若被 **console** 与 **HCI** 共用，需 **bootloader 阶段释放** 或 **pin mux 切换**；否则出现 **内核打印打断 HCI 帧** 的 **校验错误**。工业板推荐 **独立调试串口**，蓝牙 UART 专用。

## 小结

**HCI 超时** 优先怀疑 **物理层与固件**；**配对失败** 多看 **用户空间配置**。保留 **btmon** 日志可大幅提升与芯片厂沟通效率。量产 **RF 测试** 与 **认证模式** 往往需 **关闭省电** 或 **固定发射功率**，与日常用户体验配置分离存放。

