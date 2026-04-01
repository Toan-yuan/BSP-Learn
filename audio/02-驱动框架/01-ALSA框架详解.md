# ALSA 框架详解

## 1. 发展历史：从 OSS 到 ALSA

早期 Linux 音频依赖 **OSS（Open Sound System）**，接口以 `/dev/dsp`、`/dev/mixer` 为主，内核与用户空间耦合紧、多声道与低延迟能力弱，且难以支持多声卡与专业设备。**ALSA（Advanced Linux Sound Architecture）** 在 2.5/2.6 时代逐步取代 OSS，提供统一字符设备模型、`/proc/asound` 调试视图、以及可扩展的 PCM/Control 子系统。OSS 仍可通过 `snd-pcm-oss` 等兼容层映射到 ALSA，但新驱动与应用程序均以 ALSA 为首选。

## 2. 整体架构

```
用户空间: aplay/arecord/amixer → alsa-lib (libasound) → ioctl/mmap 打开 /dev/snd/*
内核空间: ALSA Core (sound/core/*) → 具体声卡驱动 (sound/pci/*, sound/soc/*, ...)
硬件:     DMA 引擎、Codec、I2S/PDM 等
```

**alsa-lib** 封装设备枚举、参数协商、缓冲与时间戳；**内核 ALSA Core** 负责 `snd_card` 生命周期、PCM/Control 设备节点、与用户空间的 ring buffer 协议；驱动实现硬件侧的 `snd_pcm_ops`、`snd_kcontrol` 等回调。

## 3. 核心设备类型

| 类型 | 说明 |
|------|------|
| **snd_card** | 逻辑声卡根对象，挂接 PCM、control、timer、raw MIDI 等子设备 |
| **PCM Device** | 播放（capture/playback 分设备号）、缓冲、格式与速率 |
| **Control** | 音量、开关、枚举等 mixer 控件 |
| **MIDI** | Raw MIDI / Sequencer（部分嵌入式裁剪） |
| **Timer** | 同步与调度（专业音频场景） |

**MIDI** 与 **Timer** 在桌面/音乐制作场景更常见：Raw MIDI 对应 `/dev/snd/midi*` 或 sequencer 接口；Timer 为 MIDI 时钟与节拍同步提供内核侧支持。多数 **嵌入式 Linux** 裁剪掉 MIDI/Timer 设备以减小镜像，仅保留 PCM 与 Control；若 `cat /proc/asound/devices` 未见 `midi` 或 `timer` 属正常裁剪结果。

## 4. 设备节点与 /proc

常见节点（编号因卡/设备而异）：

- `/dev/snd/pcmC0D0p`：卡 0、设备 0、**playback**
- `/dev/snd/pcmC0D0c`：同卡同设备 **capture**
- `/dev/snd/controlC0`：卡 0 的 control 设备

**`/proc/asound/`** 示例：

```bash
cat /proc/asound/cards
cat /proc/asound/pcm
cat /proc/asound/card0/pcm0p/sub0/hw_params
cat /proc/asound/card0/pcm0p/sub0/sw_params
```

## 5. snd_card 注册与管理

驱动通常在 `probe` 中创建并注册声卡：

```c
/* 典型骨架（节选，需配合错误处理与资源释放） */
struct snd_card *card;
struct mychip *chip;
int err;

err = snd_card_new(&pdev->dev, index, id, THIS_MODULE, sizeof(*chip), &card);
if (err < 0)
    return err;
chip = card->private_data;

strscpy(card->driver, "mydrv", sizeof(card->driver));
strscpy(card->shortname, "My Audio", sizeof(card->shortname));
/* 注册 PCM、control 等子设备 ... */

err = snd_card_register(card);
if (err < 0) {
    snd_card_free(card);
    return err;
}
```

- **`snd_card_new`**：分配 `struct snd_card`，可附带 `private_data`。
- **`snd_card_register`**：创建 sysfs、设备节点，使声卡对用户空间可见。

## 6. PCM 子系统：snd_pcm_new 与 snd_pcm_ops

创建 PCM 实例时，驱动调用 **`snd_pcm_new`** 指定卡内 PCM 索引、播放/捕获是否存在，并得到 `struct snd_pcm *`。随后用 **`snd_pcm_set_ops`** 按流方向绑定 `snd_pcm_ops`。子设备号由核心分配，最终在用户空间体现为 `pcmC0D0p` 等节点。

```c
static const struct snd_pcm_ops my_pcm_ops = {
    .open      = my_pcm_open,
    .close     = my_pcm_close,
    .ioctl     = snd_pcm_ioctl, /* 或自定义 */
    .hw_params = my_hw_params,
    .hw_free   = my_hw_free,
    .prepare   = my_prepare,
    .trigger   = my_trigger,
    .pointer   = my_pointer,
};

/* 创建 PCM 设备（playback/capture 可各一或合并） */
snd_pcm_new(card, "My PCM", 0, playback, capture, &pcm);
snd_pcm_set_ops(pcm, SNDRV_PCM_STREAM_PLAYBACK, &my_pcm_ops);
```

