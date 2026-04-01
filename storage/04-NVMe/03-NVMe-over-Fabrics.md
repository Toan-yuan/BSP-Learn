# NVMe over Fabrics

## 概述

**NVMe-oF（NVMe over Fabrics）** 将 **NVMe 命令集** 扩展到 **网络 Fabrics**，使 **远程 NVMe 命名空间** 像 **本地块设备** 一样工作。常见传输：**RDMA（RoCE/iWARP）**、**FC**、**TCP**。数据中心用于 **解耦计算与存储**、**多路径** 与 **高可用**；嵌入式直接用到较少，但 **Android/服务器混合架构** 与 **调试转储** 可能接触 **NVMe-TCP** 或 **initiator**。

## 核心概念

**NVMe 传输绑定**：在 **本地 PCIe** 上，**NVMe 命令** 走 **Doorbell**；在 **Fabrics** 上，命令封装为 **Capsule** 经 **网络帧** 传输，**完成** 同样回传。**主机侧** 使用 **nvme-fabrics** 子系统与 **host 驱动**（如 **nvme-tcp**）。

**Discovery**：**Discovery Controller** 提供服务列表；**Connect** 建立 **队列** 与 **身份验证**（若启用）。

**多路径**：**ANA（Asymmetric Namespace Access）** 描述 **优化/非优化路径**，与 **多控制器** 拓扑配合。

**安全**：**TLS**（**NVMe/TCP**）、**IPsec**、**CHAP/DH-CHAP** 等按部署选择。

## 架构图（ASCII）

```
 +--------+       Fabric        +--------+
 | Host   |  TCP/RDMA/FC        | Target |
 | nvme-fabrics                 | (spdk / kernel) |
 +---+----+                      +---+----+
     |                               |
     v                               v
  /dev/nvme1n1  <--- 远程命名空间映射 --->  Backend SSD
```

## 代码示例（nvme-cli 连接示意）

```bash
# 示例：TCP（需内核 CONFIG_NVME_TCP 与对端 target）
nvme discover -t tcp -a 192.0.2.1 -s 4420
nvme connect -t tcp -n nqn.2016-06.io.spdk:cnode1 -a 192.0.2.1 -s 4420
```

## 命令示例

```bash
nvme list-subsys
nvme disconnect -n nqn.2016-06.io.spdk:cnode1
```

## 实用技巧

- **MTU 与延迟**：**大包** 与 **网络缓冲** 影响 **吞吐**；**跨 DC** 注意 **RTT** 对 **QD** 的隐含要求。
- **与本地 NVMe 混用**：**设备名序号** 随 **连接顺序** 变化，**脚本** 应用 **UUID/WWID** 识别。

## 小结

**NVMe-oF** 保留 **NVMe 语义** 并替换 **传输介质**。嵌入式工程师了解其 **基本概念** 有助于 **阅读云侧架构** 与 **分布式存储** 文档；深度开发需结合 **具体 transport** 与 **target 实现**。
