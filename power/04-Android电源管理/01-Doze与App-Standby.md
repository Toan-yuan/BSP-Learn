# Doze 与 App Standby

## 概述

**Doze（设备空闲）** 与 **App Standby（应用待机）** 是 **Android** 在 **灭屏/长时间未交互** 时降低 **后台活动** 的机制：**JobScheduler**、**Alarm**、**网络** 被批量或推迟，**WakeLock** 仍受策略约束。其目标是 **延长续航**、**减少待机电流尖峰**，并与 **电池优化** 白名单、**厂商省电** 叠加。理解 **Light Doze / Deep Doze** 阶段、**Maintenance window** 与 **GMS** 约束，有助于分析 **推送延迟**、**定位漂移** 与 **后台同步失败** 类问题。

内核侧 **suspend** 与 **Android** **Doze** 不同：**Doze** 主要是 **Framework/Java** 与 **native** 服务调度；**S2RAM** 仍依赖 **内核 PM**。二者协同：**Doze** 减少 **唤醒理由**，**内核** 才能更久保持 **sleep**。本文从 **DeviceIdleController** 概念、**白名单** 与 **调试命令** 入手，并给出与 **Linux Runtime PM** 的关系图。

## 核心概念

- **DeviceIdleController**：AOSP 中维护 **Doze** 状态机；**Deep idle** 进入条件含 **屏幕关、未充电、静止** 等。
- **App Standby**：按 **应用最后使用时间与 bucket** 划分 **活跃/工作集/常用/从未使用** 等 **待机桶（Standby Bucket）**。
- **Temporary whitelist**：**FCM 高优先级消息**、**用户可见活动** 可短时豁免部分限制。
- **Battery Saver**：与 **Doze** 独立又相关，进一步 **限后台网络/动画**。
- **厂商扩展**：**国内 ROM** 常有 **自启动管理**、**关联启动** 限制，行为 **超越 AOSP**。

## 代码示例（adb 层“接口”）

```bash
# 查看 Doze 白名单（需权限）
adb shell dumpsys deviceidle

# 强制进入 idle（调试，因版本而异）
adb shell cmd deviceidle force-idle
adb shell cmd deviceidle unforce
```

应用侧应使用 **WorkManager**、**合规 Alarm**、**Foreground Service**（合规场景）适配限制，而非依赖 **隐式长连接**。

## 命令示例

```bash
# 应用待机桶
adb shell am get-standby-bucket com.example.app

# 电池优化豁免列表
adb shell dumpsys deviceidle whitelist

# 综合电源状态
adb shell dumpsys battery
```

## 架构图（ASCII）

```
 +------------------+
 | PowerManager     |
 +---------+--------+
           |
           v
 +---------------------+
 | DeviceIdleController| ---> Doze 状态机
 +---------+-----------+
           |
     +-----+-----+
     v           v
 +--------+   +-------------+
 | Jobs   |   | Alarms/Net  |
 +--------+   +-------------+
           |
           v
 +---------------------+
 | 内核 suspend / RPM  |
 +---------------------+
```

## 实用技巧

1. **先 dumpsys**：遇到 **后台不跑**，优先 **deviceidle、battery、jobscheduler** 三联。
2. **区分用户期望**：企业 **MDM** 应用常需 **电池优化豁免**，需在 **产品文档** 明示。
3. **对齐推送**：**FCM** **高优先级** 配额有限，滥用会导致 **降权**。
4. **与内核 wake 对齐**：**Alarm 触发** 若 **无其他 wake**，仍可能 **睡过头** 取决于 **内核 timer** 与 **driver**。

继续阅读 **《WakeLock 与 JobScheduler》**、**《Battery Service》** 以串联 **Framework** 电源闭环。
