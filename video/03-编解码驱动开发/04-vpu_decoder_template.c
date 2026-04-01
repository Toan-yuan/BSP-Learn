// SPDX-License-Identifier: GPL-2.0
/*
 * 04-vpu_decoder_template.c
 *
 * Linux V4L2 mem2mem video decoder driver template (H.264 -> NV12).
 * Educational skeleton: replace TODO sections with SoC-specific logic.
 */

#include <linux/clk.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/slab.h>

#include <media/v4l2-device.h>
#include <media/v4l2-event.h>
#include <media/v4l2-fh.h>
#include <media/v4l2-ioctl.h>
#include <media/v4l2-mem2mem.h>
#include <media/videobuf2-dma-contig.h>
#include <media/videobuf2-v4l2.h>

#define DRIVER_NAME		"vpu_decoder"
#define VPU_MODULE_VERSION	"0.0.1-template"

/* ------------------------------------------------------------------ */
/* Supported pixel formats (customize with your firmware / hardware) */
/* ------------------------------------------------------------------ */

static const struct v4l2_frmsize_stepwise vpu_frmsize_stepwise = {
	.min_width = 176,
	.max_width = 4096,
	.step_width = 2,
	.min_height = 144,
	.max_height = 4096,
	.step_height = 2,
};

static const struct v4l2_fmtdesc vpu_formats[] = {
	{
		.pixelformat = V4L2_PIX_FMT_H264,
		.type = V4L2_BUF_TYPE_VIDEO_OUTPUT,
	},
	{
		.pixelformat = V4L2_PIX_FMT_NV12,
		.type = V4L2_BUF_TYPE_VIDEO_CAPTURE,
	},
};

enum vpu_codec_state {
	VPU_STATE_IDLE = 0,
	VPU_STATE_INIT,
	VPU_STATE_RUNNING,
	VPU_STATE_ERROR,
};

/* ------------------------------------------------------------------ */
/* Per-open context                                                    */
/* ------------------------------------------------------------------ */

struct vpu_ctx {
	struct v4l2_fh fh;
	struct v4l2_m2m_ctx *m2m_ctx;

	struct v4l2_pix_format src_fmt; /* OUTPUT: compressed bitstream */
	struct v4l2_pix_format dst_fmt; /* CAPTURE: decoded NV12 */

	enum vpu_codec_state codec_state;
	/* TODO: add extradata / SPS-PPS shadow, timestamp tracking, etc. */
};

static inline struct vpu_ctx *fh_to_ctx(struct v4l2_fh *fh)
{
	return container_of(fh, struct vpu_ctx, fh);
}

/* ------------------------------------------------------------------ */
/* Device (one per platform_device)                                    */
/* ------------------------------------------------------------------ */

struct vpu_dev {
	struct v4l2_device v4l2_dev;
	struct video_device *vfd;
	struct v4l2_m2m_dev *m2m_dev;

	struct device *dev;
	struct clk *clk;
	void __iomem *regs;
	int irq;

	spinlock_t irqlock; /* TODO: protect HW job queue if multi-context */
};

static inline struct vpu_dev *ctx_to_dev(struct vpu_ctx *ctx)
{
	return container_of(ctx->fh.vdev->v4l2_dev, struct vpu_dev, v4l2_dev);
}

/* ------------------------------------------------------------------ */
/* vb2 (DMA contiguous)                                                */
/* ------------------------------------------------------------------ */

static int vpu_queue_setup(struct vb2_queue *vq,
			   unsigned int *nbuffers, unsigned int *nplanes,
			   unsigned int sizes[], struct device *alloc_devs[])
{
	struct vpu_ctx *ctx = vb2_get_drv_priv(vq);
	struct v4l2_pix_format *fmt;
	unsigned int size;

	if (V4L2_TYPE_IS_OUTPUT(vq->type))
		fmt = &ctx->src_fmt;
	else
		fmt = &ctx->dst_fmt;

	if (*nplanes)
		return sizes[0] < fmt->sizeimage ? -EINVAL : 0;

	*nplanes = 1;
	size = fmt->sizeimage;
	sizes[0] = size;
	/* TODO: set alloc_devs[0] for proper IOMMU / cache domain if needed */
	return 0;
}

