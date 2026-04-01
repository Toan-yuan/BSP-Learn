# 多通道音频与 TDM

多通道音频在嵌入式中几乎总与 **TDM 或类 TDM 帧结构** 相伴：本章从 **物理时隙** 到 **ASoC `set_tdm_slot`**、再到 **用户态 `arecord -c N`** 串起全链路，并讨论 **多 Codec 共享总线**、**麦克风阵列**、**Codec 级联** 与 **交错/平面缓冲**。阅读时可手边备 **SoC 与 Codec 时序图**，将文中 **slot、mask、DSP 模式** 与示波器波形一一对照。

## 1. TDM（时分复用）原理

**I2S 经典立体声** 仅使用 **左/右** 两个时隙；当同一条串行总线上需要传输 **多于 2 路** PCM 数据（多路麦克风、多路 DAC 或级联器件）时，常采用 **TDM**：在 **同一 BCLK/LRCK（或 FSYNC）帧** 内划分多个 **Slot**，每个 Slot 承载一路 **固定宽度** 的串行数据，设备通过 **Slot 掩码** 选择收发哪些时隙。总线上 **同一时刻仅有一组数据线驱动有效电平**（半双工或分时全双工依硬件而定），因此 **从设备数量** 与 **走线拓扑** 需在硬件设计阶段 **按负载电容与建立保持时间** 预算。

```text
     |<-------- 1 帧 (1 FS 周期) -------->|
Slot: [0] [1] [2] [3] ... [N-1]
      ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
      同一 LRCK 边沿界定帧起始；每 Slot 含 slot_width 个 BCLK
```

---

## 2. TDM Slot：宽度、数量与映射

- **Slot 数量（slots）**：每帧内时隙个数，如 4、8、16。
- **Slot 宽度（slot_width）**：每个时隙包含的 **BCLK 周期数**，常见 16/24/32。
- **tx_mask / rx_mask**：位掩码指示 **本 DAI 在发送/接收时占用哪些 Slot**（具体语义依 SoC 驱动，常见为 bit0 对应 slot0）。

帧内 **总 BCLK 数** 与采样率、slot 配置共同约束 **可支持通道数**。例如每帧 8 slot × 32 bit，BCLK 频率显著高于同采样率下立体声 I2S。

**BCLK 与帧长的关系（概念公式）**：在 TDM 模式下，常近似满足：**位时钟频率 ≈ 采样率 × 每帧 Slot 数 × 每 Slot 占用 BCLK 周期数**。其中采样率即 **帧率**，每 Slot 周期数对应 **slot_width** 及硬件是否插入 **padding**。具体以 SoC 参考手册 **时钟树章节** 为准；某些控制器在 **MCLK 整数倍** 约束下可选采样率组合有限，需在 **`hw_params`** 里做 **合法率表** 校验。

**Slot 与通道的映射**：在 **交错 PCM** 语义下，用户空间 **channel 0** 通常对应 **最低编号的活跃 slot**（在 mask 置位的集合中按升序），但 **Codec 数字接口** 可能对 slot 做 **硬件重排**；联调时务必对照 **芯片“TDM Channel Map”寄存器**。

---

## 3. `set_tdm_slot` 回调

ASoC 通过 `snd_soc_dai_ops.set_tdm_slot` 将用户空间/机器驱动协商结果下发到 **CPU DAI** 与 **Codec DAI**（若支持）：

```c
/* 驱动侧常包装为 helper 调用 */
int snd_soc_dai_set_tdm_slot(struct snd_soc_dai *dai,
                             unsigned int tx_mask, unsigned int rx_mask,
                             int slots, int slot_width);
```

典型 **`hw_params`** 中根据通道数构造 mask（示例：使用前 4 个 slot，TX/RX 对称）：

