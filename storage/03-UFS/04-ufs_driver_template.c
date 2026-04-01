// SPDX-License-Identifier: GPL-2.0
/*
 * 04-ufs_driver_template.c — Linux UFS Host 平台驱动教学模板
 *
 * 合入内核树时：置于 drivers/scsi/ufs/，在 Makefile 中增加 obj-$(CONFIG_SCSI_UFS_XXX) += ufs_xxx.o
 * 并依赖 CONFIG_SCSI_UFSHCD。以下 API 名称以 Linux 6.x ufshcd 为主线；具体符号请以当前内核
 * drivers/scsi/ufs/ufshcd.h / ufshcd-pltfrm.c 为准。
 *
 * 本文件演示：ufs_hba_variant_ops、Link startup 钩子、时钟/电源、性能（clk scale）通知、
 * 中断线程化注册、platform_driver probe/remove。
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/reset.h>
#include <linux/slab.h>

/* 内核树内取消下面注释并删除占位声明 */
#if 0
#include "ufshcd.h"
#else
/* ===== 占位：仅便于在 IDE 中单文件浏览；合入内核请使用真实 ufshcd.h ===== */
struct ufs_hba {
	struct device *dev;
	void *priv;
};
enum ufs_notify_change_status { PRE_CHANGE = 0, POST_CHANGE = 1 };
enum ufs_pm_op { UFS_RUNTIME_PM = 0, UFS_SYSTEM_PM = 1 };
enum uic_cmd_dme { DME_HIBER_ENTER = 0, DME_HIBER_EXIT = 1 };

struct ufs_hba_variant_ops {
	const char *name;
	int (*init)(struct ufs_hba *);
	int (*setup_clocks)(struct ufs_hba *, bool);
	int (*hce_enable_notify)(struct ufs_hba *, enum ufs_notify_change_status);
	int (*link_startup_notify)(struct ufs_hba *, enum ufs_notify_change_status);
	int (*pwr_change_notify)(struct ufs_hba *, enum ufs_notify_change_status,
				 enum ufs_pm_op, int);
	void (*hibern8_notify)(struct ufs_hba *, enum uic_cmd_dme,
			       enum ufs_notify_change_status);
	void (*err_handler)(struct ufs_hba *);
	int (*suspend)(struct ufs_hba *, enum ufs_pm_op);
	int (*resume)(struct ufs_hba *, enum ufs_pm_op);
	int (*clk_scale_notify)(struct ufs_hba *, bool,
				enum ufs_notify_change_status);
};

static inline int ufshcd_irq(struct ufs_hba *hba) { (void)hba; return 0; }
static inline int ufshcd_runtime_suspend(struct ufs_hba *hba) { (void)hba; return 0; }
static inline int ufshcd_runtime_resume(struct ufs_hba *hba) { (void)hba; return 0; }
static inline void ufshcd_remove(struct ufs_hba *hba) { (void)hba; }
#endif

#define UFS_TPL_DRIVER_NAME	"ufs-template"

struct ufs_template_hba_wrap {
	struct ufs_hba *hba;
	struct device *dev;
	void __iomem *ufs_mmio;
	void __iomem *phy_mmio;
	struct clk *core_clk;
	struct clk *bus_clk;
	struct clk *ref_clk;
	struct reset_control *core_rst;
	struct reset_control *phy_rst;
	int irq;
	bool clk_scaling_enabled;
	u32 max_gear_rx;
	u32 max_gear_tx;
};

static struct ufs_template_hba_wrap *ufs_tpl_priv(struct ufs_hba *hba)
{
	if (!hba)
		return NULL;
	return hba->priv;
}

/* ========== 厂商扩展：寄存器快照（调试） ========== */

static void ufs_tpl_dump_vendor_regs(struct ufs_template_hba_wrap *w)
{
	if (!w || !w->ufs_mmio)
		return;
	/* 示例：读取 Host 能力/中断状态寄存器偏移请查 SoC TRM */
	dev_dbg(w->dev, "ufs template: vendor debug snapshot (stub)\n");
}

/* ========== 时钟 / 复位 ========== */

