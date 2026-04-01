// SPDX-License-Identifier: GPL-2.0-only
/*
 * qcom_platform_template.c
 *
 * Qualcomm Snapdragon 平台外设驱动模板（教学/参考用）
 *
 * 说明：
 * - 高通 BSP 通常基于 Linux 内核 + 大量 QCOM 专用子系统（SMMU、ICB、RPMh、QMI 等）。
 * - 本文件聚合常见模式，实际产品树中 API 名称、头文件路径可能随内核版本与分支略有差异，
 *   集成时请对照你使用的 kernel/msm 源码中的同名或替代接口。
 */

#include <linux/bitops.h>
#include <linux/clk.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/dma-mapping.h>
#include <linux/interconnect.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/iommu.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mod_devicetable.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_clk.h>
#include <linux/of_device.h>
#include <linux/of_irq.h>
#include <linux/of_iommu.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>
#include <linux/slab.h>
#include <linux/soc/qcom/qmi.h>

/* 若你的树使用 legacy qcom_scm，可另行 include <linux/qcom_scm.h> 做 TZ 调用示例 */

#define DRIVER_NAME		"qcom_platform_template"
#define TEMPLATE_MAGIC		0x51434F4D	/* 'QCOM' */

/*
 * icc_set_bw() 的 avg_bw / peak_bw 在内核 interconnect 框架中单位为 kbps（千比特/秒）。
 * 下列宏仅作模板占位，请按 IP 实测与 NoC 能力表替换。
 */
#define TEMPLATE_ICC_AVG_KBPS	800000u
#define TEMPLATE_ICC_PEAK_KBPS	1600000u
#define TEMPLATE_ICC_WR_KBPS	400000u

/*
 * 高通平台特有概念（简要）：
 *
 * SMMU / IOMMU：
 *   ARM SMMU 在 QCOM DT 中常以 "iommus" 属性描述，用于外设 DMA 地址翻译与隔离。
 *   驱动需在合适的时机 attach，并与 dma_set_mask / coherent 配置配合。
 *
 * Interconnect (ICB / NoC)：
 *   片上网络互连，带宽由 icc_set_bw() 等向内核 interconnect 子系统“投票”，
 *   RPMh/Bus governor 再与硬件侧协商；缺少投票可能导致 underflow 或性能问题。
 *
 * GDSC / Regulator：
 *   GDSC（Globally Distributed Switch Controller）是高通电源域开关，在 DT 里常映射为
 *   regulator；上电顺序常与 clk_reset、interconnect 相关。
 *
 * QMI (Qualcomm Messaging Interface)：
 *   用户空间/其他子系统与远程处理器（如 ADSP、CDSP、Modem）之间常用 QMI 协议；
 *   内核侧通过 qcom_qmi_* 系列 API 注册服务或发送请求（具体服务 ID 见各子系统文档）。
 *
 * Runtime PM：
 *   与 genpd、rpmh 协同；suspend/resume 路径中应成对处理 clk、icc、gdsc，避免泄漏投票。
 */

/* 示例 QMI 服务/版本：仅为占位，真实值需查阅对应 Firmware 与 QMI 头文件 */
#define TEMPLATE_QMI_SERVICE_ID		0x30FF
#define TEMPLATE_QMI_SERVICE_VER	1
#define TEMPLATE_QMI_INSTANCE		0

struct qcom_template_priv {
	struct platform_device *pdev;
	void __iomem *regs;
	phys_addr_t regs_phys;
	size_t regs_size;

	/* 时钟：高通驱动普遍使用 clk_bulk 批量获取，便于 enable/disable 对称 */
	struct clk_bulk_data *clks;
	int num_clks;

	/* 电源：regulator_bulk 常用于 vdda 等；GDSC 在 DT 中亦表现为 regulator */
	struct regulator_bulk_data *regs_bulk;
	int num_regs;

	/* Interconnect：NoC 路径端点，由 DT interconnects 属性解析 */
	struct icc_path *icc_path_read;
	struct icc_path *icc_path_write;

	int irq;
	bool irq_enabled;

	/* IOMMU：设备 struct device* 与 group 的关联由 DT 与 IOMMU 框架完成 */
	struct iommu_domain *iommu_domain;
	bool iommu_attached;

	/* QMI：句柄与 lookup，用于与远程服务握手（示例框架） */
	struct qmi_handle qmi;
	struct qmi_ops qmi_ops;
	bool qmi_ready;

	struct dentry *debugfs_root;
	u32 dbg_counter;

	unsigned long flags;
};

/* ------------------------- QMI 示例回调（框架） ------------------------- */

