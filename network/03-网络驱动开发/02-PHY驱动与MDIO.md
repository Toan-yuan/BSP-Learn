# PHY 驱动与 MDIO

**MDIO**（IEEE 802.3 Clause 22/45）是访问以太网 PHY 寄存器的串行总线。Linux **phylib** 提供 `struct phy_device`、`phy_driver` 与 **bus 匹配**；**phylink** 统一 MAC 侧链路模式与 PHY/SFP 协商，替代部分场景下的 **fixed_phy** 手写逻辑。

## MDIO 总线与设备树

MDIO 控制器常作为 **子节点** 挂在 SoC 以太网或独立 MDIO 模块下；PHY 为 `ethernet-phy@addr` 子节点，`reg` 为 PHY 地址。驱动 `of_mdiobus_register` 注册总线并创建 `phy_device`。多 PHY 板注意 **上拉与 strap** 决定地址，避免与交换机管理口冲突。

## phy_device 与 phy_driver

`phy_driver` 的 `probe` 匹配 PHY ID（`phy_id_mask`）；`config_init` 做芯片特定初始化；`config_aneg` 配置自动协商广告能力；`read_status` 读链路、速率、双工。内核主线已含大量厂商驱动；新芯片常需 **补充 `.config_init` 中的 errata**。

## phylink 链路模型

**phylink** 连接 MAC 与 PHY（或 SFP），根据 **interface**（如 `PHY_INTERFACE_MODE_RGMII`）创建 **mac_link_up/down** 回调链路。`phylink_connect` / `phylink_of_phy_connect` 从 DT 解析 PHY。MAC 侧需在 **link 变更** 时调整 **时钟、延时线、千兆/百兆模式**。SFP 场景下 **phylink** 处理 **热插拔与速率切换**。

## PHY 状态机与自动协商

上电后 PHY 进入 **自动协商**，与对端交换能力广告；成功后 **Link Up**，`phy_state_machine` 通知上层。断链时 **Link Down**，驱动应 **stop MAC TX** 或由 phylink 协调。调试可 `mii-tool`/`ethtool` 读 **BMCR/BMSR** 及扩展状态寄存器。

## Fixed PHY 与 SFP

无片外 PHY（背板直连、交换机固定端口）可用 **fixed-link** DT 属性描述假 PHY：`speed`、`full-duplex`、`pause`。`fixed_phy_register` 注册 **虚拟 phy_device**。**SFP** 通过 **i2c** 读 EEPROM 与 **phylink** 组合；光模块可能无铜 PHY，由 **PCS** 处理。

## PHY 调试要点

- MDIO 读 **PHYID1/PHYID2** 为 0xFFFF：检查 MDC/MDIO、供电、复位时序。  
- Link Up 无包：查 **RGMII 延迟**、**MAC 接口模式**、**strap 与驱动 `config_init` 是否一致**。  
- 间歇断链：电源纹波、变压器、线缆质量、EEE 兼容性；可尝试关闭 **EEE** 验证。

## Clause 45 与 Clause 22

**Clause 22** 为传统 5 位寄存器地址空间；**Clause 45**（MDIO C45）通过 **DEVAD** 访问 **MMD** 寄存器，用于 **10G、EEE、1588** 等扩展。内核 `phy_read_mmd`/`phy_write_mmd` 封装访问；设备树 **phy-connection-type** 与驱动需匹配芯片实际模式。

## 与交换机 DSA 的边界

板载 **交换机** 常走 **DSA（Distributed Switch Architecture）**，CPU 口作为 **master netdev**，端口为 **slave**。PHY 可能挂在交换机内部 MDIO，而非 CPU MDIO。此时不宜把 CPU MAC 直接 `phy-handle` 到外部 PHY；应阅读 **DSA binding** 与厂商树形结构。

## 小结

优先使用 **phylib + phylink** 而非在 MAC 驱动中散落 `phy_read`。**设备树** 正确描述 `phy-handle` 与 `phy-mode` 可减少一半 BringUp 时间。深度定制寄存器时，在 `phy_driver` 补丁中维护，便于主线化与复用。涉及交换机时请转到 **DSA** 文档与 `Documentation/networking/dsa/*`。
