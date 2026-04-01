# UFS 协议与架构

## 概述

**UFS（Universal Flash Storage）** 是 **JEDEC** 定义的 **高性能嵌入式存储** 标准，目标是在 **功耗可控** 的前提下超越 **eMMC** 的 **顺序与随机性能**。物理上采用 **MIPI M-PHY** 与 **UniPro** 协议栈，逻辑上重用 **SCSI 命令集** 与 **多队列** 思维。旗舰手机、部分 **汽车座舱** 与 **高端平板** 已广泛采用 **UFS2.x/3.x/4.x**。理解 **分层模型**、**LU 与 RPMB**、**链路与电源状态** 是阅读 **UFSHCD 日志** 与 **器件交互** 的基础。

## 核心概念

**分层栈**：自顶向下依次为 **应用/SCSI 中间层** → **UTP（传输层，UPIU）** → **互联层 UniPro（L1.5/L2/L3）** → **M-PHY（HS/LP）** → **介质与内部控制器**。**UIC（UniPro 控制）** 用于 **DME** 属性访问，配置 **链路速率档（Gear）**、**Lane** 数、**端点** 等。

**SCSI 语义**：**READ(10)/WRITE(10)**、**UNMAP**、**START STOP UNIT**、**TEST UNIT READY** 等命令经 **UTP** 传输。**任务管理** 与 **查询**（**INQUIRY**、**READ CAPACITY**）与 **SBC** 设备一致，便于内核复用 **SCSI 栈**。

**设备描述符与配置描述符**：**Device Descriptor** 给出 **UFS 版本**、**厂商**、**bNumberLU** 等；**Geometry Descriptor** 描述 **容量**；**Unit Descriptor** 描述各 **LU** 的 **逻辑块大小**、**写保护**、**boot 属性**。**Query Request** 在 **UIC** 与 **UTP** 两侧均有使用场景。

**电源与链路**：**UFS** 定义多种 **电源模式**（如 **Active、Sleep、PowerDown** 等，随版本细化），并与 **M-PHY HS/LP**、**Hibernate（H8）** 协同。**Auto-H8** 可在 **空闲** 时降低链路功耗，但不当配置可能引起 **延迟尖峰** 或 **唤醒失败**。

**RPMB**：**Replay Protected Memory Block** 通过 **鉴权帧** 与 **写计数器** 防重放，用于 **安全存储**。**用户态不可随意挂载**，需 **内核/TEE** 支持。

## 架构图（ASCII）

```
 +-----------+     +----------------+     +-------------+
 |  App/VFS  |---->| SCSI 中层      |---->| UFSHCD/UTP  |
 +-----------+     +----------------+     +------+------+
                                                 | UPIU
                                                 v
                                          +-------------+
                                          | UniPro L2/L3 |
                                          +------+------+
                                                 |
                                                 v
                                          +-------------+
                                          |   M-PHY     |
                                          +------+------+
                                                 |
                                                 v
                                          +-------------+
                                          | UFS Device  |
                                          | FTL + NAND  |
                                          +-------------+
```

## 代码示例（概念：Query）

```c
/* 内核 ufshcd 内通过 query 读 descriptor（示意） */
/* ufshcd_read_desc_param(hba, QUERY_IDN_DEVICE, 0, 0, buf, len); */
```

实际调用需符合 **当前内核 ufshcd API** 与 **错误重试策略**。

## 命令示例

```bash
# 内核日志：链路、Gear、错误
dmesg | grep -i ufs

# sysfs（路径因平台而异）
ls /sys/bus/scsi/devices/ | head
```

## 实用技巧

- **先确认 LU 枚举**：无 **sd 磁盘** 时，区分 **链路未起** 与 **SCSI 扫描失败**：前者 **PHY/时钟**；后者 **固件描述符**。
- **Gear 与 PCB**：**高 Gear** 需要 **良好 SI**；降级 **PA_ActiveTxGear** 可验证 **稳定性**。
- **H8 调试**：若 **随机卡顿**，尝试 **关闭 Auto-H8** 做 **A/B** 对比（注意 **功耗**）。

## 小结

**UFS** 是 **串行化、SCSI 化** 的 **移动存储** 标准。**UniPro/M-PHY** 负责 **链路与功耗**，**UTP** 负责 **命令事务**。后续章节将展开 **UFSHCD 驱动结构** 与 **性能特性（TurboWrite/HPB）**。
