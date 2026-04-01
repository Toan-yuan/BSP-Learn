# WiFi BringUp 实战

本章整理从 **驱动移植** 到 **连接与吞吐测试** 的实操顺序，以及常见故障模式。具体寄存器与路径因芯片而异，需对照厂商发布包与内核版本。

## 驱动与内核版本

将厂商补丁按 **子系统拆分**（mac80211、固件、DTS），尽量 **rebase 到目标 LTS**。开启 `CONFIG_CFG80211`、`CONFIG_MAC80211`、对应 `CONFIG_WLAN_VENDOR_*`。模块依赖 `cfg80211`、`mac80211`，`modprobe` 顺序错误会提示 **unknown symbol**。

## DTS 常见配置

声明 **WL_REG_ON**、**WL_HOST_WAKE** 等 GPIO；**clocks** 含 **WiFi 参考时钟**；**interrupts** 为 OOB 中断（部分 SDIO 用 **in-band**）。`wifi` 节点 `compatible` 匹配驱动，`mmc` 或 `usb` 父节点带宽与时钟需满足 **HS200/UHS** 或 **USB3**。天线 **RFKILL** 极性搞反会导致 **软关闭永久不可用**。

## 固件部署

将 `.bin` 固件放入 `/lib/firmware/厂商路径`，或与 `firmware_class` 指定的自定义目录一致。`dmesg` 出现 **Direct firmware load failed** 时检查 **文件名大小写** 与 **initramfs** 是否包含固件。

## wpa_supplicant 配置示例（WPA2-PSK）

```text
network={
    ssid="YourSSID"
    psk="YourPassphrase"
    key_mgmt=WPA-PSK
}
```

执行 `wpa_supplicant -B -i wlan0 -c /etc/wpa_supplicant.conf`，再 `dhclient wlan0` 或 `udhcpc -i wlan0`。静态 IP 用 `ip addr add`。

## 连接测试

`iw dev wlan0 link` 查看 **BSSID、freq、signal**；`ping` 网关。`iw dev wlan0 station dump` 看 **tx bitrate、retry**。异常高 **retry** 暗示射频或信道干扰。

## 吞吐测试（iperf3）

一端 `iperf3 -s`，客户端 `iperf3 -c <server> -P 4`。对比 **有线 baseline**，若 WiFi 远低于协商速率，检查 **CPU、电源限频、天线匹配、40/80 MHz 是否启用、距离与干扰**。

## 国家码与 crda

`iw reg get` 查看当前 **reg domain**。错误嵌入 **world regulatory** 可能导致 **5 GHz 信道全禁用**。更新内核时注意 **wireless-regdb** 与 **内核内置数据库** 选项一致。

## 常见问题

| 问题 | 方向 |
|------|------|
| 扫描无结果 | 固件未加载、regulatory 限制、天线未接 |
| 关联后立即掉线 | 加密不匹配、PMF、驱动 bug |
| 仅 IPv6 通 | IPv4 路由或 NAT 未配 |
| 深睡唤醒失败 | WoWLAN 与 GPIO 极性、host wake 未接 |

## hostapd 最小示例（开放网络，仅实验）

```text
interface=wlan0
driver=nl80211
ssid=test-ap
channel=6
hw_mode=g
```

生产环境务必启用 **WPA2/WPA3** 与 **隔离策略**；开放 AP 仅用于 **隔离实验网** 验证射频与转发。

## iperf3 无线测速注意

- **服务端** 优先有线千兆，避免 **服务端 WiFi** 成为瓶颈。  
- **UDP** 测丢包时指定 `-b` 接近协商速率，观察 **jitter**。  
- **双向** `-R` 分别测，识别 **非对称干扰**（如仅上行差）。  
- **CPU** `top -H` 观察 **ksoftirqd** 是否单核打满。  

## 小结

**固件路径、监管域、总线供电** 三类问题占 BringUp 故障大半。保留 **`dmesg`、`iw phy info`、`wpa_supplicant -dd`** 日志便于厂商支持。量产前完成 **场测信道与功率** 与认证文档一致；OTA 升级后复测 **regulatory 与 BDF** 是否被错误覆盖。