```c
static int tdm_hw_params(struct snd_pcm_substream *substream,
                         struct snd_pcm_hw_params *params)
{
    struct snd_soc_pcm_runtime *rtd = substream->private_data;
    int slots = 8;
    int slot_width = 32;
    unsigned int ch = params_channels(params);
    unsigned int mask = (1u << ch) - 1; /* ch<=32 时 */
    int ret;

    if (ch > slots)
        return -EINVAL;

    ret = snd_soc_dai_set_tdm_slot(rtd->cpu_dai, mask, mask, slots, slot_width);
    if (ret)
        return ret;
    ret = snd_soc_dai_set_tdm_slot(rtd->codec_dai, mask, mask, slots, slot_width);
    return ret;
}
```

实际产品中 **mask 布局** 需严格按 **数据手册**（SoC 与 Codec）对齐，错误 mask 会导致 **通道错位、噪声或仅前两路有效**。

**非对称 TX/RX 示例**：电话场景可能 **上行两路、下行一路**，则 `tx_mask` 与 `rx_mask` **不必相同**；ASoC 分别在 **playback/capture** 子流的 `hw_params` 中设置对应 DAI，避免 **播放改录音掩码** 的副作用。

```c
/* 播放 2ch 占用 slot0-1，录音 1ch 仅 slot0 —— 示意 */
if (substream->stream == SNDRV_PCM_STREAM_PLAYBACK)
    ret = snd_soc_dai_set_tdm_slot(cpu_dai, 0x3, 0x3, 8, 32);
else
    ret = snd_soc_dai_set_tdm_slot(cpu_dai, 0x1, 0x1, 8, 32);
```

---

## 4. 多 Codec 共享 TDM 总线

一条 **TDM 线** 上可挂 **多个从设备**，各自 **监听不同 Slot**：

```mermaid
flowchart LR
    SOC[SoC TDM Master] -->|BCLK FS DATA| CODEC_A[Codec A Slot0-1]
    SOC -->|同线| CODEC_B[Codec B Slot2-3]
```

配置要点：**CPU 侧** 打开足够 slots；**各 Codec DAI** 设置 **互不重叠** 的 `rx_mask`/`tx_mask`；**板级路由** 仍为每条通路注册 DAPM。注意 **电气负载** 与 **时序**（走线等长、端接）。

---

## 5. I2S 多通道扩展（4ch / 8ch）

部分 SoC 的 “I2S” 控制器在寄存器层面支持 **4/8 通道模式**，本质仍是 **TDM 类帧结构**，只是命名沿用 I2S。需在 **Machine `dai_fmt`** 中选用 **`DSP_A`/`DSP_B`** 等合适格式，并在 Codec 侧选择 **TDM/DSP** 模式寄存器，使 **边沿对齐与延迟** 一致。

**I2S Philips 与 DSP 模式的相位差异**：经典 I2S 下 **MSB 在 BCLK 第二沿后延迟 1bit**；DSP 模式常 **无此 1bit 延迟** 或 **FSYNC 脉宽定义不同**。多通道下 **任一侧理解错误** 都会导致 **整帧错位**，表现为 **所有通道像“搅在一起”**。示波器上对比 **FS 边沿与首个数据 bit** 是首选手段。

```text
I2S vs DSP（示意，非比例）:
I2S:   FS ____/~~~~\____  数据相对 FS 有固定 bit 延迟
DSP:   FS 窄脉冲或长帧同步，数据紧贴协议定义边沿
```

---

## 6. 麦克风阵列的 TDM 配置

**4-mic / 6-mic** 阵列常通过 **数字 PDM 转 TDM** 芯片或 **多路 ADC 合一 TDM 输出** 进入 SoC。每颗麦克风映射到 **固定 Slot**，录音时使用 **`channels=4` 或 `6`**，`set_tdm_slot` 的 `rx_mask` 覆盖对应位。阵列算法（波束成形）通常在用户态读取 **interleaved 多通道 PCM**。

