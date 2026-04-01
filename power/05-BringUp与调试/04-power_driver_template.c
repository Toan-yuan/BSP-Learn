// SPDX-License-Identifier: GPL-2.0
/*
 * power_driver_template.c - Linux 电源管理综合示例（platform 驱动模板）
 *
 * 演示：Runtime PM、系统休眠/恢复、Regulator、Clock、Thermal cooling device
 * 请按 SoC / 板级替换 compatible、寄存器与资源；编译进内核或模块并匹配 DTS。
 */

#include <linux/clk.h>
#include <linux/err.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/irq.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mod_devicetable.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>
#include <linux/thermal.h>

/* 可选：MMIO 示例占位 */
#define DRIVER_NAME "power_demo"

struct power_demo_priv {
	void __iomem *base;
	struct clk *clk;
	struct clk *clk_bus;
	struct regulator *vdd;
	struct regulator *vdd_io;
	struct thermal_cooling_device *cdev;
	bool cdev_registered;
	unsigned int max_state;
	unsigned int cur_state;
	bool hw_ready;
	int irq;
	bool irq_wake_enabled;
};

/* ---------- Thermal cooling（简单占位：状态映射到“限流等级”） ---------- */

static int power_demo_get_max(struct thermal_cooling_device *cdev,
			      unsigned long *state)
{
	struct power_demo_priv *p = cdev->devdata;

	*state = p->max_state;
	return 0;
}

static int power_demo_get_cur(struct thermal_cooling_device *cdev,
			      unsigned long *state)
{
	struct power_demo_priv *p = cdev->devdata;

	*state = p->cur_state;
	return 0;
}

static int power_demo_set_cur(struct thermal_cooling_device *cdev,
			      unsigned long state)
{
	struct power_demo_priv *p = cdev->devdata;

	if (state > p->max_state)
		state = p->max_state;

	p->cur_state = (unsigned int)state;
	/* TODO: 在此根据 state 降低时钟、关闭次要通路或通知硬件 throttle */
	dev_dbg(&cdev->device, "cooling state -> %lu\n", state);
	return 0;
}

static const struct thermal_cooling_device_ops power_demo_cooling_ops = {
	.get_max_state = power_demo_get_max,
	.get_cur_state = power_demo_get_cur,
	.set_cur_state = power_demo_set_cur,
};

/* ---------- 硬件上电/下电（Regulator + Clock） ---------- */

static int power_demo_hw_enable(struct device *dev, struct power_demo_priv *p)
{
	int ret;

	if (p->hw_ready)
		return 0;

	if (p->vdd) {
		ret = regulator_enable(p->vdd);
		if (ret)
			return ret;
	}
	if (p->vdd_io) {
		ret = regulator_enable(p->vdd_io);
		if (ret)
			goto err_vdd_io;
	}

	if (p->clk_bus) {
		ret = clk_prepare_enable(p->clk_bus);
		if (ret)
			goto err_bus;
	}
	if (p->clk) {
		ret = clk_prepare_enable(p->clk);
		if (ret)
			goto err_clk;
	}

	/* 可选：复位释放、MMIO 初始化 */
	if (p->base)
		writel(0x1, p->base + 0x0); /* 示例：置位使能位 */

	p->hw_ready = true;
	return 0;

err_clk:
	if (p->clk_bus)
		clk_disable_unprepare(p->clk_bus);
err_bus:
	if (p->vdd_io)
		regulator_disable(p->vdd_io);
err_vdd_io:
	if (p->vdd)
		regulator_disable(p->vdd);
	return ret;
}

static irqreturn_t power_demo_irq_thread(int irq, void *dev_id)
{
	struct device *dev = dev_id;
	struct power_demo_priv *p = dev_get_drvdata(dev);

	/* TODO: 处理完成事件、清除状态位 */
	dev_dbg(dev, "irq thread fired\n");
	pm_runtime_mark_last_busy(dev);
	return IRQ_HANDLED;
}

#ifdef CONFIG_PM_SLEEP
static int power_demo_suspend_prepare(struct device *dev)
{
	struct power_demo_priv *p = dev_get_drvdata(dev);

	if (p->irq <= 0 || !device_may_wakeup(dev))
		return 0;

	if (enable_irq_wake(p->irq)) {
		dev_err(dev, "enable_irq_wake failed\n");
		return -EIO;
	}
	p->irq_wake_enabled = true;
	return 0;
}

