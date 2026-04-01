// SPDX-License-Identifier: GPL-2.0
/*
 * gpu_driver_template.c — Linux DRM GPU 驱动教学模板（嵌入式 SoC 场景）
 *
 * 说明：为便于单文件阅读，部分符号为示意实现；合入主线树需按具体 GPU IP
 * 补全寄存器、固件、IOMMU 与用户态 UAPI。内核版本建议 >= 5.15。
 */

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/interrupt.h>
#include <linux/pm_runtime.h>
#include <linux/dma-mapping.h>
#include <linux/clk.h>
#include <linux/reset.h>

#include <drm/drm_drv.h>
#include <drm/drm_file.h>
#include <drm/drm_gem.h>
#include <drm/drm_gem_shmem_helper.h>
#include <drm/drm_ioctl.h>
#include <drm/drm_managed.h>
#include <drm/drm_prime.h>

#include <uapi/drm/drm.h>

#define DRIVER_NAME	"gpu_template"
#define DRIVER_DESC	"Template DRM GPU driver for SoC bring-up"

/* 私有 IOCTL：合入主线时改为驱动私有魔数，避免与 DRM 核心编号冲突 */
#define DRM_IOCTL_GPU_TEMPLATE_SUBMIT \
	DRM_IOWR(DRM_COMMAND_END + 0x10, struct drm_gpu_template_submit)

struct drm_gpu_template_submit {
	__u32 handle;		/* GEM handle */
	__u32 size;		/* 命令流字节数 */
	__u64 fence_seq;	/* 输出：完成序号（示意） */
};

struct gpu_template_device {
	struct drm_device drm;
	void __iomem *regs;
	struct clk *core_clk;
	struct reset_control *rst;
	int irq;
	spinlock_t submit_lock;
	atomic_t fence_seq;
	/* 真实驱动中：ring buffer、固件接口、scheduler 实体等 */
};

static inline struct gpu_template_device *to_gpu(struct drm_device *d)
{
	return container_of(d, struct gpu_template_device, drm);
}

/* ========== GEM：基于 shmem 的简化实现（多数集成 GPU 可用） ========== */

static const struct drm_gem_object_funcs gpu_template_gem_funcs = {
	.free = drm_gem_shmem_free,
	.print_info = drm_gem_shmem_print_info,
	.export = drm_gem_shmem_export,
	.vm_ops = &drm_gem_shmem_vm_ops,
};

static int gpu_template_gem_create_ioctl(struct drm_device *dev, void *data,
					 struct drm_file *file)
{
	struct drm_mode_create_dumb *args = data;
	struct drm_gem_shmem_object *shmem;

	args->pitch = ALIGN(args->width * DIV_ROUND_UP(args->bpp, 8), 64);
	args->size = PAGE_ALIGN(args->pitch * args->height);

	shmem = drm_gem_shmem_create(dev, args->size);
	if (IS_ERR(shmem))
		return PTR_ERR(shmem);

	shmem->base.funcs = &gpu_template_gem_funcs;

	return drm_gem_handle_create(file, &shmem->base, &args->handle);
}

/* ========== 命令提交 IOCTL（示意：解析 buffer 并“假装”调度） ========== */

static int gpu_template_submit_ioctl(struct drm_device *dev, void *data,
				     struct drm_file *file)
{
	struct gpu_template_device *gpu = to_gpu(dev);
	struct drm_gpu_template_submit *arg = data;
	struct drm_gem_object *obj;
	unsigned long flags;

	obj = drm_gem_object_lookup(file, arg->handle);
	if (!obj)
		return -ENOENT;

	/* 真实路径：将 GEM 转为 shmem/vram，vmap 或 SG 映射后解析 IB/ring */
	(void)arg->size;

	pm_runtime_get_sync(dev->dev);

	spin_lock_irqsave(&gpu->submit_lock, flags);
	/* 写 ring doorbell / CP 寄存器 / drm_sched_job_arm_submit() 等 */
	atomic_inc(&gpu->fence_seq);
	arg->fence_seq = atomic_read(&gpu->fence_seq);
	spin_unlock_irqrestore(&gpu->submit_lock, flags);

	drm_gem_object_put(obj);

	pm_runtime_mark_last_busy(dev->dev);
	pm_runtime_put_autosuspend(dev->dev);

	return 0;
}

static const struct drm_ioctl_desc gpu_template_ioctls[] = {
	DRM_IOCTL_DEF_DRV(DUMB_CREATE, gpu_template_gem_create_ioctl, DRM_AUTH|DRM_RENDER_ALLOW),
	{
		.cmd = DRM_IOCTL_GPU_TEMPLATE_SUBMIT,
		.func = gpu_template_submit_ioctl,
		.flags = DRM_RENDER_ALLOW,
		.name = "GPU_TEMPLATE_SUBMIT",
	},
};

