# Log 分析技巧

内核与用户态日志是音频问题定位的重要依据。本文说明如何过滤、打开动态调试、解读 DAPM/PCM/I2C 相关输出，并给出简易采集脚本思路。

## dmesg 过滤音频日志

启动与运行时，声卡注册、ASoC、Codec 驱动多通过 `pr_info`、`dev_info` 打印。

**常用过滤**

```bash
dmesg | grep -iE 'snd|asoc|soc-audio|wm89|es83|rt56|codec'
dmesg -w | grep -i asoc
journalctl -k -b | grep -i snd_soc
```

将 `wm89` 等替换为项目 Codec 驱动名或芯片前缀。关注 **probe 成功/失败**、`deferred probe`、`Failed`、`error`、`-EINVAL` 等关键字。

## 正常 probe 与异常对比

**较正常的模式（示意）**

- 出现 `ASoC` machine 名称注册、`codec`、`platform`、`dai link` 绑定成功。
- `registered pcm`、`control` 创建无报错。
- 无重复 `probe defer` 循环。

**异常模式**

- 连续多次 `deferred`：跟踪提示的依赖（regulator、clock）。
- 一次性 `-ENODEV` / I2C `-6`：通信或地址问题。
- `snd_soc_*` 报错 `no codec` / `dai link` 名字不匹配：设备树或 `snd_soc_card` 定义错误。

建议保留一份「良品」完整 `dmesg` 作 diff 心理基准。

## dynamic_debug 开启 ALSA/ASoC 详细日志

内核需开启 `CONFIG_DYNAMIC_DEBUG`。通过 debugfs 按文件或函数打开打印。

```bash
# 按源文件（路径以实际内核源码树为准，运行时见 /sys/kernel/debug/dynamic_debug/control 说明）
echo 'file sound/soc/soc-core.c +p' > /sys/kernel/debug/dynamic_debug/control
echo 'file sound/soc/codecs/wm8960.c +p' > /sys/kernel/debug/dynamic_debug/control
```

也可用 `modprobe` 参数：`dyndbg=+p` 对指定模块。开启后 `dmesg` 会明显增加 DAPM、DAI 配置细节，用完记得关闭以免日志洪水。

```bash
echo 'file sound/soc/soc-core.c -p' > /sys/kernel/debug/dynamic_debug/control
```

## DAPM 事件日志

当打开 `dynamic_debug` 或驱动自带 `dev_dbg` 时，可见 widget **power up/down** 顺序。分析要点：

- 播放某一路径时，输出端（`SPK`、`HP`）与中间 `PGA`、`DAC` 是否按预期依次 `On`。
- 若某 widget 始终不 `Power On`，向上追溯未连接的 `route` 或 `mux` 选中项。

结合 debugfs：

```bash
grep -E 'On|Off' /sys/kernel/debug/asoc/*/dapm/widgets
```

## I2C 通信日志

若 Codec 驱动在读写寄存器时打印错误：

- `-EREMOTEIO`、`-110` 超时：接线、上拉、时钟速率过高。
- 部分驱动可临时增加 `dev_dbg` 打印 `reg`/`val`，或通过 **ftrace** `i2c_transfer` 观察调用频率与返回值。

不要在生产配置中长期打开全量 I2C 日志，以免性能与存储问题。

## PCM 状态追踪

理想调用顺序（简化）：`open` → `hw_params` → `prepare` → `trigger(START)` → 传输 → `trigger(STOP)` → `hw_free` → `close`。

**日志中关注**

- `hw_params` 失败：格式、速率、通道数不被硬件接受。
- `prepare` 后无数据：`start_threshold`、应用未写入等。
- `trigger` 重复或顺序乱：某些定制驱动或 bug。

可配合 **ftrace** `snd_pcm_*` 过滤，见工具文档。

## ftrace 追踪 ASoC 函数

在 `tracing` 下将 `function_graph` 与 `snd_soc_*`、`soc_pcm_*` 等符号加入 filter（需未被 inline 且编译进内核）。用于确认 **DAPM 同步**、**bias level** 变更时机是否与 PCM 一致。

## 性能：xrun 与 buffer

**underrun**：播放端供数不足，PCM 状态可能打印 `underrun` 或应用层报错。

**overrun**：录音端未及时取走数据。

```bash
dmesg | grep -iE 'xrun|underrun|overrun'
```

分析时记录当时 CPU 负载、其他实时任务、USB 带宽、buffer 配置（`buffer_size`/`period_size`）。

## 日志采集脚本示例

复现时收集环境（需 root 可调路径）：

```bash
#!/bin/bash
OUT=/tmp/audio_debug_$(date +%Y%m%d_%H%M%S)
mkdir -p "$OUT"
dmesg > "$OUT/dmesg.txt"
cat /proc/asound/cards > "$OUT/cards.txt" 2>/dev/null
cat /proc/asound/pcm > "$OUT/pcm.txt" 2>/dev/null
amixer -c 0 contents > "$OUT/amixer_contents.txt" 2>/dev/null
cp /sys/kernel/debug/asoc/*/dapm/widgets "$OUT/dapm_widgets.txt" 2>/dev/null
echo "Saved to $OUT"
```

可在复现前后各执行一次，diff 对比 `amixer` 与 `dapm`。

---

**小结**：dmesg 定域，dynamic_debug 看 ASoC，DAPM/PCM 序列看路由与时序，xrun 看性能；结合操作时间点分析，勿孤立看单行。