static int vpu_buf_prepare(struct vb2_buffer *vb)
{
	struct vb2_v4l2_buffer *vbuf = to_vb2_v4l2_buffer(vb);
	struct vpu_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	struct v4l2_pix_format *fmt;

	if (V4L2_TYPE_IS_OUTPUT(vb->vb2_queue->type))
		fmt = &ctx->src_fmt;
	else
		fmt = &ctx->dst_fmt;

	if (vb2_plane_size(vb, 0) < fmt->sizeimage) {
		dev_dbg(ctx->fh.vdev->v4l2_dev->dev,
			"plane too small (%lu < %u)\n",
			vb2_plane_size(vb, 0), fmt->sizeimage);
		return -EINVAL;
	}

	if (V4L2_TYPE_IS_CAPTURE(vb->vb2_queue->type)) {
		vb2_set_plane_payload(vb, 0, fmt->sizeimage);
		vbuf->field = V4L2_FIELD_NONE;
	}
	/* OUTPUT: bytesused 由用户 qbuf 指定；TODO: 校验 H.264 AU 边界 */

	/* TODO: sync cache for OUTPUT buffers before DMA read */
	return 0;
}

static void vpu_buf_queue(struct vb2_buffer *vb)
{
	struct vb2_v4l2_buffer *vbuf = to_vb2_v4l2_buffer(vb);
	struct vpu_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);

	v4l2_m2m_buf_queue(ctx->m2m_ctx, vbuf);
}

static int vpu_start_streaming(struct vb2_queue *vq, unsigned int count)
{
	struct vpu_ctx *ctx = vb2_get_drv_priv(vq);

	/* TODO: prime hardware / parser for this queue direction */
	if (ctx->codec_state == VPU_STATE_IDLE)
		ctx->codec_state = VPU_STATE_INIT;
	return 0;
}

static void vpu_stop_streaming(struct vb2_queue *vq)
{
	struct vpu_ctx *ctx = vb2_get_drv_priv(vq);
	struct vb2_v4l2_buffer *vbuf;

	/* TODO: abort in-flight decode on this queue (per direction) */
	for (;;) {
		if (V4L2_TYPE_IS_OUTPUT(vq->type))
			vbuf = v4l2_m2m_src_buf_remove(ctx->m2m_ctx);
		else
			vbuf = v4l2_m2m_dst_buf_remove(ctx->m2m_ctx);
		if (!vbuf)
			break;
		v4l2_m2m_buf_done(vbuf, VB2_BUF_STATE_ERROR);
	}

	ctx->codec_state = VPU_STATE_IDLE;
}

static const struct vb2_ops vpu_vb2_ops = {
	.queue_setup		= vpu_queue_setup,
	.buf_prepare		= vpu_buf_prepare,
	.buf_queue		= vpu_buf_queue,
	.start_streaming	= vpu_start_streaming,
	.stop_streaming		= vpu_stop_streaming,
	/* TODO: .buf_finish / .wait_prepare / .wait_finish if required */
};

static int vpu_queue_init(void *priv, struct vb2_queue *src_vq,
			  struct vb2_queue *dst_vq)
{
	struct vpu_ctx *ctx = priv;
	struct video_device *vdev = ctx->fh.vdev;
	int ret;

	src_vq->type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
	src_vq->io_modes = VB2_MMAP | VB2_DMABUF;
	src_vq->drv_priv = ctx;
	src_vq->buf_struct_size = sizeof(struct vb2_v4l2_buffer);
	src_vq->ops = &vpu_vb2_ops;
	src_vq->mem_ops = &vb2_dma_contig_memops;
	src_vq->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	src_vq->lock = &vdev->v4l2_dev->lock;
	src_vq->dev = vdev->v4l2_dev->dev;

	ret = vb2_queue_init(src_vq);
	if (ret)
		return ret;

	dst_vq->type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	dst_vq->io_modes = VB2_MMAP | VB2_DMABUF;
	dst_vq->drv_priv = ctx;
	dst_vq->buf_struct_size = sizeof(struct vb2_v4l2_buffer);
	dst_vq->ops = &vpu_vb2_ops;
	dst_vq->mem_ops = &vb2_dma_contig_memops;
	dst_vq->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	dst_vq->lock = &vdev->v4l2_dev->lock;
	dst_vq->dev = vdev->v4l2_dev->dev;

