# Battery Service

## 概述

**BatteryService**（及 **Health HAL / 新 Battery HAL**）负责汇总 **电池电压、电流、温度、电量百分比、充电状态**，通过 **sticky broadcast** **`ACTION_BATTERY_CHANGED`** 通知 **SystemUI** 与 **应用**。**Fuel Gauge（电量计）** 多为 **PMIC 内置** 或 **独立 IC**（如 **I2C**），驱动位于 **内核**，向上通过 **power_supply** **uevent/sysfs** 暴露。**充电路径** 涉及 **USB PD**、**QC**、**无线充** 协商与 **Thermal** 限流。

BringUp **电池曲线**、**RSOC 跳变**、**关机电压** 校准是 **电源管理** 与 **BSP** 交界常见问题。本文梳理 **Framework** 数据流、**HAL** 演进方向与 **内核 power_supply** 观测命令，并关联 **温控充电** 策略。

## 核心概念

- **power_supply**：内核 **class**，**属性** 如 **STATUS、CAPACITY、VOLTAGE_NOW、CURRENT_NOW、TEMP**。
- **Health HAL**：替代部分旧 **BatteryStats** 直接读 **节点** 的路径，统一 **硬件抽象**。
- **CC/CV**：恒流-恒压阶段影响 **发热** 与 **充电时间**；高温常 **降流**。
- **SOC / SOH**：**荷电状态** 与 **健康度**；循环与 **日历老化** 影响 **SOH**。
- **UI 电量**：**平滑算法** 可能导致 **慢充显示** 与 **实际** 不同步。

## 代码示例（读取系统广播，概念）

```kotlin
val ifilter = IntentFilter(Intent.ACTION_BATTERY_CHANGED)
val batteryStatus = context.registerReceiver(null, ifilter)
val level = batteryStatus?.getIntExtra(BatteryManager.EXTRA_LEVEL, -1) ?: -1
val scale = batteryStatus?.getIntExtra(BatteryManager.EXTRA_SCALE, -1) ?: -1
val pct = if (scale > 0) level * 100 / scale else -1
```

## 命令示例

```bash
# 内核电池属性
adb shell cat /sys/class/power_supply/*/uevent

# dumpsys
adb shell dumpsys battery

# 温度（单位 0.1℃ 常见，以实际为准）
adb shell cat /sys/class/power_supply/battery/temp
```

## 架构图（ASCII）

```
 +--------+     +----------------+     +------------------+
 | Fuel   | --> | kernel         | --> | BatteryService   |
 | Gauge  |     | power_supply   |     | (Framework)      |
 +--------+     +----------------+     +--------+---------+
                                               |
                                               v
                                        SystemUI / Apps
```

## 实用技巧

1. **单位核对**：**μA/μV** 与 **mA/mV** 混用易算错 **功率**。
2. **多电池/双电芯**：**parallel/series** 模型影响 **百分比** 与 **安全**。
3. **USB 角色**：**OTG** 与 **充电** 切换时 **current_now** 尖峰正常，需 **热设计** 余量。
4. **日志关联**：**充电慢** 同时抓 **thermal zone**、**USB 状态**、**charger IC 寄存器**（需权限）。

至此 **Android 电源管理** 三章与 **Linux 内核** 章节形成互补：**策略在 Framework**，**落地在驱动与 PMIC**。