static int ufs_tpl_enable_hw(struct ufs_template_hba_wrap *w, bool on)
{
	int ret;

	if (!w)
		return 0;

	if (on) {
		ret = reset_control_deassert(w->phy_rst);
		if (ret)
			return ret;
		ret = reset_control_deassert(w->core_rst);
		if (ret)
			goto err_phy;
		ret = clk_prepare_enable(w->ref_clk);
		if (ret)
			goto err_rst;
		ret = clk_prepare_enable(w->bus_clk);
		if (ret)
			goto err_ref;
		ret = clk_prepare_enable(w->core_clk);
		if (ret)
			goto err_bus;
		return 0;
err_bus:
		clk_disable_unprepare(w->bus_clk);
err_ref:
		clk_disable_unprepare(w->ref_clk);
err_rst:
		reset_control_assert(w->core_rst);
err_phy:
		reset_control_assert(w->phy_rst);
		return ret;
	}

	clk_disable_unprepare(w->core_clk);
	clk_disable_unprepare(w->bus_clk);
	clk_disable_unprepare(w->ref_clk);
	reset_control_assert(w->core_rst);
	reset_control_assert(w->phy_rst);
	return 0;
}

/* ========== ufshcd_hba_variant_ops 实现 ========== */

static int ufs_tpl_init(struct ufs_hba *hba)
{
	struct ufs_template_hba_wrap *w = ufs_tpl_priv(hba);

	/*
	 * 真实 ufshcd：核心在注册 host 前调用 variant->init。
	 * 模板中 priv 由 probe 预先绑定同一 ufs_template_hba_wrap（含时钟/PHY 资源）。
	 */
	if (!w)
		return -EINVAL;
	w->hba = hba;
	w->dev = hba->dev;
	if (w->max_gear_rx < 4)
		w->max_gear_rx = 4;
	if (w->max_gear_tx < 4)
		w->max_gear_tx = 4;
	w->clk_scaling_enabled = true;
	return 0;
}

static int ufs_tpl_setup_clocks(struct ufs_hba *hba, bool on)
{
	struct ufs_template_hba_wrap *w = ufs_tpl_priv(hba);

	if (!w)
		return 0;
	return ufs_tpl_enable_hw(w, on);
}

static int ufs_tpl_hce_enable_notify(struct ufs_hba *hba,
				     enum ufs_notify_change_status status)
{
	/* **Host Controller Enable**：PRE 阶段做 PHY/CRG，POST 阶段可配默认 UIC 属性 */
	if (status == PRE_CHANGE)
		dev_dbg(hba->dev, "HCE: pre\n");
	else
		dev_dbg(hba->dev, "HCE: post\n");
	return 0;
}

static int ufs_tpl_link_startup_notify(struct ufs_hba *hba,
				       enum ufs_notify_change_status status)
{
	struct ufs_template_hba_wrap *w = ufs_tpl_priv(hba);

	/* **Link startup**：PRE 可限制 PA 最大 Gear/Lane；POST 读取连通结果并打日志 */
	if (status == PRE_CHANGE) {
		if (w) {
			dev_info(hba->dev, "link startup: cap rx_gear=%u tx_gear=%u\n",
				 w->max_gear_rx, w->max_gear_tx);
			/* ufshcd_dme_set_attr(hba, ATTR_PA_MAXRXHSGEAR, ...); */
		}
	} else {
		ufs_tpl_dump_vendor_regs(w);
	}
	return 0;
}

static int ufs_tpl_pwr_change_notify(struct ufs_hba *hba,
				     enum ufs_notify_change_status status,
				     enum ufs_pm_op pm_op, int sub_state)
{
	(void)sub_state;
	(void)pm_op;
	if (status == PRE_CHANGE)
		dev_dbg(hba->dev, "pwr: pre change\n");
	else
		dev_dbg(hba->dev, "pwr: post change\n");
	return 0;
}

static void ufs_tpl_hibern8_notify(struct ufs_hba *hba, enum uic_cmd_dme cmd,
				   enum ufs_notify_change_status status)
{
	(void)hba;
	(void)cmd;
	(void)status;
}

static void ufs_tpl_err_handler(struct ufs_hba *hba)
{
	struct ufs_template_hba_wrap *w = ufs_tpl_priv(hba);

	dev_err(hba->dev, "UFS critical error path\n");
	ufs_tpl_dump_vendor_regs(w);
}

static int ufs_tpl_suspend(struct ufs_hba *hba, enum ufs_pm_op op)
{
	(void)op;
	dev_dbg(hba->dev, "variant suspend\n");
	return 0;
}