	return vb2_queue_init(dst_vq);
}

/* ------------------------------------------------------------------ */
/* v4l2_m2m_ops                                                        */
/* ------------------------------------------------------------------ */

static void vpu_device_run(void *priv)
{
	struct vpu_ctx *ctx = priv;
	struct vpu_dev *vpu = ctx_to_dev(ctx);
	struct vb2_v4l2_buffer *src_buf, *dst_buf;

	src_buf = v4l2_m2m_next_src_buf(ctx->m2m_ctx);
	dst_buf = v4l2_m2m_next_dst_buf(ctx->m2m_ctx);
	if (!src_buf || !dst_buf) {
		/* TODO: handle partial pipeline states */
		return;
	}

	/* TODO:
	 * 1) Program source DMA address + bytesused from src_buf
	 * 2) Program destination NV12 plane(s) / stride
	 * 3) Kick decoder / wait for IRQ (this run is sync scheduling hook)
	 */
	dev_dbg(vpu->dev, "device_run: src idx %u dst idx %u\n",
		src_buf->vb2_buf.index, dst_buf->vb2_buf.index);

	ctx->codec_state = VPU_STATE_RUNNING;
	/* Real drivers: trigger HW here; completion in IRQ -> buf_done */
}

static int vpu_job_ready(void *priv)
{
	struct vpu_ctx *ctx = priv;

	if (ctx->codec_state == VPU_STATE_ERROR)
		return 0;

	return v4l2_m2m_num_src_bufs_ready(ctx->m2m_ctx) >= 1 &&
	       v4l2_m2m_num_dst_bufs_ready(ctx->m2m_ctx) >= 1;
}

static void vpu_job_abort(void *priv)
{
	struct vpu_ctx *ctx = priv;

	/* TODO: reset hardware slice / clear bitstream FIFO */
	ctx->codec_state = VPU_STATE_IDLE;
}

static const struct v4l2_m2m_ops vpu_m2m_ops = {
	.device_run	= vpu_device_run,
	.job_ready	= vpu_job_ready,
	.job_abort	= vpu_job_abort,
};

/* ------------------------------------------------------------------ */
/* file / v4l2 ioctl                                                   */
/* ------------------------------------------------------------------ */

static int vpu_querycap(struct file *file, void *priv,
			struct v4l2_capability *cap)
{
	strscpy(cap->driver, DRIVER_NAME, sizeof(cap->driver));
	strscpy(cap->card, "VPU H.264 Decoder (template)", sizeof(cap->card));
	strscpy(cap->bus_info, "platform:vpu-decoder", sizeof(cap->bus_info));

	return 0;
}

static int vpu_enum_fmt(struct file *file, void *priv,
			struct v4l2_fmtdesc *f)
{
	unsigned int i, idx = 0;

	for (i = 0; i < ARRAY_SIZE(vpu_formats); i++) {
		if (vpu_formats[i].type != f->type)
			continue;
		if (idx == f->index) {
			f->pixelformat = vpu_formats[i].pixelformat;
			f->flags = 0;
			return 0;
		}
		idx++;
	}
	return -EINVAL;
}

static int vpu_g_fmt(struct file *file, void *priv, struct v4l2_format *f)
{
	struct vpu_ctx *ctx = fh_to_ctx(priv);

	if (f->type == V4L2_BUF_TYPE_VIDEO_OUTPUT)
		f->fmt.pix = ctx->src_fmt;
	else if (f->type == V4L2_BUF_TYPE_VIDEO_CAPTURE)
		f->fmt.pix = ctx->dst_fmt;
	else
		return -EINVAL;
	return 0;
}