static void power_demo_resume_complete(struct device *dev)
{
	struct power_demo_priv *p = dev_get_drvdata(dev);

	if (!p->irq_wake_enabled)
		return;

	disable_irq_wake(p->irq);
	p->irq_wake_enabled = false;
}
#else
static int power_demo_suspend_prepare(struct device *dev)
{
	return 0;
}

static void power_demo_resume_complete(struct device *dev)
{
}
#endif

/* 关闭硬件：勿对 devm_clk_get 得到的指针置 NULL */
static void power_demo_hw_disable(struct device *dev, struct power_demo_priv *p)
{
	if (!p->hw_ready)
		return;

	if (p->base)
		writel(0x0, p->base + 0x0);

	if (p->clk)
		clk_disable_unprepare(p->clk);
	if (p->clk_bus)
		clk_disable_unprepare(p->clk_bus);

	if (p->vdd_io)
		regulator_disable(p->vdd_io);
	if (p->vdd)
		regulator_disable(p->vdd);

	p->hw_ready = false;
}

/* ---------- Runtime PM ---------- */

static int power_demo_runtime_suspend(struct device *dev)
{
	struct power_demo_priv *p = dev_get_drvdata(dev);

	power_demo_hw_disable(dev, p);
	return 0;
}

static int power_demo_runtime_resume(struct device *dev)
{
	struct power_demo_priv *p = dev_get_drvdata(dev);

	return power_demo_hw_enable(dev, p);
}

/*
 * 系统休眠：可与 Runtime PM 叠加。若设备在 suspend 前可能仍处于 active，
 * 常用 pm_runtime_force_suspend() 统一走 runtime 回调。
 * 更深阶段可使用 .suspend_late / .suspend_noirq（见 dev_pm_ops 扩展）。
 */
static int power_demo_suspend(struct device *dev)
{
	struct power_demo_priv *p = dev_get_drvdata(dev);

	if (pm_runtime_enabled(dev))
		return pm_runtime_force_suspend(dev);

	power_demo_hw_disable(dev, p);
	return 0;
}

static int power_demo_resume(struct device *dev)
{
	struct power_demo_priv *p = dev_get_drvdata(dev);

	if (pm_runtime_enabled(dev))
		return pm_runtime_force_resume(dev);

	return power_demo_hw_enable(dev, p);
}

static const struct dev_pm_ops power_demo_pm_ops_full = {
	SET_SYSTEM_SLEEP_PM_OPS(power_demo_suspend, power_demo_resume)
	SET_RUNTIME_PM_OPS(power_demo_runtime_suspend, power_demo_runtime_resume,
			   NULL)
#ifdef CONFIG_PM_SLEEP
	.prepare = power_demo_suspend_prepare,
	.complete = power_demo_resume_complete,
#endif
};

/* ---------- Probe / Remove ---------- */

