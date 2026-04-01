/* gst_plugin_template.c
 *
 * GStreamer 视频滤镜插件模板（基于 GstVideoFilter → GstBaseTransform）
 *
 * 用途：嵌入式 / Linux 多媒体管线中的自定义 CPU 或硬件协同处理参考。
 *
 * 编译示例（需已安装 GStreamer 开发包）：
 *   gcc -fPIC -shared -o libgstmyfilter.so gst_plugin_template.c \
 *       `pkg-config --cflags --libs gstreamer-1.0 gstreamer-video-1.0`
 *
 * 使用：GST_PLUGIN_PATH=. gst-launch-1.0 videotestsrc ! myfilter gain=16 ! autovideosink
 *
 * 说明：本文件为教学模板，默认实现为简单的 YUV 平面增益（可替换为算法 / 硬件节点）。
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <string.h>

#include <gst/gst.h>
#include <gst/base/gstbasetransform.h>
#include <gst/video/gstvideofilter.h>
#include <gst/video/video.h>

/* 独立编译（无 config.h）时 GST_PLUGIN_DEFINE 依赖的占位宏 */
#ifndef PACKAGE_VERSION
#define PACKAGE_VERSION "0.1.0-template"
#endif
#ifndef PACKAGE_NAME
#define PACKAGE_NAME "gst-myfilter-template"
#endif
#ifndef GST_PACKAGE_ORIGIN
#define GST_PACKAGE_ORIGIN "https://example.com"
#endif

GST_DEBUG_CATEGORY_STATIC (gst_my_filter_debug);

/* 元素工厂名（插件内唯一）与 human-readable 名称 */
#define GST_TYPE_MY_FILTER (gst_my_filter_get_type ())
#define GST_MY_FILTER(obj) (G_TYPE_CHECK_INSTANCE_CAST ((obj), GST_TYPE_MY_FILTER, GstMyFilter))
#define GST_MY_FILTER_CLASS(klass) \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GST_TYPE_MY_FILTER, GstMyFilterClass))
#define GST_IS_MY_FILTER(obj) (G_TYPE_CHECK_INSTANCE_TYPE ((obj), GST_TYPE_MY_FILTER))
#define GST_IS_MY_FILTER_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE ((klass), GST_TYPE_MY_FILTER))

typedef struct _GstMyFilter GstMyFilter;
typedef struct _GstMyFilterClass GstMyFilterClass;

/* -------------------------------------------------------------------------- */
/* 实例结构体：每个 element 实例一份，存放运行时状态与属性缓存              */
/* GstVideoFilter 内部已持有 sink/src pad，并封装了与 GstVideoInfo 的协作   */
/* -------------------------------------------------------------------------- */
struct _GstMyFilter {
  GstVideoFilter videofilter;

  /* 协商成功后的格式信息（分辨率、stride、格式枚举等） */
  GstVideoInfo vinfo_in;
  GstVideoInfo vinfo_out;

  /* 资源是否已在 start() 中打开（DMA/设备句柄等可放此处） */
  gboolean resource_ready;

  /* 示例属性：亮度/增益偏移，演示 GObject 属性与处理逻辑联动 */
  gint gain;
};

/* 类结构体：整类共享，存放 vtable 指针与 pad 模板等 */
struct _GstMyFilterClass {
  GstVideoFilterClass parent_class;
};

enum { PROP_0, PROP_GAIN, PROP_LAST };

static GstStaticPadTemplate sink_template = GST_STATIC_PAD_TEMPLATE (
    "sink", GST_PAD_SINK, GST_PAD_ALWAYS,
    GST_STATIC_CAPS (GST_VIDEO_CAPS_MAKE ("{ I420, NV12, NV21, RGB, BGRx, RGBx }")));

static GstStaticPadTemplate src_template = GST_STATIC_PAD_TEMPLATE (
    "src", GST_PAD_SRC, GST_PAD_ALWAYS,
    GST_STATIC_CAPS (GST_VIDEO_CAPS_MAKE ("{ I420, NV12, NV21, RGB, BGRx, RGBx }")));

/* G_DEFINE_TYPE 展开后注册 get_type()，父类型为 GstVideoFilter（即 GstBaseTransform 子类） */
G_DEFINE_TYPE (GstMyFilter, gst_my_filter, GST_TYPE_VIDEO_FILTER);

static void gst_my_filter_set_property (GObject * object, guint prop_id,
    const GValue * value, GParamSpec * pspec);