static int vpu_try_fmt(struct file *file, void *priv, struct v4l2_format *f)
{
	struct v4l2_pix_format *pix = &f->fmt.pix;

	if (f->type == V4L2_BUF_TYPE_VIDEO_OUTPUT) {
		if (pix->pixelformat != V4L2_PIX_FMT_H264)
			pix->pixelformat = V4L2_PIX_FMT_H264;
	} else if (f->type == V4L2_BUF_TYPE_VIDEO_CAPTURE) {
		if (pix->pixelformat != V4L2_PIX_FMT_NV12)
			pix->pixelformat = V4L2_PIX_FMT_NV12;
	} else {
		return -EINVAL;
	}

	pix->width = clamp(pix->width, vpu_frmsize_stepwise.min_width,
			   vpu_frmsize_stepwise.max_width);
	pix->height = clamp(pix->height, vpu_frmsize_stepwise.min_height,
			    vpu_frmsize_stepwise.max_height);
	pix->width = ALIGN(pix->width, vpu_frmsize_stepwise.step_width);
	pix->height = ALIGN(pix->height, vpu_frmsize_stepwise.step_height);
	pix->field = V4L2_FIELD_NONE;
	pix->colorspace = V4L2_COLORSPACE_REC709;
	pix->num_planes = 1;

	if (pix->pixelformat == V4L2_PIX_FMT_H264)
		pix->sizeimage = pix->width * pix->height; /* TODO: bitstream budget */
	else
		pix->sizeimage = pix->width * pix->height * 3 / 2;

	return 0;
}

static int vpu_s_fmt(struct file *file, void *priv, struct v4l2_format *f)
{
	struct vpu_ctx *ctx = fh_to_ctx(priv);
	int ret;

	ret = vpu_try_fmt(file, priv, f);
	if (ret)
		return ret;

	if (vb2_is_busy(v4l2_m2m_get_vq(ctx->m2m_ctx, f->type)))
		return -EBUSY;

	if (f->type == V4L2_BUF_TYPE_VIDEO_OUTPUT)
		ctx->src_fmt = f->fmt.pix;
	else
		ctx->dst_fmt = f->fmt.pix;

	return 0;
}

static const struct v4l2_ioctl_ops vpu_ioctl_ops = {
	.vidioc_querycap		= vpu_querycap,
	.vidioc_enum_fmt_vid_cap	= vpu_enum_fmt,
	.vidioc_enum_fmt_vid_out	= vpu_enum_fmt,
	.vidioc_g_fmt_vid_cap		= vpu_g_fmt,
	.vidioc_g_fmt_vid_out		= vpu_g_fmt,
	.vidioc_try_fmt_vid_cap		= vpu_try_fmt,
	.vidioc_try_fmt_vid_out		= vpu_try_fmt,
	.vidioc_s_fmt_vid_cap		= vpu_s_fmt,
	.vidioc_s_fmt_vid_out		= vpu_s_fmt,
	.vidioc_reqbufs			= v4l2_m2m_ioctl_reqbufs,
	.vidioc_querybuf		= v4l2_m2m_ioctl_querybuf,
	.vidioc_qbuf			= v4l2_m2m_ioctl_qbuf,
	.vidioc_dqbuf			= v4l2_m2m_ioctl_dqbuf,
	.vidioc_prepare_buf		= v4l2_m2m_ioctl_prepare_buf,
	.vidioc_create_bufs		= v4l2_m2m_ioctl_create_bufs,
	.vidioc_expbuf			= v4l2_m2m_ioctl_expbuf,
	.vidioc_streamon		= v4l2_m2m_ioctl_streamon,
	.vidioc_streamoff		= v4l2_m2m_ioctl_streamoff,
	.vidioc_subscribe_event		= v4l2_event_subscribe,
	.vidioc_unsubscribe_event	= v4l2_event_unsubscribe,
};