static int ufs_tpl_resume(struct ufs_hba *hba, enum ufs_pm_op op)
{
	(void)op;
	dev_dbg(hba->dev, "variant resume\n");
	return 0;
}

static int ufs_tpl_clk_scale_notify(struct ufs_hba *hba, bool scale_up,
				    enum ufs_notify_change_status status)
{
	struct ufs_template_hba_wrap *w = ufs_tpl_priv(hba);

	/* **性能模式切换**：与 ufshcd_clk_scaling_* 协同；可在此调 clk_set_rate */
	if (!w || !w->clk_scaling_enabled)
		return 0;

	if (status == PRE_CHANGE) {
		if (scale_up)
			dev_dbg(hba->dev, "clk scale: performance up\n");
		else
			dev_dbg(hba->dev, "clk scale: power down\n");
	}
	return 0;
}

static const struct ufs_hba_variant_ops ufs_hba_tpl_vops = {
	.name			= "ufs-template",
	.init			= ufs_tpl_init,
	.setup_clocks		= ufs_tpl_setup_clocks,
	.hce_enable_notify	= ufs_tpl_hce_enable_notify,
	.link_startup_notify	= ufs_tpl_link_startup_notify,
	.pwr_change_notify	= ufs_tpl_pwr_change_notify,
	.hibern8_notify		= ufs_tpl_hibern8_notify,
	.err_handler		= ufs_tpl_err_handler,
	.suspend		= ufs_tpl_suspend,
	.resume			= ufs_tpl_resume,
	.clk_scale_notify	= ufs_tpl_clk_scale_notify,
};

/* ========== 中断 ========== */

static irqreturn_t ufs_tpl_irq_handler(int irq, void *dev_id)
{
	(void)irq;
	(void)dev_id;
	/* 硬中断尽快返回；真实 SoC 可在此读清中断状态寄存器 */
	return IRQ_WAKE_THREAD;
}

static irqreturn_t ufs_tpl_irq_thread_fn(int irq, void *dev_id)
{
	struct ufs_hba *hba = dev_id;

	(void)irq;
	/* 线程上下文调用 ufshcd 主处理，避免在硬中断中耗时 */
	return ufshcd_irq(hba) ? IRQ_HANDLED : IRQ_NONE;
}

static int ufs_tpl_register_irq(struct device *dev, struct ufs_hba *hba, int irq)
{
	/*
	 * 硬中断快速 ack + 线程化下半部（可选）：
	 * devm_request_threaded_irq(dev, irq, ufs_tpl_irq_handler,
	 *     ufs_tpl_irq_thread_fn, IRQF_ONESHOT, UFS_TPL_DRIVER_NAME, hba);
	 * 简单 SoC 可仅用 devm_request_irq 调用 ufshcd_irq。
	 */
	return devm_request_threaded_irq(dev, irq, ufs_tpl_irq_handler,
					 ufs_tpl_irq_thread_fn,
					 IRQF_ONESHOT, UFS_TPL_DRIVER_NAME, hba);
}

/* ========== 资源解析 ========== */

static int ufs_tpl_get_resources(struct platform_device *pdev,
				 struct ufs_template_hba_wrap *w)
{
	struct resource *res;
	struct device *dev = &pdev->dev;

	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "ufs");
	if (!res)
		res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (res) {
		w->ufs_mmio = devm_ioremap_resource(dev, res);
		if (IS_ERR(w->ufs_mmio))
			return PTR_ERR(w->ufs_mmio);
	}

	w->core_clk = devm_clk_get_optional(dev, "core_clk");
	if (IS_ERR(w->core_clk))
		return PTR_ERR(w->core_clk);
	w->bus_clk = devm_clk_get_optional(dev, "bus_clk");
	if (IS_ERR(w->bus_clk))
		return PTR_ERR(w->bus_clk);
	w->ref_clk = devm_clk_get_optional(dev, "ref_clk");
	if (IS_ERR(w->ref_clk))
		return PTR_ERR(w->ref_clk);

	w->core_rst = devm_reset_control_get_optional_exclusive(dev, "rst");
	if (IS_ERR(w->core_rst))
		return PTR_ERR(w->core_rst);
	w->phy_rst = devm_reset_control_get_optional_exclusive(dev, "phy_rst");
	if (IS_ERR(w->phy_rst))
		return PTR_ERR(w->phy_rst);

	w->irq = platform_get_irq_optional(pdev, 0);
	if (w->irq < 0)
		w->irq = 0;

	return 0;
}