**6-mic 扩展注意**：当 slot 数达到 **8 或 16** 时，需注意 **MCLK/BCLK 上限** 与 **线缆 SI**；长排线麦克风模块上 **端接电阻与地参考** 不当会引入 **通道间串扰**。软件上可为每路保留 **固定 channel index 到物理 mic 位姿** 的标定表，避免量产 **装壳镜像** 后通道语义颠倒。

**PDM → TDM 芯片侧**：常提供 **BCLK/LRCK 从模式**，由 SoC 输出 **帧时钟**；驱动需在 **`set_sysclk` / `set_pll`** 中保证 **PDM 时钟与抽取率** 满足芯片要求，否则会出现 **频谱整体搬移或底噪抬升**。

---

## 7. 多 Codec 级联方案对比

| 方案 | 描述 | 适用 |
|------|------|------|
| **独立 DAI Link** | 每颗 Codec 独立 I2S/TDM 口接 SoC | 引脚充足、隔离好 |
| **共享 TDM 总线** | 单总线多 Slot | 引脚受限、多从设备 |
| **Codec-to-Codec** | 一颗 Codec 数字输出作为另一颗输入 | 级联扩展输出通道 |

```text
方案1: CPU DAI1 -- Codec1 ; CPU DAI2 -- Codec2
方案2: CPU DAI ---+-- Codec1 (slot0,1)
                  +-- Codec2 (slot2,3)
方案3: Codec1 AIF OUT --> Codec2 AIF IN（需时钟主从与路由配合）
```

---

## 8. 多通道 DTS 配置示例

在设备树中除 `dai_fmt` 外，常需声明 **时钟**、**slot 分配**（具体 property 依绑定文档）。**simple-audio-card** 可配合 **`#sound-dai-cells`** 与多 endpoint；复杂场景多用 **自定义 Machine** 在 `hw_params` 里调用 `set_tdm_slot`。部分厂商在控制器节点提供 **`tdm-slots`、`slot-width`、`dai-tdm-slot-tx-mask`** 等属性，可在 **probe** 时读入 **drvdata**，供 `set_tdm_slot` 失败时 **回退默认配置**；亦有方案完全 **不写 DTS**，由 Machine **硬编码** slot，适合 **单一 SKU** 但可移植性较差。

```dts
/* 示意：具体 property 名称以 SoC 绑定为准 */
i2s0: i2s@... {
    compatible = "vendor,i2s-tdm";
    #sound-dai-cells = <0>;
    dmas = <&dma_tx &dma_rx>;
    /* slot 数、宽度有时在控制器侧默认，或由驱动根据通道数推导 */
};
```

**时钟父节点**：`clocks` / `assigned-clocks` 需保证 **MCLK** 在 **多通道高 BCLK** 下仍满足 **Codec 与 SoC 的占空比/抖动** 规格；否则表现为 **某几路 THD 变差** 而非 **全无声音**。

---

## 9. 数据格式：Interleaved 与 Non-interleaved

- **Interleaved（交错）**：内存中样本按 `L,R,L,R,...` 排列，是 ALSA 默认 **MMAP/non-interleaved 以外** 的常见播放/录音格式，**arecord/aplay** 默认 WAV 即交错。
- **Non-interleaved（平面）**：每通道独立指针，适合 **DSP 与部分 DMA**；需 `SNDRV_PCM_ACCESS_RW_NONINTERLEAVED` 或硬件支持。

多通道 TDM 录音在用户态通常先以 **交错** 形式拿到一帧内各 Slot 对应通道数据。

**用户态平面格式（alsa-lib 节选思路）**：打开 PCM 后设置 `SNDRV_PCM_ACCESS_MMAP_INTERLEAVED` 或 `RW_INTERLEAVED` 时，缓冲布局为 **frame-major**；若使用 **non-interleaved**，需为每通道维护独立 `areas[i].addr`。嵌入式 DSP 管道若直接 **DMA 到平面缓冲**，应在 **`hw_params`** 里协商 **硬件是否支持** 以及 **period_bytes** 对齐。