static int vpu_open(struct file *file)
{
	struct vpu_dev *vpu = video_drvdata(file);
	struct vpu_ctx *ctx;
	int ret;

	ctx = kzalloc(sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	v4l2_fh_init(&ctx->fh, video_devdata(file));
	ctx->fh.m2m_ctx = v4l2_m2m_ctx_init(vpu->m2m_dev, ctx, vpu_queue_init);
	if (IS_ERR(ctx->fh.m2m_ctx)) {
		ret = PTR_ERR(ctx->fh.m2m_ctx);
		goto err_fh;
	}
	ctx->m2m_ctx = ctx->fh.m2m_ctx;

	ctx->src_fmt.pixelformat = V4L2_PIX_FMT_H264;
	ctx->src_fmt.width = 1280;
	ctx->src_fmt.height = 720;
	ctx->src_fmt.field = V4L2_FIELD_NONE;
	ctx->src_fmt.colorspace = V4L2_COLORSPACE_DEFAULT;
	ctx->src_fmt.sizeimage = ctx->src_fmt.width * ctx->src_fmt.height;

	ctx->dst_fmt.pixelformat = V4L2_PIX_FMT_NV12;
	ctx->dst_fmt.width = 1280;
	ctx->dst_fmt.height = 720;
	ctx->dst_fmt.field = V4L2_FIELD_NONE;
	ctx->dst_fmt.colorspace = V4L2_COLORSPACE_REC709;
	ctx->dst_fmt.sizeimage = ctx->dst_fmt.width * ctx->dst_fmt.height * 3 / 2;

	ctx->codec_state = VPU_STATE_IDLE;

	v4l2_fh_add(&ctx->fh, file);

	/* TODO: CONFIG_MEDIA_CONTROLLER 下于 probe 中调用 v4l2_m2m_register_media_controller */

	pm_runtime_get_sync(vpu->dev);

	return 0;

err_fh:
	v4l2_fh_exit(&ctx->fh);
	kfree(ctx);
	return ret;
}

static int vpu_release(struct file *file)
{
	struct vpu_ctx *ctx = fh_to_ctx(file->private_data);
	struct vpu_dev *vpu = ctx_to_dev(ctx);

	v4l2_fh_del(&ctx->fh, file);
	v4l2_fh_exit(&ctx->fh);
	v4l2_m2m_ctx_release(ctx->m2m_ctx);
	kfree(ctx);
	pm_runtime_put_autosuspend(vpu->dev);
	return 0;
}

static const struct v4l2_file_operations vpu_fops = {
	.owner		= THIS_MODULE,
	.open		= vpu_open,
	.release	= vpu_release,
	.poll		= v4l2_m2m_fop_poll,
	.unlocked_ioctl	= video_ioctl2,
	.mmap		= v4l2_m2m_fop_mmap,
};

/* ------------------------------------------------------------------ */
/* IRQ: decode done                                                    */
/* ------------------------------------------------------------------ */

static irqreturn_t vpu_irq_handler(int irq, void *dev_id)
{
	struct vpu_dev *vpu = dev_id;
	struct vpu_ctx *ctx;
	void *priv;
	unsigned long flags;

	/* TODO: read interrupt status register, mask/clear */
	spin_lock_irqsave(&vpu->irqlock, flags);

	priv = v4l2_m2m_get_curr_priv(vpu->m2m_dev);
	if (!priv) {
		spin_unlock_irqrestore(&vpu->irqlock, flags);
		return IRQ_NONE;
	}
	ctx = priv;

	/* TODO: check error bits, update ctx->codec_state */

	/* Example completion path (normally matches scheduled job): */
	{
		struct vb2_v4l2_buffer *src, *dst;

		src = v4l2_m2m_src_buf_remove(ctx->m2m_ctx);
		dst = v4l2_m2m_dst_buf_remove(ctx->m2m_ctx);
		if (src && dst) {
			/* TODO: propagate timestamp / field from bitstream */
			dst->vb2_buf.timestamp = src->vb2_buf.timestamp;
			dst->sequence = src->sequence;
			v4l2_m2m_buf_done(src, VB2_BUF_STATE_DONE);
			v4l2_m2m_buf_done(dst, VB2_BUF_STATE_DONE);
		}
		v4l2_m2m_job_finish(vpu->m2m_dev, ctx->m2m_ctx);
	}

	spin_unlock_irqrestore(&vpu->irqlock, flags);
	return IRQ_HANDLED;
}

/* ------------------------------------------------------------------ */
/* Runtime PM                                                          */
/* ------------------------------------------------------------------ */

static int vpu_runtime_suspend(struct device *dev)
{
	struct vpu_dev *vpu = dev_get_drvdata(dev);

	/* TODO: optional: save minimal context if firmware allows */
	clk_disable_unprepare(vpu->clk);
	return 0;
}

static int vpu_runtime_resume(struct device *dev)
{
	struct vpu_dev *vpu = dev_get_drvdata(dev);
	int ret;

	ret = clk_prepare_enable(vpu->clk);
	if (ret)
		return ret;

	/* TODO: restore clocks / reset sequence / firmware load */
	return 0;
}

static const struct dev_pm_ops vpu_pm_ops = {
	RUNTIME_PM_OPS(vpu_runtime_suspend, vpu_runtime_resume, NULL)
};

/* ------------------------------------------------------------------ */
/* platform_driver                                                     */
/* ------------------------------------------------------------------ */

static int vpu_probe(struct platform_device *pdev)
{
	struct vpu_dev *vpu;
	struct video_device *vfd;
	int ret;

	vpu = devm_kzalloc(&pdev->dev, sizeof(*vpu), GFP_KERNEL);
	if (!vpu)
		return -ENOMEM;

	vpu->dev = &pdev->dev;
	platform_set_drvdata(pdev, vpu);
	spin_lock_init(&vpu->irqlock);

	vpu->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(vpu->regs))
		return PTR_ERR(vpu->regs);

	vpu->clk = devm_clk_get_optional(&pdev->dev, NULL);
	if (IS_ERR(vpu->clk))
		return PTR_ERR(vpu->clk);

	vpu->irq = platform_get_irq_optional(pdev, 0);
	if (vpu->irq > 0) {
		ret = devm_request_irq(&pdev->dev, vpu->irq, vpu_irq_handler,
				       IRQF_SHARED, DRIVER_NAME, vpu);
		if (ret)
			return ret;
	}

	ret = v4l2_device_register(&pdev->dev, &vpu->v4l2_dev);
	if (ret)
		return ret;

	vpu->m2m_dev = v4l2_m2m_init(&vpu_m2m_ops);
	if (IS_ERR(vpu->m2m_dev)) {
		ret = PTR_ERR(vpu->m2m_dev);
		goto err_v4l2;
	}

	vfd = video_device_alloc();
	if (!vfd) {
		ret = -ENOMEM;
		goto err_m2m;
	}

	vfd->fops = &vpu_fops;
	vfd->ioctl_ops = &vpu_ioctl_ops;
	vfd->release = video_device_release;
	vfd->lock = &vpu->v4l2_dev.lock;
	vfd->vfl_dir = VFL_DIR_M2M;
	vfd->device_caps = V4L2_CAP_STREAMING | V4L2_CAP_VIDEO_M2M;
	vfd->v4l2_dev = &vpu->v4l2_dev;
	snprintf(vfd->name, sizeof(vfd->name), "%s", "vpu-decoder");

	video_set_drvdata(vfd, vpu);
	vpu->vfd = vfd;

	ret = video_register_device(vfd, VFL_TYPE_VIDEO, -1);
	if (ret)
		goto err_vfd;

	v4l2_info(&vpu->v4l2_dev, "registered as %s\n",
		  video_node_name(vfd));

	pm_runtime_enable(&pdev->dev);
	return 0;

err_vfd:
	video_device_release(vfd);
err_m2m:
	v4l2_m2m_release(vpu->m2m_dev);
err_v4l2:
	v4l2_device_unregister(&vpu->v4l2_dev);
	return ret;
}

static void vpu_remove(struct platform_device *pdev)
{
	struct vpu_dev *vpu = platform_get_drvdata(pdev);

	pm_runtime_disable(&pdev->dev);
	video_unregister_device(vpu->vfd);
	v4l2_m2m_release(vpu->m2m_dev);
	v4l2_device_unregister(&vpu->v4l2_dev);
}

static const struct of_device_id vpu_of_match[] = {
	{ .compatible = "vendor,soc-vpu-decoder" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, vpu_of_match);

static struct platform_driver vpu_driver = {
	.probe	= vpu_probe,
	/* TODO: 6.11+ 可使用 .remove_new = vpu_remove */
	.remove = vpu_remove,
	.driver = {
		.name		= DRIVER_NAME,
		.of_match_table	= vpu_of_match,
		.pm		= pm_ptr(&vpu_pm_ops),
	},
};

module_platform_driver(vpu_driver);

MODULE_AUTHOR("Template");
MODULE_DESCRIPTION("V4L2 M2M VPU decoder driver template (H.264 -> NV12)");
MODULE_VERSION(VPU_MODULE_VERSION);
MODULE_LICENSE("GPL");