/* ========== IRQ：GPU 完成 / 错误 / MMU fault（模板分支） ========== */

static irqreturn_t gpu_template_irq_handler(int irq, void *arg)
{
	struct gpu_template_device *gpu = arg;
	u32 status = 0; /* ioread32(gpu->regs + GPU_INTR_STATUS); */

	if (!status)
		return IRQ_NONE;

	/* 典型顺序：读状态 → 按位分发 → 写 1 清或写掩码 →
	 * drm_sched_fence_finished / dma_fence_signal
	 * MMU fault 分支：记录 fault 地址、触发 drm_sched_fault
	 */
	(void)gpu;

	return IRQ_HANDLED;
}

/* 可选：在 lastclose 中做全局 idle 降耗（需与 open 引用成对） */
static void gpu_template_lastclose(struct drm_device *dev)
{
	(void)dev;
}

#ifdef CONFIG_DEBUG_FS
#include <linux/debugfs.h>

static int gpu_template_regs_show(struct seq_file *m, void *arg)
{
	struct gpu_template_device *gpu = m->private;

	seq_printf(m, "fence_seq=%d\n", atomic_read(&gpu->fence_seq));
	/* seq_printf(m, "STATUS=%08x\n", ioread32(gpu->regs + REG_STATUS)); */
	return 0;
}

static int gpu_template_debugfs_regs_open(struct inode *inode, struct file *file)
{
	return single_open(file, gpu_template_regs_show, inode->i_private);
}

static const struct file_operations gpu_template_regs_fops = {
	.owner = THIS_MODULE,
	.open = gpu_template_debugfs_regs_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static void gpu_template_debugfs_init(struct drm_minor *minor)
{
	struct gpu_template_device *gpu = to_gpu(minor->dev);

	debugfs_create_file("gpu_template_regs", 0444, minor->debugfs_root,
			    gpu, &gpu_template_regs_fops);
}
#else
static void gpu_template_debugfs_init(struct drm_minor *minor) { }
#endif

/* ========== vblank / mode_config 占位（无显示可最小化） ========== */

static const struct file_operations gpu_template_fops = {
	.owner = THIS_MODULE,
	.open = drm_open,
	.release = drm_release,
	.unlocked_ioctl = drm_ioctl,
	.compat_ioctl = drm_compat_ioctl,
	.poll = drm_poll,
	.read = drm_read,
	.llseek = no_llseek,
	.mmap = drm_gem_mmap,
};

static struct drm_driver gpu_template_driver = {
	.driver_features = DRIVER_GEM | DRIVER_RENDER,
	.fops = &gpu_template_fops,
	.name = DRIVER_NAME,
	.desc = DRIVER_DESC,
	.date = "20240301",
	.major = 1,
	.minor = 0,
	.lastclose = gpu_template_lastclose,
	.debugfs_init = gpu_template_debugfs_init,
	.ioctls = gpu_template_ioctls,
	.num_ioctls = ARRAY_SIZE(gpu_template_ioctls),
	.gem_create_object = drm_gem_shmem_create,
	.gem_prime_import_sg_table = drm_gem_shmem_prime_import_sg_table,
};

/* ========== 电源管理：runtime + system suspend ========== */

static int __maybe_unused gpu_template_runtime_suspend(struct device *dev)
{
	struct drm_device *drm = dev_get_drvdata(dev);
	struct gpu_template_device *gpu = to_gpu(drm);

	/* 刷完 fence、停 scheduler、可选 assert reset */
	clk_disable_unprepare(gpu->core_clk);
	return 0;
}

static int __maybe_unused gpu_template_runtime_resume(struct device *dev)
{
	struct drm_device *drm = dev_get_drvdata(dev);
	struct gpu_template_device *gpu = to_gpu(drm);
	int ret;

	ret = clk_prepare_enable(gpu->core_clk);
	if (ret)
		return ret;
	/* deassert reset、重写关键寄存器、恢复 GART 等 */
	return 0;
}

static int gpu_template_pm_suspend(struct device *dev)
{
	return pm_runtime_force_suspend(dev);
}

static int gpu_template_pm_resume(struct device *dev)
{
	return pm_runtime_force_resume(dev);
}

static const struct dev_pm_ops gpu_template_pm_ops = {
	SET_SYSTEM_SLEEP_PM_OPS(gpu_template_pm_suspend, gpu_template_pm_resume)
	SET_RUNTIME_PM_OPS(gpu_template_runtime_suspend, gpu_template_runtime_resume, NULL)
};

/* ========== probe / remove ========== */

static int gpu_template_probe(struct platform_device *pdev)
{
	struct gpu_template_device *gpu;
	struct drm_device *drm;
	int ret;

	gpu = devm_drm_dev_alloc(&pdev->dev, &gpu_template_driver,
				 struct gpu_template_device, drm);
	if (IS_ERR(gpu))
		return PTR_ERR(gpu);

	drm = &gpu->drm;
	platform_set_drvdata(pdev, drm);

	gpu->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(gpu->regs))
		return PTR_ERR(gpu->regs);

	gpu->irq = platform_get_irq(pdev, 0);
	if (gpu->irq < 0)
		return gpu->irq;

	gpu->core_clk = devm_clk_get(&pdev->dev, "core");
	if (IS_ERR(gpu->core_clk))
		return dev_err_probe(&pdev->dev, PTR_ERR(gpu->core_clk),
				     "failed to get core clk\n");

	gpu->rst = devm_reset_control_get_optional_exclusive(&pdev->dev, "gpu");
	if (IS_ERR(gpu->rst))
		return PTR_ERR(gpu->rst);

	spin_lock_init(&gpu->submit_lock);
	atomic_set(&gpu->fence_seq, 0);

	ret = dma_set_mask_and_coherent(&pdev->dev, DMA_BIT_MASK(40));
	if (ret) {
		dev_err(&pdev->dev, "failed to set dma mask\n");
		return ret;
	}

	pm_runtime_enable(&pdev->dev);

	ret = devm_request_irq(&pdev->dev, gpu->irq, gpu_template_irq_handler,
			       IRQF_SHARED, DRIVER_NAME, gpu);
	if (ret) {
		dev_err(&pdev->dev, "failed to request irq\n");
		goto err_pm;
	}

	ret = drm_dev_register(drm, 0);
	if (ret) {
		dev_err(&pdev->dev, "failed to register drm dev\n");
		goto err_pm;
	}

	dev_info(&pdev->dev, "registered %s (template)\n", DRIVER_NAME);
	return 0;

err_pm:
	pm_runtime_disable(&pdev->dev);
	return ret;
}

