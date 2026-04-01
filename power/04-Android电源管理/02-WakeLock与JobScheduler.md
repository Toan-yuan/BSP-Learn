# WakeLock 与 JobScheduler

## 概述

**WakeLock** 历史上用于阻止 **CPU 进入深度 sleep** 或 **保持屏幕常亮**；现代 **Android** 通过 **PowerManager**、**HAL** 与 **内核 wakelock 统计**（视版本与配置）协同管理。**PARTIAL_WAKE_LOCK** 等语义在 **Doze** 下仍受 **临时豁免** 与 **quota** 约束。**JobScheduler**（及 **WorkManager**）将 **后台任务** 批处理，与 **Doze maintenance window** 对齐，是 **官方推荐** 的 **省电友好** 执行通道。

调试 **待机耗电** 时，常需回答：**谁在持锁**、**Job 为何推迟**、**是否重复 setAlarm**。本文概述 **WakeLock** 类型、**Job** 约束参数（**NetworkType**、**Charging**、**Idle**）及 **adb** 观测方法，并提醒 **厂商 Power HAL** 对 **display off** 后 **cluster** 策略的影响。

## 核心概念

- **WakeLock 类型**：**SCREEN_DIM/BRIGHT**、**PARTIAL**、**PROXIMITY_SCREEN_OFF** 等；滥用 **PARTIAL** 导致 **sleep 进不去**。
- **Timeout WakeLock**：建议 **带超时** 防止 **泄漏**；**finally release** 模式必备。
- **JobInfo**：**setRequiresDeviceIdle**、**setRequiresCharging**、**setEstimatedNetworkBytes** 影响调度。
- **Battery Not Low**：**低电量** 门槛可阻止 **Job** 执行。
- **Foreground Service**：**高优先级后台** 需谨慎，**Android 12+** 有 **类型限制**。

## 代码示例（Kotlin / WorkManager 思想）

```kotlin
val req = PeriodicWorkRequestBuilder<SyncWorker>(15, TimeUnit.MINUTES)
    .setConstraints(
        Constraints.Builder()
            .setRequiredNetworkType(NetworkType.UNMETERED)
            .setRequiresBatteryNotLow(true)
            .build()
    )
    .build()
WorkManager.getInstance(context).enqueueUniquePeriodicWork(
    "sync", ExistingPeriodicWorkPolicy.KEEP, req
)
```

## 命令示例

```bash
# 电源与 wakelock 相关 dumpsys（输出随版本变化）
adb shell dumpsys power | head -n 80

# JobScheduler
adb shell dumpsys jobscheduler | grep -i com.example -A2

# AlarmManager
adb shell dumpsys alarm | head -n 40
```

## 架构图（ASCII）

```
 App Service
     |
     +---- acquire WakeLock ----> PowerManagerService
     |
     +---- schedule Job --------> JobSchedulerService
                                       |
                                       v
                               合并到 maintenance
                                       |
                                       v
                               执行 Worker / Sync
```

## 实用技巧

1. **抓 bugreport**：**长时间待机测试** 后 **bugreport.zip** 内 **history** 可还原 **wakelock** 与 **alarm** 链。
2. **避免轮询**：**固定周期线程** 不休眠；改用 **Job** 或 **push**。
3. **对齐充电场景**：**大流量同步** 放 **充电+Wi-Fi**，减少 **电池焦虑**。
4. **内核对照**：若 **Framework** 已 idle 但 **电流高**，回到 **Runtime PM / 外设驱动** 查 **泄漏**。

下一章 **《Battery Service》** 说明 **电量计**、**充电逻辑** 与 **UI 展示** 的数据通路。
