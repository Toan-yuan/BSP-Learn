// SPDX-License-Identifier: GPL-2.0
/*
 * usb_gadget_template.c
 *
 * Linux USB Gadget Function 驱动模板（ConfigFS / composite 框架）
 *
 * 关键概念（中文摘要）：
 *
 * 1) USB Composite / ConfigFS Gadget
 *    - 用户态通过 configfs（/sys/kernel/config/usb_gadget/...）组装 UDC、设备描述符、
 *      配置、各 Function；内核侧每个 Function 以 usb_function_driver 注册，
 *      由 gadget 核心在绑定配置时调用 bind/set_alt/disable 等回调。
 *
 * 2) usb_function_instance（实例）与 usb_function（运行时）
 *    - instance：对应 ConfigFS 里创建的一个逻辑实例（可带可配置参数）。
 *    - function：绑定到某个 usb_configuration 后的运行态对象，持有端点、请求等。
 *
 * 3) 描述符层次
 *    - 设备/配置级描述符通常由 composite 层与用户态模板提供；Function 驱动主要提供
 *      接口描述符与端点描述符（FS/HS 可各一套，SS 再一套），经 usb_assign_descriptors()
 *      注册到 usb_function。
 *
 * 4) 端点与 usb_request
 *    - bind 阶段通过 usb_ep_autoconfig() 申请 Bulk/Interrupt/Iso 端点；
 *      传输通过 usb_ep_alloc_request() + usb_ep_queue()，完成时在 complete 回调里处理。
 *
 * 5) 电源管理
 *    - suspend/resume 在总线级休眠唤醒时被调用，应停止队列、处理未完成请求，
 *      唤醒后按业务恢复传输（本模板以日志与标志位示意）。
 *
 * 使用提示：将本文件纳入内核树 drivers/usb/gadget/function/ 并配合 Kconfig/Makefile，
 * 或在树外以兼容方式编译为模块（需与目标内核版本匹配的头文件与导出符号）。
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/err.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/usb/ch9.h>
#include <linux/usb/gadget.h>
#include <linux/usb/composite.h>
#include <linux/configfs.h>

#define DRIVER_DESC	"USB Gadget bulk loopback template function"
#define DRIVER_VERSION	"0.1"

/* 默认单包缓冲长度（可通过 configfs 属性 bulk_qlen 调整，在 alloc_func 时读取） */
#define TEMPLATE_DEFAULT_QLEN	512U
#define TEMPLATE_QLEN_MIN	64U
#define TEMPLATE_QLEN_MAX	16384U

/*------------------------- 每 Function 私有数据 -------------------------*/

struct f_template {
	struct usb_function	func;
	struct usb_gadget	*gadget;
	struct usb_ep		*in_ep;
	struct usb_ep		*out_ep;
	struct usb_request	*in_req;
	struct usb_request	*out_req;

	/* 从 template_opts 拷贝的队列长度（字节） */
	unsigned int		qlen;

	spinlock_t		lock;
	bool			alt_enabled;
	bool			suspended;

	/* 简单统计，便于调试 */
	unsigned long		tx_bytes;
	unsigned long		rx_bytes;
};

static inline struct f_template *func_to_template(struct usb_function *f)
{
	return container_of(f, struct f_template, func);
}

/*------------------------- ConfigFS：可配置实例 -------------------------*/

struct template_opts {
	struct usb_function_instance	func_inst;
	unsigned int			bulk_qlen;
};

static inline struct template_opts *to_template_opts(struct usb_function_instance *fi)
{
	return container_of(fi, struct template_opts, func_inst);
}

/*------------------------- 接口与端点描述符（FS / HS） -------------------------
 * 说明：bEndpointAddress 在 bind 里由 usb_ep_autoconfig() 填入；
 *       wMaxPacketSize 按速度区分（FS Bulk 最大 64，HS Bulk 最大 512）。
 * 设备描述符（bcdUSB、bDeviceClass 等）与配置描述符由 composite + 用户态 gadget 脚本提供，
 * 本 Function 只贡献接口与端点描述符块。
 */

