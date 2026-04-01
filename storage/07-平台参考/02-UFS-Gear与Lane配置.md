# UFS Gear 与 Lane 配置

## 概述

**M-PHY Gear** 表示 **高速模式下的速率档**，**Lane** 表示 **差分对数量**（常见 **1 或 2**）。**理论带宽** 近似与 **Gear × Lane** 成正比，但 **实际可达 Gear** 受 **PCB、连接器、器件认证、温度** 限制。**UFS 主机** 在 **Link Startup** 后与 **设备协商** 到 **双方支持的最大公共子集**。工程上需在 **规格目标** 与 **稳定性** 间折中。

## 核心概念

**PA 层属性**：**`PA_ActiveTxGear` / `PA_ActiveRxGear`**、**`PA_ConnectedTxDataLanes`** 等描述 **当前链路**。**UIC DME GET/SET** 可读取或限制（**具体权限依规范**）。

**速率表**：各 **Gear** 对应 **约 Gbps per lane**（随 **M-PHY 版本** 变化），**双 Lane** 近似 **翻倍**（扣除 **协议开销**）。

**降速策略**：**调试阶段** 在 **`link_startup_notify`** 限制 **最大 Gear** 可验证 **SI 是否为主因**。

**功耗**：**高 Gear** **动态功耗** 更高；**空闲** 时 **H8/LP** 进入深度与 **唤醒延迟** 需 **UX 评估**。

**汽车 vs 手机**：**汽车** 可能更强调 **温度范围与链路鲁棒**，**Gear 上限** 策略偏 **保守**。

## 架构图（ASCII）

```
 Host PA                    Device PA
   |  Link Startup / PWM / HS 协商
   v
 Gear_tx, Gear_rx, Lanes
   |  若 CRC/timeout --> retry / downgrade
   v
 Stable traffic (SCSI / UPIU)
```

## 代码示例（逻辑伪代码）

```c
/* 在 ufs_hba_variant_ops.link_startup_notify PRE_CHANGE：
 * ufshcd_dme_set_attr(hba, DME_LOCAL, ATTR_PA_MAXRXHSGEAR, target_gear);
 */
```

## 命令示例

```bash
# 用户态直接读 DME 较少，多在 dmesg 或厂商 debugfs
dmesg | grep -i gear
```

## 实用技巧

- **看握手日志**：**首次开机** 与 **温升后** 对比 **Gear** 是否 **回落**。
- **FPC 走线**：**可换式 FPC** **阻抗不稳** 易导致 **高 Gear 失败**。
- **EMI**：**通过速率** 与 **辐射** 相关，**认证阶段** 可能 **软件限档**。

## 小结

**Gear/Lane** 是 **UFS 性能的物理上限旋钮**。**BringUp** 时先 **求稳再求快**，用 **限档 A/B** 与 **眼图/BER**（若有）闭环，再固化 **软件默认策略**。