static int power_demo_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct power_demo_priv *p;
	struct resource *res;
	int ret;

	p = devm_kzalloc(dev, sizeof(*p), GFP_KERNEL);
	if (!p)
		return -ENOMEM;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (res) {
		p->base = devm_ioremap_resource(dev, res);
		if (IS_ERR(p->base))
			return PTR_ERR(p->base);
	}

	p->vdd = devm_regulator_get_optional(dev, "vdd");
	if (IS_ERR(p->vdd) && PTR_ERR(p->vdd) != -ENODEV)
		return PTR_ERR(p->vdd);
	if (IS_ERR(p->vdd))
		p->vdd = NULL;

	p->vdd_io = devm_regulator_get_optional(dev, "vdd-io");
	if (IS_ERR(p->vdd_io) && PTR_ERR(p->vdd_io) != -ENODEV)
		return PTR_ERR(p->vdd_io);
	if (IS_ERR(p->vdd_io))
		p->vdd_io = NULL;

	p->clk = devm_clk_get_optional(dev, "core");
	if (IS_ERR(p->clk))
		return PTR_ERR(p->clk);

	p->clk_bus = devm_clk_get_optional(dev, "bus");
	if (IS_ERR(p->clk_bus))
		return PTR_ERR(p->clk_bus);

	p->max_state = 7;
	p->cur_state = 0;
	p->irq = platform_get_irq_optional(pdev, 0);
	if (p->irq < 0 && p->irq != -ENXIO)
		return p->irq;
	if (p->irq < 0)
		p->irq = 0;

	if (p->irq > 0) {
		ret = devm_request_threaded_irq(dev, p->irq, NULL,
						power_demo_irq_thread,
						IRQF_ONESHOT,
						DRIVER_NAME, dev);
		if (ret) {
			dev_err(dev, "request_irq failed: %d\n", ret);
			return ret;
		}
		disable_irq(p->irq);
		/*
		 * 若该 IRQ 可唤醒系统：取消下行注释并确保 DTS 标记
		 * wakeup-source;
		 */
		/* device_init_wakeup(dev, true); */
	}

	platform_set_drvdata(pdev, p);

	pm_runtime_enable(dev);
	pm_runtime_set_autosuspend_delay(dev, 200);
	pm_runtime_use_autosuspend(dev);

	ret = power_demo_hw_enable(dev, p);
	if (ret)
		goto err_pm;

	if (p->irq > 0)
		enable_irq(p->irq);

	p->cdev = thermal_cooling_device_register("power_demo", p,
						  &power_demo_cooling_ops);
	if (IS_ERR(p->cdev)) {
		dev_warn(dev, "thermal cooling register failed: %pe (optional)\n",
			 p->cdev);
		p->cdev = NULL;
		p->cdev_registered = false;
	} else {
		p->cdev_registered = true;
	}

	/* 若 IRQ 可唤醒系统：device_init_wakeup(dev, true); enable_irq_wake(irq); */
	dev_info(dev, "%s probed\n", DRIVER_NAME);
	return 0;

	err_hw:
	power_demo_hw_disable(dev, p);
err_pm:
	pm_runtime_dont_use_autosuspend(dev);
	pm_runtime_disable(dev);
	return ret;
}

static int power_demo_remove(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct power_demo_priv *p = platform_get_drvdata(pdev);

	if (p->irq > 0)
		disable_irq(p->irq);

	if (p->cdev_registered)
		thermal_cooling_device_unregister(p->cdev);

	pm_runtime_dont_use_autosuspend(dev);
	pm_runtime_disable(dev);
	power_demo_hw_disable(dev, p);
	return 0;
}

static const struct of_device_id power_demo_of_match[] = {
	{ .compatible = "vendor,power-demo" },
	{ }
};
MODULE_DEVICE_TABLE(of, power_demo_of_match);

static struct platform_driver power_demo_driver = {
	.driver = {
		.name = DRIVER_NAME,
		.of_match_table = power_demo_of_match,
		.pm = &power_demo_pm_ops_full,
	},
	.probe = power_demo_probe,
	.remove = power_demo_remove,
};

module_platform_driver(power_demo_driver);

MODULE_AUTHOR("Template");
MODULE_DESCRIPTION("Power management template: runtime PM, suspend, regulator, clk, thermal");
MODULE_LICENSE("GPL");

/*
 * 可选扩展（按需取消注释并补全符号）：
 *
 * static int power_demo_suspend_noirq(struct device *dev)
 * {
 *	struct power_demo_priv *p = dev_get_drvdata(dev);
 *	// 在 IRQ 已关闭后访问会触发唤醒的寄存器；保存 GPIO/PHY 关键上下文
 *	return 0;
 * }
 *
 * static int power_demo_resume_noirq(struct device *dev)
 * {
 *	struct power_demo_priv *p = dev_get_drvdata(dev);
 *	return 0;
 * }
 *
 * static const struct dev_pm_ops power_demo_pm_ops_noirq = {
 *	SET_SYSTEM_SLEEP_PM_OPS(power_demo_suspend, power_demo_resume)
 *	SET_RUNTIME_PM_OPS(power_demo_runtime_suspend, power_demo_runtime_resume, NULL)
 *	SUSPEND_NOIRQ_SYSTEM_SLEEP_PM_OPS(power_demo_suspend_noirq,
 *					  power_demo_resume_noirq)
 * };
 *
 * DTS 示例：
 *   power-demo {
 *     compatible = "vendor,power-demo";
 *     reg = <0 BASE 0x100>;
 *     clocks = <&clks CORE_CLK>, <&clks BUS_CLK>;
 *     clock-names = "core", "bus";
 *     vdd-supply = <&reg_vdd>;
 *     vdd-io-supply = <&reg_vddio>;
 *   };
 *
 * Kbuild: obj-$(CONFIG_POWER_DEMO) += power_driver_template.o
 */
