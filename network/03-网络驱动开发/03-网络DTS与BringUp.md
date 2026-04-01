# 网络 DTS 与 BringUp

设备树（DT）描述 **MAC 控制器**、**MDIO 总线**、**PHY 节点**、**时钟/复位/pinctrl/中断**，内核与驱动据此完成资源申请与 PHY 绑定。BringUp 目标是 **链路 Up、DHCP 或静态 IP 通、iperf 吞吐合理**。

## 以太网节点典型属性

- **compatible**：匹配平台 MAC 驱动。  
- **reg**：MAC 寄存器基址与长度。  
- **interrupts**：RX/TX 合并或分离中断号。  
- **clocks / clock-names**：MAC 或 PHY 参考时钟。  
- **resets**：硬件复位线。  
- **pinctrl-0**：RGMII 引脚复用。  
- **phy-handle**：指向 PHY 节点 phandle。  
- **phy-mode**：`rgmii`、`rgmii-id`、`rmii`、`sgmii` 等，须与板级布线一致。  

部分 SoC 使用 **snps,dwmac** 等绑定，额外属性如 `snps,phy-addr` 已废弃场景应改用 **phy-handle**。

## MDIO 与 PHY 子节点

```text
mdio {
    compatible = "snps,dwmac-mdio";
    #address-cells = <1>;
    #size-cells = <0>;
    phy0: ethernet-phy@1 {
        reg = <1>;
    };
};
```

`reg` 为 MDIO 地址。若 PHY 有 **reset-gpios**，在 PHY 节点声明；**max-speed** 可限制协商上限。光纤或 fixed-link 用 **fixed-link** 子节点替代 phy-handle。

## BringUp 流程建议

1. 内核启动日志确认 **MAC 驱动 probe 成功**、**PHY ID 识别正确**。  
2. `ip link set eth0 up`，`ethtool eth0` 查看 **Link detected**、速率双工。  
3. `ping` 网关与公网 IP（如 `114.114.114.114`）分离 **二层/三层** 问题。  
4. `iperf3` 单线程与多线程对比 **CPU 与吞吐**。  
5. 长时间压测观察 **是否掉线、计数器 error/drop 增长**。

## 常见问题排查

| 现象 | 可能原因 |
|------|----------|
| 无 PHY ID | MDIO 接线、地址、供电、复位未释放 |
| Link 不通 | phy-mode 错、RGMII 无 delay、对端自协商关闭 |
| 能 ping IP 不能 ping 域名 | DNS、路由、防火墙 OUTPUT |
| 吞吐极低 | 百兆协商、双工不匹配、TSO/GRO 关、CPU 软中断单核 |
| suspend 后不复位 | 驱动缺少 `runtime_pm` 或 PHY 电源未恢复 |

## 与主线对齐

提交内核补丁时，DT 需符合 **Documentation/devicetree/bindings/net** 中的 schema（YAML）。自测附带 `dmesg`、`ethtool` 输出有助于 review。

## U-Boot 与固定 MAC

部分产品在 **U-Boot** 通过 `ethaddr` 环境变量写入 **OTP/ENV**，内核通过 `ether=` 或 OF `local-mac-address` 传入。注意 **多网卡** 时 `eth1addr` 等与驱动 `probe` 顺序一致性，避免 **MAC 漂移** 触发 DHCP 新租约。

## 与容器/网桥共存

同一 MAC 上挂 **bridge/docker0** 时，`tcpdump -i eth0` 与 `-i br0` 看到的路径不同；防火墙规则若只配 **INPUT** 未配 **FORWARD** 会导致 **容器出网失败**。BringUp 阶段建议先 **纯净 eth0** 验证，再叠加虚拟化。

## 小结

**phy-mode 与硬件一致** 是第一原则；其次 **时钟树** 与 **pinctrl** 漏配常表现为「驱动加载却无 MDIO」。建立 **BringUp 检查表**（电、时钟、复位、DT、驱动版本）可系统化缩短调试周期。详细工具链见 `07-网络调试与优化/01-常用调试工具.md`。