static void template_qmi_disconnect(struct qmi_handle *handle)
{
	struct qcom_template_priv *priv = container_of(handle,
			struct qcom_template_priv, qmi);

	dev_info(&priv->pdev->dev, "QMI 对端断开（示例）\n");
	priv->qmi_ready = false;
}

static int template_qmi_new_server(struct qmi_handle *handle,
				   struct qmi_service *svc)
{
	struct qcom_template_priv *priv = container_of(handle,
			struct qcom_template_priv, qmi);

	dev_info(&priv->pdev->dev,
		 "发现 QMI 服务: service=0x%x ver=%u ins=%u\n",
		 svc->service, svc->version, svc->instance);
	priv->qmi_ready = true;
	return 0;
}

/*
 * qmi_handle_init / qmi_handle_release 的具体签名随内核版本可能不同；
 * 以下为典型用法示意：在 probe 末尾注册 lookup，在 remove 中释放。
 */
static int template_qcom_init_qmi(struct qcom_template_priv *priv)
{
	int ret;

	priv->qmi_ops.bye = template_qmi_disconnect;
	priv->qmi_ops.new_server = template_qmi_new_server;

	ret = qmi_handle_init(&priv->qmi, TEMPLATE_QMI_SERVICE_ID,
			      &priv->qmi_ops, NULL);
	if (ret) {
		dev_err(&priv->pdev->dev, "qmi_handle_init 失败: %d\n", ret);
		return ret;
	}

	ret = qmi_add_lookup(&priv->qmi, TEMPLATE_QMI_SERVICE_ID,
			     TEMPLATE_QMI_SERVICE_VER, TEMPLATE_QMI_INSTANCE);
	if (ret) {
		dev_err(&priv->pdev->dev, "qmi_add_lookup 失败: %d\n", ret);
		qmi_handle_release(&priv->qmi);
		return ret;
	}

	dev_dbg(&priv->pdev->dev, "QMI 客户端已注册（示例 lookup）\n");
	return 0;
}

static void template_qcom_release_qmi(struct qcom_template_priv *priv)
{
	qmi_handle_release(&priv->qmi);
	priv->qmi_ready = false;
}

/* ------------------------- 中断处理 ------------------------- */

static irqreturn_t template_irq_handler(int irq, void *dev_id)
{
	struct qcom_template_priv *priv = dev_id;
	u32 stat;

	/* 示例：读清中断状态寄存器（偏移与位定义按实际 IP 修改） */
	stat = readl(priv->regs + 0x10);
	if (!(stat & BIT(0)))
		return IRQ_NONE;

	writel(BIT(0), priv->regs + 0x14); /* W1C */
	priv->dbg_counter++;

	return IRQ_HANDLED;
}

/* ------------------------- Runtime PM ------------------------- */

static int template_runtime_suspend(struct device *dev)
{
	struct qcom_template_priv *priv = dev_get_drvdata(dev);

	/* 典型顺序（可随 IP 调整）：停 IRQ -> 降 ICC -> 关 clk -> 断 IOMMU(可选) -> 掉电 */
	if (priv->irq_enabled) {
		disable_irq(priv->irq);
		priv->irq_enabled = false;
	}

	if (priv->icc_path_read)
		icc_set_bw(priv->icc_path_read, 0, 0);
	if (priv->icc_path_write)
		icc_set_bw(priv->icc_path_write, 0, 0);

	clk_bulk_disable_unprepare(priv->num_clks, priv->clks);

	if (priv->iommu_attached && priv->iommu_domain) {
		iommu_detach_device(priv->iommu_domain, dev);
		priv->iommu_attached = false;
	}

	if (priv->num_regs)
		regulator_bulk_disable(priv->num_regs, priv->regs_bulk);

	return 0;
}

static int template_runtime_resume(struct device *dev)
{
	struct qcom_template_priv *priv = dev_get_drvdata(dev);
	int ret;

	if (priv->num_regs) {
		ret = regulator_bulk_enable(priv->num_regs, priv->regs_bulk);
		if (ret)
			return ret;
	}

	ret = clk_bulk_prepare_enable(priv->num_clks, priv->clks);
	if (ret)
		goto err_clk;

	/*
	 * IOMMU：多数高通 BSP 上 platform bus 会在注册阶段调用 of_dma_configure()，
	 * 已根据 DT「iommus」完成映射；仅当尚未 mapped 时再尝试 attach，避免重复 attach。
	 */
	if (priv->iommu_domain && !device_iommu_mapped(dev)) {
		ret = iommu_attach_device(priv->iommu_domain, dev);
		if (ret && ret != -ENODEV) {
			dev_err(dev, "iommu_attach_device: %d\n", ret);
			goto err_iommu;
		}
		priv->iommu_attached = (ret == 0);
	}

	/* Interconnect：向 NoC 子系统提交平均/峰值带宽（单位：kbps） */
	if (priv->icc_path_read)
		icc_set_bw(priv->icc_path_read, TEMPLATE_ICC_AVG_KBPS,
			   TEMPLATE_ICC_PEAK_KBPS);
	if (priv->icc_path_write)
		icc_set_bw(priv->icc_path_write, TEMPLATE_ICC_WR_KBPS,
			   TEMPLATE_ICC_WR_KBPS);

	if (!priv->irq_enabled) {
		enable_irq(priv->irq);
		priv->irq_enabled = true;
	}

	return 0;

err_iommu:
	clk_bulk_disable_unprepare(priv->num_clks, priv->clks);
err_clk:
	if (priv->num_regs)
		regulator_bulk_disable(priv->num_regs, priv->regs_bulk);
	return ret;
}

