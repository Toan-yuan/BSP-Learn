# WiFi 驱动开发要点

WiFi 芯片与主机连接方式包括 **SDIO、USB、PCIe、SPI（低速）** 等。驱动需处理 **总线电源管理、中断或轮询、固件下载、环缓冲** 与 **mac80211 回调**。本章概括 STA/AP 流程与 WiFi 6/6E/7 相关特性在软件上的落点。

## 总线类型对比

**SDIO**：嵌入式最常见，注意 **块大小、时钟、1/4 bit 模式** 与 **mmc 核心** 电源事件。**USB**：热插拔友好，高吞吐需 **USB3** 与合适端点。**PCIe**：低延迟高带宽，常见于笔记本网卡与高端模块；需处理 **ASPM** 与 **D3cold**。总线层稳定是 WiFi 不卡顿的前提；SDIO 上 **CRC 错误** 常指向供电或布线。

## 扫描与关联（STA）

用户发起扫描 → 驱动 **offchannel** 或硬件扫描 → 上报 **bss** 列表 → 选择 SSID → **auth/assoc** 交换 → **4 次握手**（WPA/WPA2）→ 数据端口开放。驱动需正确报告 **IE（Information Element）**、**signal**、**frequency**。漫游由 **wpa_supplicant** 或内核 **802.11r/k/v** 能力触发，取决于实现与固件。

## AP 模式与 hostapd

**start_ap** 配置 BSSID、信道、加密、Beacon 间隔。驱动在 **add_interface** 中区分 **NL80211_IFTYPE_AP**。多 BSS（MBSSID）需检查 **interface combinations**。DFS 信道要求 **CAC**（信道可用性检查），驱动/固件须支持雷达检测事件上报；否则 hostapd 会拒绝选频。

## P2P 与 WiFi Direct

**P2P** 依赖 **offchannel** 与 **remain-on-channel** 协调发现与协商。驱动需实现准确的 **ROC** 超时与 **帧过滤**，否则出现 **GO Negotiation 失败**。与 STA 并发时注意 **时隙** 与 **固件策略**。

## WoWLAN

**WoWLAN** 允许休眠主机由 **魔术包、模式匹配、断开重连** 等唤醒。需 **ACPI/设备树** 唤醒 GPIO、驱动 **suspend 中保持固件低功耗监听**。调试注意 **USB autosuspend** 与 **mmc host** 冲突导致 **假死**。

## WiFi 6 / 6E / 7 特性（软件视角）

**HE（802.11ax）**：TWT、OFDMA、BSS Color；驱动声明 HE cap IE 与硬件能力。**6 GHz**：额外 **PSC** 与监管。**EHT（802.11be）**：MLO 多链路，需多 `iface` 协同与 **link id**。许多能力在 **固件** 中实现，驱动主要 **透传与错误处理**。

## 调试与 tracing

`CONFIG_MAC80211_DEBUGFS` 打开后可在 `debugfs` 查看 **站信息、聚合状态**。`tracepoints` 配合 **ftrace** 分析延迟。闭源固件场景下，**host 日志 + 空口抓包** 常是关键。

## 认证与 FIPS（提示）

企业或政府项目可能要求 **FIPS 140** 合规密码模块；WiFi **企业版 EAP** 与 **WPA3** 套件选择需与安全团队对齐。驱动侧主要确保 **硬件加速 cipher** 与 **软件 fallback** 行为符合策略，不在日志中打印 **PMK/MSK** 等敏感派生密钥。

## 日志级别与现场抓取

产线 **老化** 与 **客户现场** 日志策略不同：`-dd` 级别日志体积巨大，应 **轮转** 并 **脱敏 SSID/密码**。建议封装 **一键抓取**：`dmesg`、`iw phy info`、`iw dev wlan0 station dump`、`ethtool`（若共存网口）、`wpa_supplicant` 配置哈希校验。问题复现后第一时间冻结 **固件与内核 git SHA**，避免「修了 A 版本、报的是 B 版本」。

## 小结

WiFi 驱动开发 **大部分工作量在调通总线与固件接口**，其次才是 mac80211 语义对齐。参考同总线、同厂商主线驱动；用 `iw phy`、`wpa_supplicant -dd` 获取详细状态。性能问题勿忽视 **总线省电**、**TCP 窗口** 与 **应用层缓冲** 对无线抖动的放大效应；对比测试务必 **固定距离与信道** 并记录 **RSSI**。
