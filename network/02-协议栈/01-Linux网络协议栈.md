# Linux 网络协议栈架构

Linux 内核网络子系统可粗分为 **Socket 层**、**协议层**、**设备层** 与 **驱动层**。用户空间通过系统调用进入内核，数据以 **struct sk_buff（skb）** 在各层传递，最终由 **net_device** 抽象的网络设备完成 DMA 收发。理解收包与发包路径，是阅读驱动与性能优化的前提。

## 分层视图与主要对象

**Socket 层** 提供 `struct socket` 与具体协议 `struct sock` 的绑定，文件描述符与此关联。**协议层** 包括 `AF_INET`/`AF_INET6` 下的 TCP、UDP、RAW 等，负责校验和、分片重组、状态机与端口哈希。**设备层** 维护 `net_device` 队列、Qdisc、邻居子系统与路由表查询接口。**驱动层** 实现 `ndo_start_xmit`、NAPI 轮询、`ethtool_ops` 等，与硬件环缓冲和中断交互。

并非严格对应 OSI，但可类比：**驱动+MAC** 贴近链路层底部，**IP** 为网络层，**TCP/UDP** 为传输层，**Socket** 为通向应用层的统一门面的内核侧实现。

## sk_buff 数据结构要点

`sk_buff` 承载一帧或一段报文数据，内含指向各层首部的指针：`head/data/tail/end` 管理可写缓冲区，`network_header`、`transport_header`、`mac_header` 标记偏移。克隆与共享（`skb_clone`、`skb_share_check`）影响写时复制行为。高性能路径上常配合 **页片段（frags）** 与 **page_pool** 减少拷贝。驱动收包时通过 `netdev_alloc_skb` 或 NAPI `napi_alloc_skb` 申请 skb，填充后提交 `netif_receive_skb` 或 GRO 入口。

## net_device 与发送队列

`struct net_device` 表示逻辑网卡：名称、MAC、MTU、`netdev_ops`、`ethtool_ops`、统计量、多队列 `netdev_queue` 等。发包时内核经协议栈构造 skb，进入 **qdisc**（如 fq_codel、mq）调度，最终调用 `ndo_start_xmit`。若队列满返回 `NETDEV_TX_BUSY`，上层可能触发拥塞反馈。多队列网卡通过 **RSS/XPS** 等与 CPU 亲和性协同（进阶主题见高性能章节）。

## 接收路径：中断、NAPI、协议处理

硬件收包产生中断，驱动 **关断或节流中断**，调度 **NAPI** `poll` 函数批量从环缓冲取描述符，映射或构造 skb，递交上层。常见入口为 `netif_receive_skb_core`，经 **ptype_base** 分发到以太网类型处理，再到 **ip_rcv**、**tcp_v4_rcv** 等。本机目的报文进入本地交付；转发报文走 **ip_forward** 与 Netfilter **FORWARD** 链。软中断 **NET_RX_SOFTIRQ** 承载大量协议处理，与 CPU 负载密切相关。

## 发送路径：Socket 到硬件

应用 `write`/`send` 经 Socket 进入 `tcp_sendmsg` 或 `udp_sendmsg`，构造 skb，查路由得 **dst_entry** 与出接口，经 **ip_queue_xmit** 封装 IP 头，二层 `dev_queue_xmit` 选路邻居解析（ARP），封装以太头，进入驱动 `ndo_start_xmit`。卸载特性（校验和、TSO）可能将部分工作推迟到网卡。

## 与调试相关的内核配置

开发阶段可启用 `ftrace`、`bpftrace`、**drop_monitor** 或 `net_dropwatch` 观察丢包点。`sysctl` 如 `net.core.netdev_max_backlog` 影响收包队列深度。阅读源码时建议从 `net/core/dev.c`、`net/ipv4/ip_input.c`、`net/ipv4/tcp_ipv4.c` 与具体驱动 `drivers/net/ethernet/` 对照。

## 桥接、VLAN 与网络命名空间

**bridge** 在二层转发，`br_netfilter` 可使桥接流量经过 Netfilter（需理解性能影响）。**8021q** 模块提供 VLAN 子接口 `eth0.100`。**network namespace** 隔离整套协议栈与 `lo`，容器与 `ip netns` 调试常用；`veth` 成对设备连接命名空间。嵌入式虚拟化场景下，数据路径可能多次穿越 namespace 与 veth，延迟分析要分层计时。

## 邻居子系统与 ARP

**邻居表** 缓存下一跳 L2 地址；`arp_ignore`、`arp_announce` 等 sysctl 影响多网卡主机 ARP 行为。异常 **UNREACHABLE** 或 **incomplete** 邻居项可导致间歇性 ping 失败。`ip neigh` 与 `/proc/net/arp` 为常用查看手段。

## 小结

牢记 **skb 指针语义**、**net_device 在收发边界的角色**、以及 **NAPI 将中断与轮询结合** 的目的，可更快定位「中断过高」「软中断吃满」「某层未注册协议处理器」等问题。Netfilter 钩子与 XDP 可在路径更早或更晚介入，见同目录后续两篇文档。