static const struct dev_pm_ops template_pm_ops = {
	RUNTIME_PM_OPS(template_runtime_suspend, template_runtime_resume, NULL)
};

/* ------------------------- debugfs ------------------------- */

static int template_dbg_stats_show(struct seq_file *s, void *unused)
{
	struct qcom_template_priv *priv = s->private;

	seq_printf(s, "magic: 0x%08x\n", TEMPLATE_MAGIC);
	seq_printf(s, "irq_count: %u\n", priv->dbg_counter);
	seq_printf(s, "qmi_ready: %d\n", priv->qmi_ready);
	seq_printf(s, "iommu_attached: %d\n", priv->iommu_attached);
	return 0;
}

DEFINE_SHOW_ATTRIBUTE(template_dbg_stats);

static void template_debugfs_init(struct qcom_template_priv *priv)
{
	char name[32];

	scnprintf(name, sizeof(name), "%s.%d", DRIVER_NAME,
		  priv->pdev->id);

	priv->debugfs_root = debugfs_create_dir(name, NULL);
	if (IS_ERR_OR_NULL(priv->debugfs_root))
		return;

	debugfs_create_file("stats", 0444, priv->debugfs_root, priv,
			    &template_dbg_stats_fops);
}

static void template_debugfs_exit(struct qcom_template_priv *priv)
{
	debugfs_remove_recursive(priv->debugfs_root);
	priv->debugfs_root = NULL;
}

/* ------------------------- 资源解析（DT / OF） ------------------------- */

static int template_parse_dt(struct qcom_template_priv *priv)
{
	struct platform_device *pdev = priv->pdev;
	struct device *dev = &pdev->dev;
	struct resource *res;
	int ret;

	/*
	 * MMIO：platform_get_resource + devm_ioremap_resource
	 * of_address 等价路径示例（手写解析时）：
	 *   struct device_node *np = dev->of_node;
	 *   if (of_address_to_resource(np, 0, &r) == 0)
	 *       base = devm_ioremap_resource(dev, ...);
	 * 推荐使用 devm_platform_ioremap_resource_byname() 按 reg 命名区分多组 BAR。
	 */
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		dev_err(dev, "缺少 reg\n");
		return -EINVAL;
	}
	priv->regs_phys = res->start;
	priv->regs_size = resource_size(res);
	priv->regs = devm_ioremap_resource(dev, res);
	if (IS_ERR(priv->regs))
		return PTR_ERR(priv->regs);

	/*
	 * 中断：platform_get_irq 内部走 of_irq_get，对应 DT 中 interrupts 属性
	 */
	priv->irq = platform_get_irq(pdev, 0);
	if (priv->irq < 0)
		return priv->irq;

	/*
	 * 时钟：of_clk_get_bulk / devm_clk_bulk_get_all
	 * DT 中 clocks = <&gcc_xxx>, <&gcc_yyy>；clock-names 对齐
	 */
	ret = devm_clk_bulk_get_all(dev, &priv->clks);
	if (ret < 0)
		return ret;
	priv->num_clks = ret;

	/*
	 * Regulator / GDSC：DT 中 vdda-supply = <&gdsc_xxx>
	 */
	ret = devm_regulator_bulk_get_all(dev, &priv->regs_bulk);
	if (ret < 0 && ret != -ENODEV)
		return ret;
	priv->num_regs = (ret < 0) ? 0 : ret;

	/*
	 * Interconnect：需 DT 提供 interconnects / interconnect-names
	 * 例如：interconnect-names = "dma-mem", "cpu-slave";
	 */
	priv->icc_path_read = of_icc_get(dev, "dma-mem");
	if (IS_ERR(priv->icc_path_read))
		priv->icc_path_read = NULL;

	priv->icc_path_write = of_icc_get(dev, "cpu-slave");
	if (IS_ERR(priv->icc_path_write))
		priv->icc_path_write = NULL;

	/*
	 * of_iommu：判断节点是否声明 iommus（SMMU 上下文由绑定文档定义）
	 */
	if (dev->of_node && of_iommu_is_available(dev->of_node))
		dev_dbg(dev, "DT 含 IOMMU/SMMU 描述 (of_iommu)\n");

	/*
	 * of_dma_configure：部分内核需在 probe 内显式调用以应用 iommus / dma-ranges；
	 * ARM64 平台设备多数已由 core 调用，若集成时报 DMA 映射错误可尝试取消下列注释。
	 */
	/* of_dma_configure(dev, dev->of_node, true); */

	/*
	 * DMA mask：与 SMMU 寻址能力一致；高通常见 36/48bit IOVA，仍常设 64bit mask。
	 */
	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(64));
	if (ret) {
		ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
		if (ret) {
			dev_err(dev, "无法设置 DMA mask\n");
			return ret;
		}
	}

	return 0;
}

