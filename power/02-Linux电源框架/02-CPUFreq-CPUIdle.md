# CPUFreq 与 CPUIdle

## 概述

**CPUFreq** 子系统管理 **CPU 运行频率** 与 **电压（经 OPP）**，**CPUIdle** 管理 **C-State（空闲状态）** 进入深度与退出延迟。二者与 **调度器**、**EAS（Energy Aware Scheduling）** 协同，是 **系统级动态功耗** 的主杠杆。**Governor**（如 **schedutil**、**ondemand**）决定目标频率；**idle driver**（如 **ARM big.LITTLE** 平台实现）在 **WFI** 前后选择 **shallow/deep idle**。

移动 SoC 上，**Cluster** 级 idle 与 **LPM** 由平台代码与 **PSCI** 衔接；调试 **卡顿** 时需区分 **频率不足** 与 **idle 过深唤醒慢**。本文给出 sysfs 观测、概念边界及与 **Thermal** 限频的叠加关系，便于和厂商 **DCVS** 文档对照。

## 核心概念

- **OPP（Operating Performance Point）**：**频率-电压** 合法对；**cpufreq** 驱动从 **OPP table** 或 **DTS** 读取。
- **schedutil**：利用 **scheduler 利用率** 信号调频，较 **ondemand** 更贴近 **CFS** 行为。
- **idle state**：每项有 **target residency**（驻留阈值）与 **exit latency**；过深 **C-State** 可能增加 **尾延迟**。
- **QoS / pm_qos**：**cpu_dma_latency** 等约束可禁止过深 idle，保障 **实时外设**。
- **Thermal cooling**：**CPU cooling device** 将温度映射为 **max_freq**，与 **governor** 输出取 **min**。

## 代码示例（用户态调频策略查询）

内核驱动层注册 **cpufreq_driver** 由平台提供，应用侧通常只读 **sysfs**：

```bash
# 等价于用户态 “观测接口”
for g in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do echo "$g=$(cat $g)"; done
```

内核模块侧若需 **QoS**（示意）：

```c
/* 请求更短 DMA 延迟，阻止过深 C-state（需 pm_qos.h） */
/* cpu_latency_qos_add_request(&req, 50); */
```

## 命令示例

```bash
# 可用 governor
cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors

# 切换 governor（需权限与策略允许）
echo schedutil > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor

# idle 驱动与状态（平台相关）
ls /sys/devices/system/cpu/cpu0/cpuidle/
cat /sys/devices/system/cpu/cpu0/cpuidle/state*/name
```

## 架构图（ASCII）

```
 +-----------+       +-------------+
 | Scheduler | ----> |  schedutil  |
 +-----------+       +------+------+
                            |
                            v
                     +--------------+
                     | cpufreq core |
                     +------+-------+
                            |
              +-------------+-------------+
              v                           v
       +-------------+             +-------------+
       | OPP / Voltage|             | CPUIdle     |
       +-------------+             +-------------+
```

## 实用技巧

1. **对比实验**：固定 **performance** 与 **powersave** 两极，建立 **性能-功耗** 基线。
2. **查看限频原因**：部分内核将 **Thermal** 与 **throttle** 记在 **trace** 或 **debugfs**。
3. **大核小核**：**Cluster** 独立 **freq** 表；调度迁移失败会导致 **小核跑重载** 或 **大核空转**。
4. **与 Display 同步**：亮屏 **boost**、灭屏 **sustain** 常由 **Android** 与 **内核节点** 联合实现，需端到端抓 **log**。

深入可与 **《Thermal 管理》**、**《高通 DCVS》** 联读，理解 **软件 governor** 与 **硬件 DCVSH** 的分工。
