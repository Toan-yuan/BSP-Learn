# MTK（联发科）音频架构参考

## 一、整体架构：SCP/ADSP、AFE、ADDA

手机平台：**AP 侧 ASoC** 常与 **SCP/ADSP** 协同（语音唤醒、降噪、通话算法等，视平台而定）；主播放多由 **AP DMA** 送 PCM 至 **AFE**，再到 **ADDA** 或外接 Codec。

**AFE** 是 MTK 音频硬件核心：**采样率转换、混音、数字音量、各数字接口的缓冲与互联** 多在其内完成。**ADDA** 常指 **片内音频 Codec 的模拟前端**（与 **PMIC Codec** 如 MT6359 配合），负责 **耳机、扬声器、麦克风** 的模拟通路。

## 二、MT6359 / MT6369 PMIC Codec

**MT6359、MT6369** 等为集成在 **PMIC** 中的 **Audio Codec**，通过 **专用控制接口**（平台相关，常配合 **regmap**）与 **AFE** 连接数字音频流。BringUp 时需关注：

- **上电时序** 与 **AVDD/ACCDET** 等电源域；
- **耳机检测（HPDET）** 与 **Type-C 音频** 切换（若硬件支持）；
- **DAPM** 中 **On/Off** 与 **设备 widget** 是否与 **machine** 一致。

驱动源码多在 `sound/soc/codecs/mt6359.c`、`mt6369.c` 等（具体文件名随内核版本略有差异）。

## 三、MTK Audio 驱动结构（sound/soc/mediatek/）

常见分层：

- **`mtXXXX-afe-pcm.c`（或 afe-controls）**：**AFE 寄存器级** 控制、**IRQ**、**runtime suspend**。
- **`mtXXXX-dai-adda.c`**：**片内 ADDA** 的 DAI 操作。
- **`mtXXXX-dai-*.c`**：**I2S、PCM、TDM、DMIC** 等 **DAI** 实例。
- **`mtXXXX-afe-clk.c`**：**音频时钟树**（**mclk、bclk、fs**）与 **CCF** 对接。
- **Machine**：如 `mt6789-mt6359.c`，组装 **CPU DAI + Codec DAI**，定义 **dai_link** 与 **路由**。

学习路径建议：从 **声卡 probe** 开始，跟踪 **`snd_soc_dai_ops` 的 `startup/hw_params/trigger`**，对照 **硬件手册中的 AFE 章节**。

## 四、AFE DAI 与 interconnection 模型

MTK AFE 强调 **内部互联（interconnection）**：某 **DAI 的 TX/RX** 与 **内存接口（memif）、混音器、ADDA** 之间通过 **可编程连接矩阵** 联通。配置错误典型现象：**驱动 probe 成功但无声**——数据未从 **DRAM buffer** 路由到 **正确的物理端口**。

**DPCM**（Dynamic PCM）在部分平台上用于 **FE/BE** 分离：**前端** 对应 **PCM 设备节点**，**后端** 对应 **具体 DAI**；**routing** 由 **widget 连接** 或 **私有路由接口** 完成。阅读代码时注意 **`snd_soc_dapm_add_routes`** 与 **AFE 私有 ioctl/sysctl**（若有）。

## 五、memif（Memory Interface）

**memif** 是 MTK AFE 与 **DRAM** 之间 **DMA 音频数据** 的通道概念：每个 **memif** 有 **方向（DL/UL）**、**声道数、位宽、buffer 基址与长度** 等。播放时 **CPU 填充 buffer**，**AFE 从 memif 读** 送往 **I2S/ADDA**；录音则相反。

调试 **underrun/overrun** 时，除通用 **ALSA buffer** 参数外，可查 **AFE IRQ 统计** 与 **memif 使能位** 是否匹配 **当前采样率**。**DTS** 中有时定义 **afe-connect** 或 **使用驱动内置表** 建立 memif 与 DAI 的默认映射。

## 六、BringUp 要点与调试命令

**要点**：**clk_prepare_enable** 顺序、**24bit 打包格式** 与 **Codec 侧对齐**、**耳机路径 MICBIAS**、**扬声器功放使能 GPIO**、**TDM/多麦** 时 **slot 与 lrck** 配置。

**常用命令**：

```text
cat /proc/asound/cards
tinymix
tinypcminfo -D 0 -d 0
tinyplay /sdcard/test.wav
dmesg | grep -iE "afe|mtk.*audio|mt6359|snd_soc"

# 部分平台提供 debugfs
ls /sys/kernel/debug/mtkafe/ 2>/dev/null
```

用户态旧平台多为 **AudioALSADriver + HAL**；新平台栈演进中，内核 **ASoC** 仍是通路根本。

## 七、常见 MTK 平台音频问题

| 现象 | 可能原因 |
|------|----------|
| 整机无声 | MCLK 未开、DAI 未 link、DAPM 路径未 complete、固件未加载 |
| 有爆音/咔哒 | 上电顺序错误、**mute/unmute** 时序、**ZCD** 未使能 |
| 录音底噪大 | **MICBIAS** 负载、**PGA 增益** 过高、地参考差 |
| 耳机识别异常 | **ACCDET** 阈值、**debounce**、**Type-C switch** 驱动 |
| 蓝牙/USB 正常、外放无声 | **machine 路由** 只接了 BT/USB，**Speaker DAI** 未接或 **widget** 断开 |
| 采样率切换失败 | **PLL/MCLK** 表未覆盖、**AFE** 未重配 |

对比参考机 **DTS/mixer**，**`aplay -v`** 查 **hw_params**。

---

*具体寄存器与 memif 编号以对应 SoC 数据手册及当前 Linux 内核 `mediatek` 驱动为准。*