```c
/* 打开后查询通道数（示意） */
snd_pcm_hw_params_t *hw;
snd_pcm_hw_params_alloca(&hw);
snd_pcm_hw_params_any(pcm, hw);
snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED);
/* ... set format, rate, channels ... */
snd_pcm_hw_params(pcm, hw);
unsigned int ch = snd_pcm_hw_params_get_channels(hw);
```

---

## 10. 用户空间操作与 WAV

```bash
# 4 通道、48kHz、S16_LE 录音 10 秒
arecord -D hw:0,0 -f S16_LE -c 4 -r 48000 -d 10 quad.wav

# 播放 4 通道文件
aplay -D hw:0,0 -f S16_LE -c 4 -r 48000 quad.wav
```

多通道 WAV 使用 **WAVE_FORMAT_EXTENSIBLE** 或规范通道掩码时，需播放器与文件一致；调试可用 `ffprobe` 查看通道数与 channel mask。

```bash
ffprobe -hide_banner -i quad.wav 2>&1 | findstr Stream
```

**PulseAudio / PipeWire**：桌面栈默认可能 **混 down 为多通道设备虚拟立体声**；裸机调试 **TDM 多路** 时建议 **`hw:卡号,设备号` 直连**，绕过重采样与 channel map 插件。

---

## 11. 实例：4 通道 TDM 麦克风阵列（整合说明）

1. **硬件**：4 路麦克经 TDM 合并器输出 **1 根 DIN** 至 SoC，BCLK/FS 由 SoC 输出为主。  
2. **驱动**：Machine `hw_params` 中 `slots=4`（或 8 中仅用前 4）、`slot_width=32`，`rx_mask=0xF`。  
3. **Codec**：若为 **纯 ADC TDM 从设备**，`dai_fmt` 常设 **Codec 为 BCLK/FS slave**。  
4. **路由**：Machine `dapm_routes` 将 **板级 “TDM IN”** 连至 Codec **AIF DAPM Widget**。  
5. **验证**：`arecord -c 4` 对每路 mic 依次发声，观察 **四路波形** 是否对应正确 Slot；若错位，优先调整 **mask** 与 **DSP 模式/位移** 寄存器。

```mermaid
flowchart TB
    M1[Mic1] --> TDMIC[TDM 合并器]
    M2[Mic2] --> TDMIC
    M3[Mic3] --> TDMIC
    M4[Mic4] --> TDMIC
    TDMIC --> SOC[SoC TDM RX Slot0-3]
    SOC --> ALSA[ALSA 4ch PCM]
```

---

## 12. Codec-to-Codec Link 补充（ASoC）

当 **Codec A 的 AIF 输出** 直接连接 **Codec B 的 AIF 输入** 时，需额外一条 **`snd_soc_dai_link`**（或 graph 等价物），并明确 **BCLK/FS 主从**：通常 **靠近 SoC 的器件** 作 **时钟主**，下游为 **从**。Machine `init` 里可能要 **禁用** 下游 PLL 自振荡，改为 **外部串行时钟输入**。DAPM 上需把 **数字环回节点** 画清，否则 **播放经二级 Codec** 的通路无法参与电源管理。

```mermaid
flowchart LR
    SOC[SoC I2S] --> CA[Codec A]
    CA -->|TDM/I2S| CB[Codec B]
    CB --> SPK[外置功放]
```

---

## 13. 小结

TDM 在 **单线多路** 场景下是嵌入式音频的标配：`set_tdm_slot` 将 **slots、slot_width、tx/rx_mask** 固化到硬件；多 Codec、麦克风阵列与 **I2S 多通道扩展** 均可统一到 **帧内 Slot 规划** 上理解。联调时以 **数据手册时序图** 为准，结合 **`arecord -c N`** 与示波器看 **FS/BCLK/DATA** 边沿，可快速定位 **格式与掩码** 类问题。**Codec-to-Codec** 与 **共享 TDM** 是扩展通道的两条主线：**前者** 隔离好但占引脚，**后者** 省线但调试复杂，需在生产上固定 **slot 分配表** 与 **通道语义文档**。

