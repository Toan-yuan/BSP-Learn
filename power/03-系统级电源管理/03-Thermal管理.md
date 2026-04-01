# Thermal 管理

## 概述

**Thermal 子系统** 将 **温度传感器（Thermal Zone）** 与 **冷却设备（Cooling Device）** 绑定，通过 **Governor**（如 **step_wise**、**fair_share**、**power_allocator**）决定何时 **限频**、**降压** 或 **节流 PMIC**。**CPU/GPU/skin** 等多 **zone** 并存时，策略可能 **叠加**：**Android** 用户态 **thermal HAL** 与 **内核 tz** 并行，需避免 **振荡**（**限频-降温-解限-再升温**）。

驱动层可注册 **cooling_device**（如 **CPUFreq cooling**、**风扇**、**背光**），与 **电源管理** 强相关：**限频** 直接降低 **动态功耗**，**skin 保护** 则关系 **安全与手感**。本文给出 **sysfs** 观测、**DTS thermal-zones** 概念与 **调试** 建议。

## 核心概念

- **Thermal Zone**：绑定 **sensor** 与 **trip points**（阈值）；越界触发 **action**。
- **Trip**：**passive/active/hot/critical** 等级别，**critical** 可触发 **关机**。
- **Cooling Map**：**zone** 与 **cdev** 的 **权重** 映射表。
- **IPA / power_allocator**：将 **功耗预算** 分配到 **cluster**（多见于 **ARM** 平台 DT）。
- **Hardware throttle**：**PMIC** 或 **SoC** 硬节流，软件仅 **只读** 状态。

## 代码示例（冷却设备 ops，摘自模板思路）

```c
static const struct thermal_cooling_device_ops foo_cooling_ops = {
	.get_max_state = foo_get_max,
	.get_cur_state = foo_get_cur,
	.set_cur_state = foo_set_cur,
};

/* thermal_cooling_device_register("foo", priv, &foo_cooling_ops); */
```

## 命令示例

```bash
# 典型 sysfs（路径因平台而异）
ls /sys/class/thermal/thermal_zone*/
cat /sys/class/thermal/thermal_zone0/temp
cat /sys/class/thermal/thermal_zone0/type

# cooling_device
ls /sys/class/thermal/cooling_device*/
cat /sys/class/thermal/cooling_device0/cur_state
```

## 架构图（ASCII）

```
  +------------+      +-----------+
  | Sensor IC  | ---> | tz0       |
  +------------+      +-----+-----+
                            |
                     trip eval
                            v
                    +---------------+
                    | cooling dev   |---> CPU freq cap
                    +---------------+   \-> GPU / LCD / fan
```

## 实用技巧

1. **区分壳温与结温**：**skin** 模型更贴近用户体验，**junction** 更贴近 **硅片安全**。
2. **日志对齐**：同时抓取 **thermal trace**、**cpufreq**、**brightness**，定位 **谁** 在限频。
3. **功耗回归**：**Thermal** 策略变更后必须 **重跑** **benchmark**，防止 **hidden throttling**。
4. **模板驱动**：见 **`04-power_driver_template.c`** 中 **cooling device** 占位，可映射为 **自定义节流**。

与 **Android Battery Service**、**厂商 DCVS** 文档交叉阅读，可形成 **芯片-内核-Framework** 全栈 **温控** 视图。
