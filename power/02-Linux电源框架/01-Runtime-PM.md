# Runtime PM

## 概述

**Runtime PM（运行时电源管理）** 针对“设备在一段时间内无业务访问”的场景，通过 **引用计数** 与 **autosuspend** 机制，在 **idle** 时调用驱动的 **`suspend`/`resume`** 回调，关闭 **时钟**、**Regulator** 或 **电源域**，从而降低 **静态漏电** 与 **无效动态功耗**。它与 **系统级 suspend** 正交：后者是全局休眠路径，前者是 **per-device** 粒度。内核在 **`drivers/base/power/runtime.c`** 中实现状态机，典型状态包括 **`active`**、**`suspended`** 与过渡中的 **`resuming`/`suspending`**。

驱动侧通过 **`pm_runtime_get_sync`**（同步上电）、**`pm_runtime_put_autosuspend`**（异步下电配合延迟）与 **`pm_runtime_enable`** 接入框架。**`autosuspend_delay_ms`** 用于防抖：避免短时间多次 **open/close** 导致频繁开关硬件。调试时需警惕 **imbalance**（**get/put** 不配对）、**irq 上下文误调用可睡眠 API**、以及与 **DMA** 进行中的竞态。

## 核心概念

- **usage_count**：内核维护的引用计数；大于零则设备应保持 **active**。
- **runtime_auto**：是否允许子系统自动 **suspend**；用户态可通过 **`control`** 文件干预（慎用）。
- **RPM_GET/RPM_PUT trace**：**ftrace** 事件可观察每次 **get/put** 调用栈，定位 **泄漏**。
- **与 genpd 协作**：设备 **runtime suspend** 可能级联 **domain off**，需确认 **parent/child** 顺序。
- **autosuspend**：**timer** 到期后调度 **workqueue** 执行 **suspend**，在 **latency** 与 **功耗** 间折中。

## 代码示例

```c
static int foo_open(struct inode *inode, struct file *filp)
{
	struct device *dev = foo->dev;

	return pm_runtime_get_sync(dev);
}

static int foo_release(struct inode *inode, struct file *filp)
{
	struct device *dev = foo->dev;

	pm_runtime_mark_last_busy(dev);
	pm_runtime_put_autosuspend(dev);
	return 0;
}

static int foo_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;

	pm_runtime_set_active(dev);
	pm_runtime_enable(dev);
	pm_runtime_set_autosuspend_delay(dev, 100);
	pm_runtime_use_autosuspend(dev);
	return 0;
}
```

## 命令示例

```bash
# 设备 runtime 状态
cat /sys/bus/platform/devices/DEVICE/power/runtime_status

# 自动休眠延迟（毫秒）
cat /sys/bus/platform/devices/DEVICE/power/autosuspend_delay_ms

# 手动禁止自动 suspend（调试）
echo on > /sys/bus/platform/devices/DEVICE/power/control
```

## 架构图（ASCII）

```
  open/ioctl
      |
      v
 +----------+     get_sync      +----------------+
 | Userspace| ----------------> | usage_count++  |
 +----------+                   +--------+-------+
                                         |
                                         v
                                 +---------------+
                                 |  ACTIVE       |
                                 +-------+-------+
                                         |
                            put_autosuspend + delay
                                         v
                                 +---------------+
                                 |  SUSPENDED    |
                                 +---------------+
```

## 实用技巧

1. **在事务边界配对**：一次 **DMA 传输** 应覆盖在一次 **get** 生命周期内，结束后再 **put**。
2. **last_busy**：高频访问路径调用 **`pm_runtime_mark_last_busy`** 推迟 **autosuspend**，改善体验。
3. **force_suspend**：系统 **suspend** 时常用 **`pm_runtime_force_suspend`** 复用 **runtime** 回调，减少重复代码。
4. **平台差异**：部分 **bus**（如 **USB**）有额外 **RPM** 规则，需读对应 **core** 文档。

结合模板 **`04-power_driver_template.c`** 与 **《Suspend/Resume》** 一章，可形成设备级完整 **PM** 方案。
