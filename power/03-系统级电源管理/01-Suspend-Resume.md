# Suspend 与 Resume

## 概述

**系统休眠（Suspend）** 指整机或大部分硬件进入 **低功耗状态**，常见有 **Suspend-to-RAM（S2RAM，`mem`）**、**Suspend-to-Idle（s2idle/冻结 idle）** 等。内核 **PM Core** 按阶段调用设备 **`.suspend` → `.suspend_late` → `.suspend_noirq`**，再进入 **平台代码**（**PSCI SYSTEM_SUSPEND** 等）。**Resume** 为严格逆序。**唤醒源** 必须在 **noirq 之前** 配置完毕，且 **IRQ wake** 与 **GPIO wake** 需与 **PMIC** 逻辑一致。

调试 **无法入睡**、**睡后秒醒**、**唤醒黑屏** 等问题时，应结合 **`dmesg`**、**`/sys/kernel/debug/wakeup_sources`** 与 **`echo test > /sys/power/pm_test`** 分级验证。本文梳理阶段语义、驱动注意点与 **sysfs** 接口。

## 核心概念

- **freeze / mem / disk**：分别对应 **进程冻结**、**S2RAM**、**休眠到磁盘（hibernate）**（视配置）。
- **dpm_list**：设备 **suspend** 顺序按 **probe** 注册链表；**late/noirq** 用于 **IRQ 已关闭** 后的极小操作集。
- **sync filesystem**：**PM notifier** 在休眠前 **sync**，避免掉电丢数据。
- **wakeup_path**：从 **物理按键** 到 **GIC** 的链路需在 **suspend** 后仍可达。
- **Direct complete**：部分子系统可声明 **直接完成** 以优化路径（高级主题）。

## 代码示例

```c
static int foo_suspend(struct device *dev)
{
	/* 停 DMA、关中断源（非 wake）、保存必要上下文 */
	return 0;
}

static int foo_resume(struct device *dev)
{
	/* 逆序恢复 */
	return 0;
}

static const struct dev_pm_ops foo_pm = {
	SET_SYSTEM_SLEEP_PM_OPS(foo_suspend, foo_resume)
};
```

若设备可作为 **唤醒源**：

```c
device_init_wakeup(dev, true);
/* enable_irq_wake(irq); 在 suspend 前 */
```

## 命令示例

```bash
# 尝试浅睡（平台支持时）
echo freeze > /sys/power/state

# 深度 mem
echo mem > /sys/power/state

# 唤醒源统计
cat /sys/kernel/debug/wakeup_sources

# 测试级别（旧接口，部分内核仍支持）
echo freezers > /sys/power/pm_test
```

## 架构图（ASCII）

```
 echo mem
     |
     v
+-----------+    +--------------+    +---------------+
| PM notify | -> | dev suspend  | -> | CPU offline   |
+-----------+    +--------------+    +-------+-------+
                                             |
                                             v
                                    +----------------+
                                    | platform sleep |
                                    +--------+-------+
                                             |
                                      wake irq
                                             v
                                    +----------------+
                                    | resume (rev)   |
                                    +----------------+
```

## 实用技巧

1. **二分法禁用驱动**：模块参数或 **late init** 临时 **nop** **suspend**，快速锁定 **faulty driver**。
2. **RTC 测试**：**`rtcwake`** 定时唤醒，排除 **人为按电源键** 变量。
3. **USB/Modem**：常是 **意外唤醒源**；检查 **remote wakeup** 与 **PHY** 配置。
4. **锁屏与 Android**：Framework **Early suspend** 历史方案已演进，但 **内核 suspend** 语义不变，需 **端到端 logcat + dmesg**。

与 **《Hibernate 与快速启动》** 联读可区分 **冷启动** 与 **S2RAM** 的差异及镜像路径风险。
