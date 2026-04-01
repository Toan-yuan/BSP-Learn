# Qualcomm RPM 与 RPMh

## 概述

**Qualcomm** 平台常用 **Resource Power Manager（RPM）** 与新一代 **RPMh** 在 **Always-On Subsystem（AOSS）** 侧仲裁 **时钟、电压、总线** 等资源请求。**APSS（应用处理器）** 通过 **TrustZone**、**SMC** 或 **共享内存** 提交 **投票（vote）**，影响 **CX、MX** 等 **rail** 与 **NoC** **频率**。理解 **RPM/RPMh** 有助于解释 **内核节点之外** 的 **功耗决策**，以及与 **LPM、DCVS** 的衔接。

**BSP** 工程师常接触 **睡眠集（sleep set）**、**active set** 配置：系统 **suspend** 后仍由 **RPMh** 维持 **DDR refresh、唤醒检测** 等最小集合。本文以 **概念层** 为主，具体 **寄存器/固件** 以 **QTI 文档** 与 **发布分支** 为准。

## 核心概念

- **Master/Slave 资源**：不同 **master**（**APSS、GPU、Display**）对同一 **slave 资源** 投票，**仲裁器** 取 **max** 或 **策略函数** 结果。
- **CX / MX**：常见 **rail 域** 简称，含义随 **代际** 变化，以 **datasheet** 为准。
- **AOSS**：常驻 **低功耗 MCU** 子系统，执行 **RPMh 固件**。
- **Sleep latency**：**投票清零** 与 **LPM 进入** 的 **延迟** 影响 **idle 功耗** 与 **jank**。
- **与 Linux 映射**：**cpufreq/devfreq** 与 **qcom 驱动** 将 **策略** 转为 **硬件投票**。

## 代码示例（概念：devfreq 节点）

用户态常通过 **sysfs** 读 **GPU/DDR** **freq**，内核侧由 **qcom-kgsl、qcom-bus** 等驱动注册 **devfreq**：

```bash
# 示例路径，随平台与内核变化
cat /sys/class/devfreq/*/cur_freq 2>/dev/null
```

## 命令示例

```bash
# 厂商节点示例（名称不固定）
ls /sys/devices/soc0/ 2>/dev/null
ls /sys/kernel/debug/rpmh 2>/dev/null

# 观察 DDR 频率（若导出）
cat /sys/class/devfreq/soc:qcom,cpu0-cpu-ddr-lat/cur_freq 2>/dev/null
```

## 架构图（ASCII）

```
 +-------+      vote       +--------+
 | APSS  | ---------------->| RPMh   |
 +-------+                 +---+----+
                               |
       +-----------------------+-----------------------+
       v                       v                       v
   CX/MX rails            Bus / NoC              Sleep sets
```

## 实用技巧

1. **代际差异**：**MSM89xx** 与 **SM8xxx** **架构** 不同，勿 **硬套名词**。
2. **与 Thermal 联调**：**限频** 会改变 **投票**，需 **端到端** 看 **电流**。
3. **抓取固件日志**：**厂商工具** 对 **RPMh 仲裁** 有 **专用 trace**（权限受限）。
4. **回退实验**：**内核 cmdline** 某些 **lpm_disable** 类参数用于 **定位 hang**（**慎用**）。

继续阅读 **《Qualcomm DCVS》** 理解 **软件/硬件协同调频**；与 **联发科 SPM/SSPM** 对比可加深 **多厂商迁移** 能力。

## 延伸阅读

**QTI Code Aurora** 与 **LK** **启动代码** 中可见 **早期投票** 与 **PMIC 初始化** **片段**，对理解 **上电默认态** 有帮助。**Kernel SLUB/内存压力** 不会直接替代 **RPMh**，但 **高负载** 下 **DDR 带宽** 需求上升，会间接 **抬高** **Bus vote**。若 **suspend** **后** **电流** **异常**，可在 **userdebug** 上 **临时禁用** 特定 **LPM**（**仅定位用**）观察 **是否回落**，再 **交厂商** **提单**。**文档保密等级** 限制 **对外分享** 时，本文 **概念层** 描述仍可用于 **团队内培训**。