static void gst_my_filter_get_property (GObject * object, guint prop_id,
    GValue * value, GParamSpec * pspec);

static gboolean gst_my_filter_set_caps (GstBaseTransform * trans,
    GstCaps * incaps, GstCaps * outcaps);
static gboolean gst_my_filter_start (GstBaseTransform * trans);
static gboolean gst_my_filter_stop (GstBaseTransform * trans);
static GstFlowReturn gst_my_filter_transform_frame (GstVideoFilter * filter,
    GstVideoFrame * in_frame, GstVideoFrame * out_frame);

/* ========== GObject：属性（Property）=========================================
 * 属性通过 g_object_class_install_property 注册，供 gst-launch、应用层
 * g_object_set 或 GUI 绑定。嵌入式中常用于曝光、降噪开关、ROI 等。
 * ========================================================================== */

static void
gst_my_filter_class_init (GstMyFilterClass * klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GstElementClass *element_class = GST_ELEMENT_CLASS (klass);
  GstBaseTransformClass *btrans_class = GST_BASE_TRANSFORM_CLASS (klass);
  GstVideoFilterClass *vfilter_class = GST_VIDEO_FILTER_CLASS (klass);
  GstPadTemplate *sink_tmpl, *src_tmpl;

  gobject_class->set_property = gst_my_filter_set_property;
  gobject_class->get_property = gst_my_filter_get_property;

  /* 参数：名称，nick，blurb，最小/最大/默认，读写标志 */
  g_object_class_install_property (gobject_class, PROP_GAIN,
      g_param_spec_int ("gain", "Gain",
          "示例：对 Y 平面做加法偏移（裁剪到合法范围），演示属性驱动算法",
          -128, 128, 0,
          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  gst_element_class_set_static_metadata (element_class,
      "My video filter template",
      "Filter/Effect/Video",
      "基于 GstVideoFilter 的嵌入式参考模板（含 caps / 帧映射说明）",
      "Template <embedded@example.com>");

  sink_tmpl = gst_static_pad_template_get (&sink_template);
  src_tmpl = gst_static_pad_template_get (&src_template);
  gst_element_class_add_pad_template (element_class, sink_tmpl);
  gst_element_class_add_pad_template (element_class, src_tmpl);

  /*
   * GstPad 模板要点（中文）：
   * - sink pad：数据流入方向，链路上游对接 peer 的 src。
   * - src pad：数据流出，下游 element 的 sink 与之协商 caps。
   * - GST_PAD_ALWAYS：始终存在；亦可 GST_PAD_SOMETIMES 用于动态 pad（如 demuxer）。
   * - caps 可用 gst_caps_from_string 构建复杂结构；此处用 GST_VIDEO_CAPS_MAKE 简写。
   * - 若需指定宽高范围，可改为 "video/x-raw, width=(int)[1,1920], height=(int)[1,1080], ..."
   */

  GST_DEBUG_CATEGORY_INIT (gst_my_filter_debug, "myfilter", 0,
      "myfilter 模板调试分类（GST_DEBUG=myfilter:5）");

  /* GstBaseTransform：协商与生命周期 */
  btrans_class->set_caps = GST_DEBUG_FUNCPTR (gst_my_filter_set_caps);
  btrans_class->start = GST_DEBUG_FUNCPTR (gst_my_filter_start);
  btrans_class->stop = GST_DEBUG_FUNCPTR (gst_my_filter_stop);

  /* 视频帧级回调：已 map 好 GstVideoFrame，适合平面/打包格式统一处理 */
  vfilter_class->transform_frame =
      GST_DEBUG_FUNCPTR (gst_my_filter_transform_frame);

  /* passthrough=FALSE：始终分配新输出 buffer（filter 有独立输出） */
  gst_base_transform_set_in_place (btrans_class, FALSE);

  /* 若输入输出 caps 始终相同，可设 same_caps=TRUE 略过部分拷贝路径 */
  gst_base_transform_set_passthrough (btrans_class, FALSE);
}

static void
gst_my_filter_init (GstMyFilter * self)
{
  self->resource_ready = FALSE;
  self->gain = 0;
  gst_video_info_init (&self->vinfo_in);
  gst_video_info_init (&self->vinfo_out);
}

static void
gst_my_filter_set_property (GObject * object, guint prop_id,
    const GValue * value, GParamSpec * pspec)
{
  GstMyFilter *self = GST_MY_FILTER (object);

  switch (prop_id) {
    case PROP_GAIN:
      self->gain = g_value_get_int (value);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
  }
}

static void
gst_my_filter_get_property (GObject * object, guint prop_id,
    GValue * value, GParamSpec * pspec)
{
  GstMyFilter *self = GST_MY_FILTER (object);

  switch (prop_id) {
    case PROP_GAIN:
      g_value_set_int (value, self->gain);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
  }
}

/* ========== set_caps：格式协商 =============================================
 * 当上游 sink 与下游对 caps 达成一致时调用。应解析 GstVideoInfo，
 * 校验是否支持、配置 stride/对齐、记录分辨率供 DMA buffer 大小校验等。
 *
 * 注意：GstBaseTransform 默认会尝试让 outcaps 与 incaps 兼容；
 * 若需改变分辨率或像素格式，需实现 transform_caps / fixate_caps。
 * ========================================================================== */

static gboolean
gst_my_filter_set_caps (GstBaseTransform * trans, GstCaps * incaps,
    GstCaps * outcaps)
{
  GstMyFilter *self = GST_MY_FILTER (trans);

  if (!gst_video_info_from_caps (&self->vinfo_in, incaps)) {
    GST_ERROR_OBJECT (self, "无法从 sink caps 解析 GstVideoInfo");
    return FALSE;
  }
  if (!gst_video_info_from_caps (&self->vinfo_out, outcaps)) {
    GST_ERROR_OBJECT (self, "无法从 src caps 解析 GstVideoInfo");
    return FALSE;
  }

  /* 本模板假设 in/out 格式一致；若不同，应分别校验并可在此处准备转换表 */
  if (GST_VIDEO_INFO_FORMAT (&self->vinfo_in) !=
      GST_VIDEO_INFO_FORMAT (&self->vinfo_out)) {
    GST_WARNING_OBJECT (self, "输入输出像素格式不一致，请实现完整转换或限制 caps");
  }

  GST_INFO_OBJECT (self,
      "协商 caps: %dx%d, format=%s",
      GST_VIDEO_INFO_WIDTH (&self->vinfo_in),
      GST_VIDEO_INFO_HEIGHT (&self->vinfo_in),
      gst_video_format_to_string (GST_VIDEO_INFO_FORMAT (&self->vinfo_in)));

  return TRUE;
}

static gboolean
gst_my_filter_start (GstBaseTransform * trans)
{
  GstMyFilter *self = GST_MY_FILTER (trans);

  /* 打开设备、映射寄存器、申请 ion/dma-buf 池等应在此完成，避免在 transform 里做重操作 */
  self->resource_ready = TRUE;
  GST_DEBUG_OBJECT (self, "start: 资源就绪");

  /*
   * DMA-BUF / 嵌入式提示（注释）：
   * - Linux 上零拷贝常通过 dma-buf fd 在 V4L2、DRM、GPU、ISP 之间共享。
   * - GStreamer 侧可能见到 GST_CAPS_FEATURE_MEMORY_DMABUF 或 GstDmaBufAllocator
   *   分配的 GstMemory；导入可用 gst_buffer_append_memory + dmabuf fd。
   * - 若硬件要求物理连续内存，需使用专用 allocator（如 ion、drm dumb、
   *   libgstallocators-1.0 等），并在 caps 上声明支持的 memory: 特性。
   * - transform_frame 里若需 CPU 访问 dmabuf，通常仍要 mmap 或导入为 GL/EGLImage；
   *   纯 dmabuf 路径应尽量让下游直接使用 GstBuffer，避免多余 memcpy。
   */

  return TRUE;
}

static gboolean
gst_my_filter_stop (GstBaseTransform * trans)
{
  GstMyFilter *self = GST_MY_FILTER (trans);

  self->resource_ready = FALSE;
  GST_DEBUG_OBJECT (self, "stop: 释放外部资源（此处为占位）");

  return TRUE;
}

/* 简单 Y 平面调整示例：仅演示 I420 一条路径，其余格式原样 memcpy */
static void
apply_gain_i420 (GstVideoFrame * in_frame, GstVideoFrame * out_frame, gint gain)
{
  guint i, j;
  guint8 *y_in, *y_out;
  gint stride_in, stride_out, width, height;

  width = GST_VIDEO_FRAME_WIDTH (in_frame);
  height = GST_VIDEO_FRAME_HEIGHT (in_frame);
  stride_in = GST_VIDEO_FRAME_PLANE_STRIDE (in_frame, 0);
  stride_out = GST_VIDEO_FRAME_PLANE_STRIDE (out_frame, 0);
  y_in = GST_VIDEO_FRAME_PLANE_DATA (in_frame, 0);
  y_out = GST_VIDEO_FRAME_PLANE_DATA (out_frame, 0);

  for (j = 0; j < height; j++) {
    guint8 *row_in = y_in + j * stride_in;
    guint8 *row_out = y_out + j * stride_out;
    for (i = 0; i < width; i++) {
      gint v = (gint) row_in[i] + gain;
      if (v < 0)
        v = 0;
      if (v > 255)
        v = 255;
      row_out[i] = (guint8) v;
    }
  }

  /* UV 平面直接拷贝（模板简化） */
  memcpy (GST_VIDEO_FRAME_PLANE_DATA (out_frame, 1),
      GST_VIDEO_FRAME_PLANE_DATA (in_frame, 1),
      GST_VIDEO_FRAME_PLANE_STRIDE (in_frame, 1) *
          GST_VIDEO_FRAME_COMP_HEIGHT (in_frame, 1));
  memcpy (GST_VIDEO_FRAME_PLANE_DATA (out_frame, 2),
      GST_VIDEO_FRAME_PLANE_DATA (in_frame, 2),
      GST_VIDEO_FRAME_PLANE_STRIDE (in_frame, 2) *
          GST_VIDEO_FRAME_COMP_HEIGHT (in_frame, 2));
}

/* ========== transform_frame：逐帧处理 =======================================
 * GstVideoFilter 在内部已完成 buffer 分配与 gst_video_frame_map。
 * 此处应只做算法；避免每帧 g_malloc、避免阻塞式 ioctl。
 *
 * 零拷贝 / 映射要点（GstVideoFrame + GstMapInfo）：
 * - gst_video_frame_map(frame, flags, NULL) 会把底层 GstMemory 映射到 CPU 可视指针。
 * - GstMapInfo 包含 data、size、stride、maxsize；多平面用 GST_VIDEO_FRAME_PLANE_DATA。
 * - GST_MAP_READ / GST_MAP_WRITE / GST_MAP_READWRITE 声明访问语义，驱动/allocator
 *   可据此决定是否 cache flush 或 mmap。
 * - 若仅需硬件句柄，可用 gst_buffer_get_memory + gst_memory_map 查 GstMapFlags，
 *   或走 GstGL / NvBuf 等专用 API，而不是强制读回 CPU。
 * - 嵌入式性能：优先对齐宽度到硬件要求（如 16/32/64），关注 stride >= width，
 *   处理时应用 stride 而非 width，避免行撕裂。
 * ========================================================================== */

static GstFlowReturn
gst_my_filter_transform_frame (GstVideoFilter * filter, GstVideoFrame * in_frame,
    GstVideoFrame * out_frame)
{
  GstMyFilter *self = GST_MY_FILTER (filter);
  GstVideoFormat fmt;

  if (!self->resource_ready)
    GST_WARNING_OBJECT (self, "transform_frame 在 start 前被调用（异常）");

  fmt = GST_VIDEO_FRAME_FORMAT (in_frame);

  if (fmt == GST_VIDEO_FORMAT_I420) {
    apply_gain_i420 (in_frame, out_frame, self->gain);
  } else {
    /* 通用回退：逐行拷贝，尊重 stride（比 gst_buffer_copy 更直观展示平面布局） */
    guint c, n_planes = gst_video_info_n_planes (&in_frame->info);

    for (c = 0; c < n_planes; c++) {
      guint8 *s = GST_VIDEO_FRAME_PLANE_DATA (in_frame, c);
      guint8 *d = GST_VIDEO_FRAME_PLANE_DATA (out_frame, c);
      guint row_stride = GST_VIDEO_FRAME_PLANE_STRIDE (in_frame, c);
      guint out_stride = GST_VIDEO_FRAME_PLANE_STRIDE (out_frame, c);
      guint rows = GST_VIDEO_FRAME_COMP_HEIGHT (in_frame, c);
      guint w = GST_VIDEO_FRAME_COMP_WIDTH (in_frame, c);
      guint row;

      for (row = 0; row < rows; row++)
        memcpy (d + row * out_stride, s + row * row_stride, w);
    }
  }

  return GST_FLOW_OK;
}

/*
 * ======================================================================
 * 类层次与回调选择（GstBaseTransform 家族，中文摘要）
 * ======================================================================
 *
 * GstElement
 *   └── GstBaseTransform   … 提供 sink/src、协商、buffer 分配策略
 *         └── GstVideoFilter … 在 transform 前后自动 gst_video_frame_map
 *
 * - GstBaseTransform::transform(GstBuffer *in, GstBuffer *out)
 *   通用字节级拷贝/处理；若自行 map 视频，需手动调用 gst_video_frame_map。
 *
 * - GstBaseTransform::transform_ip(GstBuffer *buf)
 *   原地处理；需 gst_base_transform_set_in_place(..., TRUE)，且格式允许原地写。
 *
 * - GstVideoFilter::transform_frame(GstVideoFrame *in, GstVideoFrame *out)
 *   本模板采用：已解析平面、stride、格式，最适合嵌入式视频算法骨架。
 *
 * 若需修改分辨率 / 像素格式，通常还需实现（示意，非本文件代码）：
 *   - transform_caps()：描述本 element 如何将上游 caps 映射为下游可选 caps；
 *   - fixate_caps()：在多种候选中敲定具体 width/height/framerate。
 *
 * 协商顺序简述：下游查询上游 caps → 交集 → fixate → set_caps 确认 →
 * 之后每帧进入 transform_frame。DMA-BUF 路径下 caps 的 features 与 memory
 * 类型必须与 allocator、驱动导出能力一致，否则会在 gst_buffer_* 阶段失败。
 * ======================================================================
 */

/* -------------------------------------------------------------------------- */
/* 插件入口：将元素类型注册到 GStreamer 插件注册表                             */
/* 动态加载时 .so 需导出 gst_plugin_* 符号，由 GST_PLUGIN_DEFINE 生成        */
/* -------------------------------------------------------------------------- */

static gboolean
plugin_init (GstPlugin * plugin)
{
  /* 注册元素工厂；TRUE 表示该类型可被 gst_element_factory_make 创建 */
  return gst_element_register (plugin, "myfilter", GST_RANK_NONE, GST_TYPE_MY_FILTER);
}

/* 版本、包名、许可字符串、包名、origin（与 pkg-config 元数据对应） */
GST_PLUGIN_DEFINE (GST_VERSION_MAJOR, GST_VERSION_MINOR, myfilter,
    "嵌入式参考：GstVideoFilter / GstBaseTransform 模板", plugin_init,
    PACKAGE_VERSION, GST_LICENSE_UNKNOWN, PACKAGE_NAME, GST_PACKAGE_ORIGIN)

/*
 * ======================================================================
 * 附录：嵌入式开发检查清单（中文）
 * ======================================================================
 *
 * 1) Caps 与内存特性
 *    - 明确支持的视频格式与分辨率范围，在 static pad caps 中写清。
 *    - 若使用 dmabuf / phys memory，用 gst_caps_set_features 添加对应 feature，
 *      并在 chain/transform 中拒绝无法处理的 buffer。
 *
 * 2) 线程与锁
 *    - BaseTransform 可能在流线程调用 transform；set_property 在应用线程。
 *    - 对 gain 等属性若与 transform 共享，需 GST_OBJECT_LOCK(self) 或使用原子类型。
 *
 * 3) 错误处理
 *    - 返回 GST_FLOW_ERROR 前用 GST_ELEMENT_ERROR 上报 domain/code，便于调试。
 *
 * 4) 调试
 *    - 已注册 GST_DEBUG_CATEGORY_INIT（环境变量 GST_DEBUG=myfilter:5）。
 *
 * 5) 与硬件节点对接
 *    - 可在 transform_frame 仅提交 fd + 偏移到加速器，避免 CPU 全帧触摸；
 *      此时仍要实现 set_caps 以匹配硬件对齐要求。
 *
 * ======================================================================
 * 可选：手动演示 GstMapInfo（非 VideoFilter 自动 map 路径）
 * ======================================================================
 *
 *   GstMapInfo minfo;
 *   if (gst_buffer_map (buf, &minfo, GST_MAP_READ)) {
 *       guint8 *ptr = minfo.data;
 *       gsize len = minfo.size;
 *       ... 处理 ptr（注意 minfo.stride 对视频不一定等价于视频 stride）...
 *       gst_buffer_unmap (buf, &minfo);
 *   }
 *
 * 视频格式请优先使用 gst_video_frame_map / GstVideoFrame，以正确处理多平面与 stride。
 */