/* ========== platform_driver ========== */

static int ufs_template_probe(struct platform_device *pdev)
{
	struct ufs_template_hba_wrap *w;
	struct ufs_hba *hba;
	int ret;

	/*
	 * 真实内核：此处调用 ufshcd_pltfrm_probe() 或 scsi_add_host 前序封装，
	 * 由核心创建 hba 并绑定 variant_ops。模板用 wrap 演示资源与 vops 关系。
	 */
	w = devm_kzalloc(&pdev->dev, sizeof(*w), GFP_KERNEL);
	if (!w)
		return -ENOMEM;
	w->dev = &pdev->dev;

	ret = ufs_tpl_get_resources(pdev, w);
	if (ret)
		return ret;

	ret = ufs_tpl_enable_hw(w, true);
	if (ret) {
		dev_err(&pdev->dev, "enable clocks/resets failed: %d\n", ret);
		return ret;
	}

	hba = devm_kzalloc(&pdev->dev, sizeof(*hba), GFP_KERNEL);
	if (!hba)
		return -ENOMEM;
	hba->dev = &pdev->dev;
	w->hba = hba;
	hba->priv = w;

	ret = ufs_tpl_init(hba);
	if (ret)
		goto err_hw;

	if (w->irq > 0) {
		ret = ufs_tpl_register_irq(&pdev->dev, hba, w->irq);
		if (ret) {
			dev_err(&pdev->dev, "request irq failed: %d\n", ret);
			goto err_hw;
		}
	}

	platform_set_drvdata(pdev, hba);

	dev_info(&pdev->dev, "UFS template probed, variant_ops=%s\n",
		 ufs_hba_tpl_vops.name);

	pm_runtime_enable(&pdev->dev);
	return 0;

err_hw:
	ufs_tpl_enable_hw(w, false);
	return ret;
}

static int ufs_template_remove(struct platform_device *pdev)
{
	struct ufs_hba *hba = platform_get_drvdata(pdev);
	struct ufs_template_hba_wrap *w;

	pm_runtime_disable(&pdev->dev);

	if (hba) {
		w = ufs_tpl_priv(hba);
		if (w)
			ufs_tpl_enable_hw(w, false);
		ufshcd_remove(hba);
	}
	return 0;
}

static int __maybe_unused ufs_tpl_runtime_suspend(struct device *dev)
{
	struct ufs_hba *hba = dev_get_drvdata(dev);

	return ufshcd_runtime_suspend(hba);
}

static int __maybe_unused ufs_tpl_runtime_resume(struct device *dev)
{
	struct ufs_hba *hba = dev_get_drvdata(dev);

	return ufshcd_runtime_resume(hba);
}

static const struct dev_pm_ops ufs_tpl_pm_ops = {
	SET_RUNTIME_PM_OPS(ufs_tpl_runtime_suspend, ufs_tpl_runtime_resume, NULL)
};

static const struct of_device_id ufs_tpl_of_match[] = {
	{ .compatible = "vendor,ufs-template" },
	{},
};
MODULE_DEVICE_TABLE(of, ufs_tpl_of_match);

static struct platform_driver ufs_template_driver = {
	.probe	= ufs_template_probe,
	.remove	= ufs_template_remove,
	.driver = {
		.name		= UFS_TPL_DRIVER_NAME,
		.of_match_table	= ufs_tpl_of_match,
		.pm		= &ufs_tpl_pm_ops,
	},
};

module_platform_driver(ufs_template_driver);

MODULE_AUTHOR("Storage KB");
MODULE_DESCRIPTION("UFS host platform driver template (learning)");
MODULE_LICENSE("GPL");

/*
 * 合入检查清单：
 * - **ufshcd_vops**：与 SoC PHY/CRG 团队对齐 hce_enable / link_startup 时序。
 * - **Link startup**：PA 层 Gear/Lane 不得超过 PCB 与器件认证组合。
 * - **电源**：runtime PM 与 UFS Hibernate 分层处理，避免死锁。
 * - **性能**：开启 clk scaling 后用 fio 对比 QD1/随机读延迟。
 * - **中断**：确认 MSI/INTx 与 GIC 映射，避免与其他共享外设冲突。
 */