---

## 14. 量产与测试建议

建议在 **NPI 文档** 中固定以下四项：**（1）Slot 表**：帧内 slot 索引、对应 **模拟通道/器件位号**、**默认 mask**；**（2）采样率矩阵**：每种 `rate × slot_width × slots` 下 **MCLK/BCLK 是否整数倍**、是否需 **PLL 重配**；**（3）环回测试**：单板 **短接或回环** 模式下 **四路正弦** 相关系数，确认 **无交换**；**（4）用户态样例**：`arecord`/`ffmpeg` 抓取 **多通道原始文件** 的 **命令行与期望波形截图**，便于产线 **快速复现**。软件版本升级 SoC 或 Codec 驱动时，应 **回归** `set_tdm_slot` 与 **`dai_fmt`**，因 **掩码位序** 偶发随 **silicon revision** 调整。

## 15. Android 与 tinyalsa 注意

在 **Android** 上常用 **tinyalsa** `tinycap/tinyplay`，其 **`-c` 通道参数** 与 ALSA 一致；但 **AudioFlinger** 策略可能 **重配为立体声**，底层驱动仍应保持 **硬件多通道能力**。调试时可 **停止 audioserver**（仅开发机）或使用 **测试 APK 直连 ALSA**，避免 **策略层** 掩盖 **TDM 配置错误**。通道映射与 **`channelMask`** 需在 **HAL 与驱动** 间对齐，否则会出现 **应用层通道标签** 与 **物理 mic** 不一致。

## 16. 独立 DAI Link 方案的软件画像

当 SoC 提供 **多路 I2S/TDM 控制器** 时，**方案一（独立 Link）** 在软件上最直观：**每条 Link 一套 `hw_params`**，互不共享 `set_tdm_slot` 的 mask；用户空间可见 **多张 PCM 设备** 或 **同卡多 dev**。缺点是 **引脚与 PCB 层数** 成本高，且 **时钟域** 更多，需注意 **跨域同步**（例如 **蓝牙语音与媒体混音** 时的 **采样率转换**）。若产品生命周期内确定 **不走共享 TDM**，可在 Machine 中 **删除** 所有 slot 相关代码，降低 **回归测试** 面。

## 17. 共享 TDM 总线的软件画像

**方案二** 要求 **单一 `hw_params` 路径上** 协调 **多个从设备**：常由 **CPU Master** 输出 **统一帧**，各 Codec 在 **probe** 或 **`init`** 中 **写死** `rx_mask` 子集。驱动层建议抽象 **`struct board_tdm_map`**，包含 **codec 名、slot 起始、通道数**，在 **`machine_hw_params`** 中 **合并** 为总 mask 并检测 **重叠**。用户空间仍可能只打开 **一张 PCM**；**内部多路** 对应用透明，利于 **车载多区音响** 一类需求。

## 18. 录音通道数与 USB UAC 的类比（概念）

虽然本章聚焦 **板载 I2S/TDM**，但 **多通道 PCM 缓冲布局** 与 **USB Audio Class** 的 **多终端** 有相似性：**主机侧看到的逻辑通道序** 取决于 **描述符与驱动解析**，任意一环 **交换** 都会导致 **应用层左右反**。将 **TDM slot 序** 视为 **类似端点地址** 有助于团队内 **非音频背景** 工程师理解 **为何不能随意调换 mask**。实际项目可在 **Wiki** 上贴 **本板 slot 表** 与 **UAC 无关**，但 **用户可见 channel label** 应对齐 **机械结构**（左前、右前等）。
