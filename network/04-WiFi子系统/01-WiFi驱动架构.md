# Linux WiFi 驱动架构

Linux 无线网络栈自上而下大致为：**用户空间（wpa_supplicant/hostapd）** ↔ **nl80211（Netlink）** ↔ **cfg80211** ↔ **mac80211（Soft MAC）** ↔ **厂商驱动**；部分 **Full MAC** 方案在驱动内实现更多 MLME，与 mac80211 关系较弱或采用私有 ioctl。理解边界有助于排错与选型。

## 用户空间与 nl80211

**wpa_supplicant** 处理 STA 关联、企业认证（802.1X）、WPS 等；**hostapd** 提供 AP 能力。二者通过 **libnl** 与内核 **Generic Netlink** 族 `nl80211` 通信。`iw` 命令同样走 nl80211。若 `iw dev` 无输出，多为 **cfg80211 未注册 wiphy** 或驱动未加载。

## cfg80211 与 wiphy

**cfg80211** 注册 **无线物理设备（wiphy）**，管理 **regulatory**（国家码）、**扫描缓存**、**信标与频率约束**。驱动通过 `wiphy_register` 暴露能力：`interface combinations`、支持的 band、cipher、AKM 等。回调 **cfg80211_ops** 中实现 `scan`、`connect`、`disconnect`、`start_ap` 等（具体由 mac80211 或 Full MAC 映射）。

## mac80211 与 ieee80211_hw

**mac80211** 实现 **802.11 MAC** 层大部分逻辑：加密（依赖 crypto API）、省电、聚合、offchannel 操作。驱动注册 `ieee80211_alloc_hw`，填充 `ieee80211_ops`：`tx`、`start`、`stop`、`add_interface`、`configure_filter`、`bss_info_changed` 等。硬件队列通过 `ieee80211_tx_status` 报告结果。**ieee80211_hw** 标志位声明硬件 offload 能力（如硬件加密、短前导）。

## Full MAC vs Soft MAC

**Soft MAC**：mac80211 主导，驱动偏 **传输帧与中断**。**Full MAC**：固件完成关联/扫描，驱动多转发命令与事件，有时仅暴露 **wlan0** 与有限 nl80211。手机类芯片常见 Full MAC；开源友好芯片多走 mac80211。

## 固件与 API 版本

多数 WiFi 芯片需 **firmware**（`lib/firmware/...`）。固件与 **内核驱动 API 版本** 不匹配会导致 **probe 失败** 或 **频繁掉线**。厂商 BSP 常固定 **wireless-regdb** 与 **crda** 行为，跨境出货需合规审查。

## 虚拟接口与 monitor 模式

**NL80211_IFTYPE_STATION/AP/ADHOC/MONITOR** 等决定接口行为。**Monitor** 用于抓 802.11 无线帧（`tcpdump -i wlan0mon`），需驱动支持 **FCS in payload** 等标志。AP+STA **并发** 受 `valid_interface_combinations` 限制，超出返回 **-EINVAL**。

## 密钥与加密路径

**CCMP/GCMP、SAE（WPA3）** 等密钥由 **cfg80211/mac80211** 与 **硬件加速** 协同。若硬件仅支持 **WEP** 级能力而宣称 WPA3，会出现 **关联失败**。`ieee80211_key_conf` 与 `set_key` 回调路径需对照芯片手册。

## 与 cfg80211 测试模式

**testmode** 接口供厂商工厂 **RF 校准** 与 **产测** 下发 vendor 命令，用户空间需匹配 **私有 nl80211 属性**。主线驱动可能默认关闭；打开时注意 **GPL export** 与 **安全边界**，避免将校准接口暴露给未授权进程。

## 小结

排障时先判断 **nl80211 是否可用**，再查 **dmesg 固件加载** 与 **regulatory**。二次开发优先基于 **mac80211 驱动模板** 阅读 `drivers/net/wireless` 下同类芯片实现。与以太网对比时牢记 **无线链路质量**、**监管** 与 **天线环境** 是额外变量；同一套软件在 **实验室屏蔽箱** 与 **卖场干扰环境** 表现可能完全不同。