static struct usb_interface_descriptor template_intf_fs_desc = {
	.bLength		= sizeof(template_intf_fs_desc),
	.bDescriptorType	= USB_DT_INTERFACE,
	/* .bInterfaceNumber 由 usb_interface_id() 动态分配 */
	.bNumEndpoints		= 2,
	.bInterfaceClass	= USB_CLASS_VENDOR_SPEC,
	.bInterfaceSubClass	= 0,
	.bInterfaceProtocol	= 0,
	/* .iInterface 在 bind 里 usb_string_id() */
};

static struct usb_endpoint_descriptor template_fs_bulk_in_desc = {
	.bLength		= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,
	.bEndpointAddress	= USB_DIR_IN,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize		= cpu_to_le16(64),
};

static struct usb_endpoint_descriptor template_fs_bulk_out_desc = {
	.bLength		= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,
	.bEndpointAddress	= USB_DIR_OUT,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize		= cpu_to_le16(64),
};

static struct usb_endpoint_descriptor template_hs_bulk_in_desc = {
	.bLength		= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,
	.bEndpointAddress	= USB_DIR_IN,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize		= cpu_to_le16(512),
};

static struct usb_endpoint_descriptor template_hs_bulk_out_desc = {
	.bLength		= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,
	.bEndpointAddress	= USB_DIR_OUT,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize		= cpu_to_le16(512),
};

/* 描述符表：以 NULL 结尾，供 usb_assign_descriptors() 使用 */
static struct usb_descriptor_header *template_fs_descs[] = {
	(struct usb_descriptor_header *) &template_intf_fs_desc,
	(struct usb_descriptor_header *) &template_fs_bulk_in_desc,
	(struct usb_descriptor_header *) &template_fs_bulk_out_desc,
	NULL,
};

static struct usb_descriptor_header *template_hs_descs[] = {
	(struct usb_descriptor_header *) &template_intf_fs_desc,
	(struct usb_descriptor_header *) &template_hs_bulk_in_desc,
	(struct usb_descriptor_header *) &template_hs_bulk_out_desc,
	NULL,
};

/* 字符串：iInterface（语言 ID 0x0409 = English US） */
static struct usb_string template_strings[] = {
	[0].s = "Template Bulk Loopback",
	{ }
};

static struct usb_gadget_strings template_stringtab = {
	.language = 0x0409,
	.strings = template_strings,
};

static struct usb_gadget_strings *template_stringtabs[] = {
	&template_stringtab,
	NULL,
};

/*------------------------- 请求完成回调：数据路径示意 -------------------------
 * 典型 Bulk 设备：
 *   - OUT complete：从主机收到数据，解析协议后可能再 queue IN 把应答发回。
 *   - IN complete：上一包已发出，可继续 queue 下一包或唤醒写侧。
 * 本模板实现简易回环：OUT 完成后将收到的数据原样 queue 到 IN（演示双端点协同）。
 */

static int template_queue_out(struct f_template *t);
static int template_queue_in(struct f_template *t, unsigned int length);

static void template_complete(struct usb_ep *ep, struct usb_request *req)
{
	struct f_template *t = ep->driver_data;
	unsigned long flags;
	int status = req->status;

	if (!t)
		return;

	spin_lock_irqsave(&t->lock, flags);

	if (t->suspended || !t->alt_enabled) {
		spin_unlock_irqrestore(&t->lock, flags);
		return;
	}

	if (status != 0) {
		if (status != -ECONNRESET && status != -ESHUTDOWN)
			pr_debug("template: %s complete status %d\n", ep->name, status);
		if (ep == t->out_ep)
			template_queue_out(t);
		spin_unlock_irqrestore(&t->lock, flags);
		return;
	}

	if (ep == t->out_ep) {
		t->rx_bytes += req->actual;
		if (req->actual > 0 && t->in_req && t->in_req->buf) {
			unsigned int n = min_t(unsigned int, req->actual, t->qlen);

			memcpy(t->in_req->buf, req->buf, n);
			spin_unlock_irqrestore(&t->lock, flags);
			template_queue_in(t, n);
			return;
		}
		template_queue_out(t);
	} else if (ep == t->in_ep) {
		t->tx_bytes += req->actual;
		template_queue_out(t);
	}

	spin_unlock_irqrestore(&t->lock, flags);
}