static void gpu_template_remove(struct platform_device *pdev)
{
	struct drm_device *drm = platform_get_drvdata(pdev);

	drm_dev_unregister(drm);
	/* devm_drm_dev_alloc 托管释放，勿再 drm_dev_put */
	pm_runtime_disable(&pdev->dev);
}

static const struct of_device_id gpu_template_of_match[] = {
	{ .compatible = "vendor,gpu-template" },
	{ }
};
MODULE_DEVICE_TABLE(of, gpu_template_of_match);

static struct platform_driver gpu_template_platform_driver = {
	.driver = {
		.name = DRIVER_NAME,
		.of_match_table = gpu_template_of_match,
		.pm = &gpu_template_pm_ops,
	},
	.probe = gpu_template_probe,
	.remove_new = gpu_template_remove, /* 老内核请改为 .remove */
};

module_platform_driver(gpu_template_platform_driver);

/*
 * ========== 设备树示例（arch/arm64/boot/dts/vendor/board.dtsi 片段）==========
 *
 *	gpu@2d00000 {
 *		compatible = "vendor,gpu-template";
 *		reg = <0x0 0x02d00000 0x0 0x10000>;
 *		interrupts = <GIC_SPI 42 IRQ_TYPE_LEVEL_HIGH>;
 *		clocks = <&scmi_clk GPU_CORE_CLK>;
 *		clock-names = "core";
 *		resets = <&scmi_reset GPU_RESET>;
 *		reset-names = "gpu";
 *		power-domains = <&scmi_pd GPU_PD>;
 *		iommus = <&smmu GPU_SID>;
 *	};
 *
 * ========== 用户态自检（概念）==========
 *	int fd = open("/dev/dri/renderD128", O_RDWR);
 *	struct drm_mode_create_dumb create = { .width = 64, .height = 64, .bpp = 32 };
 *	ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create);
 *	// 随后可 mmap 或 export dma-buf，再调用私有 SUBMIT ioctl（需与内核编号一致）
 *
 * ========== 扩展清单（合入产品前）==========
 *	- drm_sched + sched_fence 与硬件时间线对齐
 *	- GPU reset / timeout / devcoredump
 *	- 与 amdgpu/i915/panfrost 等驱动对齐的 UAPI（若 fork Mesa）
 *	- IOMMU domain 与 per-process VM（视 IP 而定）
 *	- 固件 request_firmware + 版本校验 + 安全启动路径
 *
 * ========== 可选：drm_client 自测（主线 helper，按内核版本裁剪）==========
 * static const struct drm_client_funcs gpu_tmpl_client_funcs = {
 *	.owner		= THIS_MODULE,
 *	.unregister	= gpu_tmpl_client_unregister,
 * };
 * 在 drm_dev_register 成功后 drm_client_register() 挂接简单 fb 或测试 pattern。
 */

MODULE_AUTHOR("GPU Knowledge Base");
MODULE_DESCRIPTION(DRIVER_DESC);
MODULE_LICENSE("GPL");
