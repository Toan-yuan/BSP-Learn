# Netfilter 与 iptables

**Netfilter** 是 Linux 内核中处理网络报文的框架，在 IPv4/IPv6 协议栈的多个锚点插入 **hook**。**iptables**（及新一代 **nftables**）是用户空间配置工具，将规则翻译成内核中的表、链与目标动作。**conntrack** 维护连接状态，是 NAT 与有状态防火墙的基础。

## Hook 点与报文流向

IPv4 常用的 Netfilter hook 包括：**PREROUTING**（路由决策前）、**LOCAL_IN**（本机入向）、**FORWARD**（转发）、**LOCAL_OUT**（本机产生）、**POSTROUTING**（离开本机前）。命名在 iptables 中常写作 **INPUT**、**OUTPUT**、**FORWARD** 等，与 hook 对应关系需对照 netfilter 文档：例如 filter 表的 INPUT 链挂在本机入向路径。

典型场景：**目的为本机的包** 经 PREROUTING → 路由判断为本机 → INPUT → 进程；**需转发的包** 经 PREROUTING → FORWARD → POSTROUTING；**本机发出的包** 经 OUTPUT → POSTROUTING。

## iptables 表：filter、nat、mangle、raw

**filter** 表默认用于放行/丢弃（ACCEPT、DROP、REJECT），链为 INPUT、FORWARD、OUTPUT。**nat** 表用于源/目的地址转换（SNAT、DNAT、MASQUERADE），多在 PREROUTING 与 POSTROUTING。**mangle** 表修改 TTL、TOS、打 Mark 供路由或 tc 使用。**raw** 表在连接跟踪前处理，可设置 **NOTRACK** 跳过 conntrack。规则由 **匹配模块**（`-p tcp`、`--dport`）与 **目标**（`-j`）组成，顺序自上而下匹配，第一条决定命运（除非 CONTINUE 等）。

## nftables 简介

**nftables** 使用单一 `nft` 命令与更统一的表达式语法，替代 legacy iptables 的多工具分裂；内核为 **nf_tables** 子系统。新项目优先 nftables；许多发行版仍兼容 `iptables-nft` 后端。嵌入式若裁剪内核，需保留 `CONFIG_NF_TABLES` 或 `CONFIG_IP_NF_IPTABLES` 等与产品策略一致。

## conntrack 连接跟踪

**nf_conntrack** 为每个流维护状态：**NEW、ESTABLISHED、RELATED、INVALID** 等。状态匹配 `-m state` / `ct state` 可实现「仅允许已建立连接回复」。表满会导致 **丢包或日志报错**（`nf_conntrack: table full`），需调大 `nf_conntrack_max` 或缩短超时。RAW 表 NOTRACK 用于放行不必跟踪的高吞吐流（需谨慎安全后果）。

## NAT 实现要点

**SNAT/MASQUERADE** 修改源地址，多用于内网访问外网；**DNAT** 修改目的地址，用于端口转发。**Full Cone、Symmetric NAT** 等行为影响 P2P、VoIP。双网卡网关需开启 **IP 转发** `net.ipv4.ip_forward=1`，并设计 FORWARD 链规则。与 **Docker/K8s** 的 iptables 规则共存时，易出现规则覆盖或顺序问题，需用 `iptables-save` 对比。

## 与 tc 的关系

**tc**（Traffic Control）在队列层 shaping；**mangle MARK** 可将报文交给 **policy routing** 或 **tc filter**。复杂 QoS 常 Netfilter + tc + 路由策略联合使用。

## 安全扩展：ipset 与 recent

**ipset** 维护大规模 IP/端口集合，iptables 以单条规则引用集合，避免成千上万条独立规则。**recent** 模块限制单位时间内连接尝试，常用于防 SSH 爆破。嵌入式防火墙可结合 **默认 DROP** + 白名单最小暴露面。

## 调试技巧

`iptables -t filter -L -n -v` 查看计数器是否增长，判断规则是否命中。`nft list ruleset` 导出 nftables 完整配置。`conntrack -L` 列出跟踪表（需安装 conntrack-tools）。内核日志中 **nf_*** 与 **xt_*** 前缀信息可辅助定位模块缺失或非法规则。

## 小结

理解 **hook 顺序** 与 **表/链** 的用途，可系统排查「规则写了但不生效」（错链）、「NAT 后无回包」（反向路由或 conntrack）、「偶发 table full」等问题。生产环境建议逐步迁移至 **nftables**，并在变更前后保存规则快照。