static int template_queue_out(struct f_template *t)
{
	int ret;

	if (!t->out_ep || !t->out_req)
		return -EINVAL;

	t->out_req->length = t->qlen;
	t->out_req->zero = 0;
	ret = usb_ep_queue(t->out_ep, t->out_req, GFP_ATOMIC);
	if (ret)
		pr_err("template: queue OUT failed: %d\n", ret);
	return ret;
}

static int template_queue_in(struct f_template *t, unsigned int length)
{
	int ret;

	if (!t->in_ep || !t->in_req)
		return -EINVAL;

	t->in_req->length = length;
	t->in_req->zero = (length % usb_endpoint_maxp(t->in_ep->desc) == 0);
	ret = usb_ep_queue(t->in_ep, t->in_req, GFP_ATOMIC);
	if (ret)
		pr_err("template: queue IN failed: %d\n", ret);
	return ret;
}

/*------------------------- usb_function 回调 -------------------------*/

static void template_free_func(struct usb_function *f)
{
	kfree(func_to_template(f));
}

static void template_unbind(struct usb_configuration *c, struct usb_function *f)
{
	struct f_template *t = func_to_template(f);

	usb_free_all_descriptors(f);

	if (t->in_req) {
		kfree(t->in_req->buf);
		t->in_req->buf = NULL;
		usb_ep_free_request(t->in_ep, t->in_req);
		t->in_req = NULL;
	}
	if (t->out_req) {
		kfree(t->out_req->buf);
		t->out_req->buf = NULL;
		usb_ep_free_request(t->out_ep, t->out_req);
		t->out_req = NULL;
	}

	if (t->out_ep)
		t->out_ep->driver_data = NULL;
	if (t->in_ep)
		t->in_ep->driver_data = NULL;
	t->out_ep = NULL;
	t->in_ep = NULL;
	t->gadget = NULL;
}

static int template_bind(struct usb_configuration *c, struct usb_function *f)
{
	struct f_template *t = func_to_template(f);
	struct usb_gadget *gadget = c->cdev->gadget;
	struct usb_ep *ep;
	int id, ret;

	t->gadget = gadget;
	id = usb_interface_id(c, f);
	if (id < 0)
		return id;
	template_intf_fs_desc.bInterfaceNumber = id;

	id = usb_string_id(c->cdev);
	if (id < 0)
		return id;
	template_strings[0].id = id;
	template_intf_fs_desc.iInterface = id;

	ep = usb_ep_autoconfig(gadget, &template_fs_bulk_in_desc);
	if (!ep)
		return -ENODEV;
	ep->driver_data = t;
	t->in_ep = ep;

	ep = usb_ep_autoconfig(gadget, &template_fs_bulk_out_desc);
	if (!ep) {
		t->in_ep->driver_data = NULL;
		t->in_ep = NULL;
		return -ENODEV;
	}
	ep->driver_data = t;
	t->out_ep = ep;

	ret = usb_assign_descriptors(f, template_fs_descs, template_hs_descs, NULL);
	if (ret)
		goto fail_desc;

	t->in_req = usb_ep_alloc_request(t->in_ep, GFP_KERNEL);
	if (!t->in_req) {
		ret = -ENOMEM;
		goto fail_req;
	}
	t->in_req->complete = template_complete;

	t->out_req = usb_ep_alloc_request(t->out_ep, GFP_KERNEL);
	if (!t->out_req) {
		ret = -ENOMEM;
		goto fail_req;
	}
	t->out_req->complete = template_complete;

	t->in_req->buf = kmalloc(t->qlen, GFP_KERNEL);
	t->out_req->buf = kmalloc(t->qlen, GFP_KERNEL);
	if (!t->in_req->buf || !t->out_req->buf) {
		ret = -ENOMEM;
		goto fail_buf;
	}

	return 0;

fail_buf:
	kfree(t->in_req->buf);
	kfree(t->out_req->buf);
	t->in_req->buf = NULL;
	t->out_req->buf = NULL;
fail_req:
	if (t->out_req) {
		usb_ep_free_request(t->out_ep, t->out_req);
		t->out_req = NULL;
	}
	if (t->in_req) {
		usb_ep_free_request(t->in_ep, t->in_req);
		t->in_req = NULL;
	}
fail_desc:
	usb_free_all_descriptors(f);
	if (t->out_ep) {
		t->out_ep->driver_data = NULL;
		t->out_ep = NULL;
	}
	if (t->in_ep) {
		t->in_ep->driver_data = NULL;
		t->in_ep = NULL;
	}
	return ret;
}