各回调要点：

- **open/close**：每流打开时初始化/释放每流上下文。
- **hw_params**：根据用户请求的格式、通道、速率配置硬件与 DMA。
- **prepare**：在 start 前最后准备（清 FIFO、设 DMA 基址等）。
- **trigger**：`START/STOP/PAUSE_RELEASE` 等控制硬件运行。
- **pointer**：返回当前 DMA 硬件指针（frame 单位），供 ALSA 计算可用空间与 xrun。

## 7. PCM 硬件能力：snd_pcm_hardware

```c
static const struct snd_pcm_hardware my_pcm_hw = {
    .info = SNDRV_PCM_INFO_MMAP |
            SNDRV_PCM_INFO_INTERLEAVED |
            SNDRV_PCM_INFO_BLOCK_TRANSFER,
    .formats          = SNDRV_PCM_FMTBIT_S16_LE |
                        SNDRV_PCM_FMTBIT_S24_LE,
    .rates            = SNDRV_PCM_RATE_48000 | SNDRV_PCM_RATE_44100,
    .rate_min         = 44100,
    .rate_max         = 48000,
    .channels_min     = 2,
    .channels_max     = 2,
    .buffer_bytes_max = 256 * 1024,
    .period_bytes_min = 256,
    .period_bytes_max = 32 * 1024,
    .periods_min      = 2,
    .periods_max      = 32,
};
```

- **period**：硬件中断或一次 DMA 块对应的帧数；**buffer** 含多个 period。
- **frame**：`channels × sample` 的一帧；字节数与 `format`、`channels` 相关。

## 8. 缓冲区：Ring Buffer、DMA 与 MMAP

ALSA 在内核与用户空间之间维护 **ring buffer**：用户 `write`/`read` 或 **mmap** 数据区，驱动在 **pointer** 中报告硬件消费/生产位置。DMA 通常通过 `dma_alloc_coherent` 或 `snd_dma_alloc_pages` 分配，在 `hw_params` 中根据 `period_size` 配置。`SNDRV_PCM_INFO_MMAP` 表示支持 mmap 加速。

## 9. Control 子系统

```c
static const struct snd_kcontrol_new my_vol_control = {
    .iface  = SNDRV_CTL_ELEM_IFACE_MIXER,
    .name   = "Master Playback Volume",
    .access = SNDRV_CTL_ELEM_ACCESS_READWRITE,
    .info   = my_vol_info,   /* 类型、范围、通道数 */
    .get    = my_vol_get,
    .put    = my_vol_put,
};

snd_ctl_add(card, snd_ctl_new1(&my_vol_control, chip));
```

**info** 声明整数/枚举等；**get/put** 与硬件寄存器或软件状态同步。

## 10. 用户空间工具与调试

```bash
# 播放 / 录音 WAV
aplay -l
aplay -D plughw:0,0 test.wav
arecord -f cd -d 5 cap.wav

# Mixer
amixer -c0 scontrols
amixer -c0 set Master 80%

# 保存/恢复 alsastore
alsactl store
alsactl restore
```

结合 **`/proc/asound/`** 可查看卡列表、PCM 流状态、当前 hw/sw_params，是排查格式不支持、缓冲过小、xrun 的首选。

### 10.1 常用诊断命令补充

```bash
# 列出 PCM 与 ctl 设备
ls -l /dev/snd/

# 查看当前声卡与 PCM 子设备
aplay -L
arecord -L

# 以详细模式播放（便于对照驱动日志）
aplay -v -D hw:0,0 file.wav
```

若 **`hw_params`** 协商失败，多为 `snd_pcm_hardware` 中 `rates`/`formats`/`channels_*` 与请求不匹配；若运行中出现 **underrun/overrun（xrun）**，需检查应用缓冲、`period` 大小与中断频率，以及 `pointer` 是否单调、是否与 DMA 实际一致。

### 10.2 与 OSS 的差异（驱动视角）

OSS 的 `ioctl` 模型较固定；ALSA 将 **能力描述**（`snd_pcm_hardware`）、**运行时参数**（`snd_pcm_runtime`）与 **操作表**（`snd_pcm_ops`）分离，便于同一驱动支持多种采样率、格式和多缓冲布局。迁移时需注意：设备节点从单一 `/dev/dsp` 变为按卡/设备/流区分的 `pcmC*D*p/c`，应用层应使用 alsa-lib 而非硬编码设备路径。

---

**小结**：ALSA 以 `snd_card` 为根，通过 PCM 的 `snd_pcm_ops` 与 Control 的 `snd_kcontrol` 将硬件能力暴露为 `/dev/snd/*` 与标准 ioctl/mmap 语义；理解 period/buffer/pointer 与 DMA 的关系是编写稳定音频驱动的核心；`/proc/asound` 与 `aplay -v` 是验证协商结果与缓冲行为的一线工具。