/* ------------------------- platform_driver ------------------------- */

static int qcom_template_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct qcom_template_priv *priv;
	int ret;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	priv->pdev = pdev;
	platform_set_drvdata(pdev, priv);

	ret = template_parse_dt(priv);
	if (ret)
		return ret;

	/* 可选：从 IOMMU 子系统获取 domain，用于显式 attach 的教学演示 */
	priv->iommu_domain = iommu_get_domain_for_dev(dev);

	ret = devm_request_irq(dev, priv->irq, template_irq_handler,
			       IRQF_SHARED, DRIVER_NAME, priv);
	if (ret) {
		dev_err(dev, "request_irq 失败: %d\n", ret);
		return ret;
	}
	/* 初始关闭中断，待 runtime resume 再 enable，避免未上电误触发 */
	disable_irq(priv->irq);
	priv->irq_enabled = false;

	pm_runtime_enable(dev);
	pm_runtime_set_autosuspend_delay(dev, 50);
	pm_runtime_use_autosuspend(dev);

	/* QMI：非所有设备必需；相机/多媒体常通过 QMI 与 CDSP/ADSP 交互 */
	ret = template_qcom_init_qmi(priv);
	if (ret)
		dev_warn(dev, "QMI 初始化跳过或失败（模板可继续）: %d\n", ret);

	template_debugfs_init(priv);

	dev_info(dev, "高通平台模板驱动已加载 (clks=%d regs=%d)\n",
		 priv->num_clks, priv->num_regs);

	return 0;
}

static void qcom_template_remove(struct platform_device *pdev)
{
	struct qcom_template_priv *priv = platform_get_drvdata(pdev);
	struct device *dev = &pdev->dev;

	if (!priv)
		return;

	template_debugfs_exit(priv);
	pm_runtime_disable(dev);
	template_qcom_release_qmi(priv);
}

static const struct of_device_id qcom_template_of_match[] = {
	{ .compatible = "qcom,platform-template" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, qcom_template_of_match);

static struct platform_driver qcom_template_driver = {
	.probe = qcom_template_probe,
	.remove = qcom_template_remove,
	.driver = {
		.name = DRIVER_NAME,
		.of_match_table = qcom_template_of_match,
		.pm = &template_pm_ops,
	},
};

module_platform_driver(qcom_template_driver);

MODULE_AUTHOR("Template");
MODULE_DESCRIPTION("Qualcomm Snapdragon 平台驱动模板 (参考用)");
MODULE_LICENSE("GPL");

/*
 * ===================== 示例设备树片段（仅供参考，勿与本 .c 同编进内核） =====================
 *
 * qcom,platform-template@abcd0000 {
 *     compatible = "qcom,platform-template";
 *     reg = <0x0abcd000 0x1000>;
 *     interrupts = <GIC_SPI 200 IRQ_TYPE_LEVEL_HIGH>;
 *     clocks = <&gcc TEMPLATE_CLK_CFG>,
 *              <&gcc TEMPLATE_CLK_CORE>;
 *     clock-names = "cfg", "core";
 *     vdda-supply = <&TEMPLATE_GDSC>;
 *     interconnects = <&agg1_noc MASTER_EP &mc_slave>,
 *                     <&gem_noc SLAVE_EP &llcc_master>;
 *     interconnect-names = "dma-mem", "cpu-slave";
 *     iommus = <&apps_smmu 0x1234 0x0>;
 *     iommu-names = "non-secure";
 * };
 *
 * 说明：
 * - iommus 三元组格式依 SoC 与 SMMU 绑定而变，务必参考该平台的 DTS 绑定文档。
 * - interconnect 主从端点名须与内核 soc/interconnect 驱动中定义一致。
 */