static void template_disable(struct usb_function *f)
{
	struct f_template *t = func_to_template(f);
	unsigned long flags;

	spin_lock_irqsave(&t->lock, flags);
	t->alt_enabled = false;
	spin_unlock_irqrestore(&t->lock, flags);

	if (t->in_ep) {
		usb_ep_dequeue(t->in_ep, t->in_req);
		usb_ep_disable(t->in_ep);
	}
	if (t->out_ep) {
		usb_ep_dequeue(t->out_ep, t->out_req);
		usb_ep_disable(t->out_ep);
	}
}

static int template_set_alt(struct usb_function *f, unsigned interface, unsigned alt)
{
	struct f_template *t = func_to_template(f);
	unsigned long flags;
	int ret;

	if (interface != template_intf_fs_desc.bInterfaceNumber || alt != 0)
		return -EINVAL;

	template_disable(f);

	ret = usb_ep_enable(t->in_ep);
	if (ret)
		return ret;
	ret = usb_ep_enable(t->out_ep);
	if (ret) {
		usb_ep_disable(t->in_ep);
		return ret;
	}

	spin_lock_irqsave(&t->lock, flags);
	t->alt_enabled = true;
	spin_unlock_irqrestore(&t->lock, flags);

	/* 从 OUT 开始：主机先写，设备回环再 IN */
	return template_queue_out(t);
}

static int template_get_alt(struct usb_function *f, unsigned interface)
{
	/* 本模板仅 altsetting 0；与多数单接口 Function 一致，固定返回 0 */
	if (interface != template_intf_fs_desc.bInterfaceNumber)
		return -EINVAL;
	return 0;
}

/* 电源管理：总线 suspend 时标记并依赖 complete 路径不再继续 queue；resume 仅清标志 */
static void template_suspend(struct usb_function *f)
{
	struct f_template *t = func_to_template(f);
	unsigned long flags;

	spin_lock_irqsave(&t->lock, flags);
	t->suspended = true;
	spin_unlock_irqrestore(&t->lock, flags);

	pr_debug("template: suspend (tx=%lu rx=%lu)\n", t->tx_bytes, t->rx_bytes);
}

static void template_resume(struct usb_function *f)
{
	struct f_template *t = func_to_template(f);
	unsigned long flags;

	spin_lock_irqsave(&t->lock, flags);
	t->suspended = false;
	spin_unlock_irqrestore(&t->lock, flags);

	/* 若配置仍激活，可在此重新 template_queue_out(t)；本模板依赖主机重新触发传输 */
	pr_debug("template: resume\n");
}

static const struct usb_function_ops template_func_ops = {
	.bind		= template_bind,
	.unbind		= template_unbind,
	.free_func	= template_free_func,
	.set_alt	= template_set_alt,
	.get_alt	= template_get_alt,
	.disable	= template_disable,
	.suspend	= template_suspend,
	.resume		= template_resume,
};

static struct usb_function *template_alloc_func(struct usb_function_instance *fi)
{
	struct template_opts *opts = to_template_opts(fi);
	struct f_template *t;

	t = kzalloc(sizeof(*t), GFP_KERNEL);
	if (!t)
		return ERR_PTR(-ENOMEM);

	spin_lock_init(&t->lock);
	t->qlen = clamp_val(opts->bulk_qlen, TEMPLATE_QLEN_MIN, TEMPLATE_QLEN_MAX);

	t->func.name = "template_bulk";
	t->func.strings = template_stringtabs;
	t->func.fs_descriptors = template_fs_descs;
	t->func.hs_descriptors = template_hs_descs;
	t->func.ops = &template_func_ops;

	return &t->func;
}

/*------------------------- ConfigFS 属性：bulk_qlen -------------------------*/

static ssize_t template_bulk_qlen_show(struct config_item *item, char *page)
{
	struct template_opts *opts = to_template_opts(to_usb_function_instance(item));

	return sprintf(page, "%u\n", opts->bulk_qlen);
}

static ssize_t template_bulk_qlen_store(struct config_item *item,
					const char *page, size_t len)
{
	struct template_opts *opts = to_template_opts(to_usb_function_instance(item));
	unsigned int val;
	int ret;

	ret = kstrtou32(page, 0, &val);
	if (ret)
		return ret;
	if (val < TEMPLATE_QLEN_MIN || val > TEMPLATE_QLEN_MAX)
		return -EINVAL;

	opts->bulk_qlen = val;
	return len;
}

CONFIGFS_ATTR(template_, bulk_qlen, 0644, template_bulk_qlen_show, template_bulk_qlen_store);

static struct configfs_attribute *template_attrs[] = {
	&template_attr_bulk_qlen,
	NULL,
};

static const struct config_item_type template_func_type = {
	.ct_item_ops	= &usb_function_item_ops,
	.ct_attrs	= template_attrs,
	.ct_owner	= THIS_MODULE,
};

static void template_free_inst(struct usb_function_instance *fi)
{
	kfree(to_template_opts(fi));
}

static int template_set_inst_name(struct usb_function_instance *fi, const char *name)
{
	return 0;
}

static struct usb_function_instance *template_alloc_inst(void)
{
	struct template_opts *opts;

	opts = kzalloc(sizeof(*opts), GFP_KERNEL);
	if (!opts)
		return ERR_PTR(-ENOMEM);

	opts->bulk_qlen = TEMPLATE_DEFAULT_QLEN;
	config_group_init_type_name(&opts->func_inst.group, "", &template_func_type);
	opts->func_inst.free_func_inst = template_free_inst;
	opts->func_inst.set_name = template_set_inst_name;

	return &opts->func_inst;
}

/*------------------------- 向 composite 核心注册 Function 驱动 -------------------------*/

static struct usb_function_driver template_usbfunc = {
	.name		= "template_bulk",
	.alloc_inst	= template_alloc_inst,
	.alloc_func	= template_alloc_func,
};

module_usb_function_driver(template_usbfunc);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION(DRIVER_DESC);
MODULE_VERSION(DRIVER_VERSION);
MODULE_AUTHOR("Template");

/*
 * （可选）usb_composite_driver：静态整机 gadget 可在模块 init 里 usb_composite_probe()
 * 注册默认配置与多个 usb_function；嵌入式产品更常用 ConfigFS + 本驱动的
 * module_usb_function_driver() 方式按需组合。
 *
 * 用户态 ConfigFS 示意：
 *   mkdir /sys/kernel/config/usb_gadget/g1/functions/template_bulk.0
 *   ln -s .../functions/template_bulk.0 .../configs/c.1/
 *   echo <udc_name> > .../UDC
 *
 * bulk_qlen：在将 function 链入配置之前写入
 *   echo 1024 > .../functions/template_bulk.0/bulk_qlen
 */
