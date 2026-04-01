# DAPM 原理详解

本文面向 **ASoC 驱动与音频架构** 读者，系统说明 **DAPM 的动机、Widget/Route/Path 三要素、电源更新时序、跨层上下文、典型拓扑与 debugfs 用法**。文中 C 代码为 **教学骨架**，寄存器位与事件掩码需按 **目标芯片数据手册** 与 **内核版本** 调整；示意图采用 **ASCII 与 Mermaid**，便于在文档站或 IDE 中直接渲染。

## 1. DAPM 要解决的核心问题

在移动与嵌入式 SoC 上，音频 Codec 与相关模拟前端往往包含大量偏置电路、电荷泵、PLL、ADC/DAC、混音器与耳机放大器。若按传统 **“打开声卡即全上电”** 的方式管理，静态功耗会显著抬高待机电流，缩短电池续航。智能手机、TWS 充电盒、便携摄像机等对 **毫瓦级待机** 极其敏感；音频子系统若长期开启 **MICBIAS、耳机放大器偏置**，会直接吞噬 **深度待机** 优势。车载与工业场景虽对续航要求略宽，但 **散热与可靠性** 仍要求 **按需上电**，避免长期高温下 **模拟模块老化加速**。

**DAPM（Dynamic Audio Power Management）** 由 ASoC 引入，目标是在 **不改变用户可感知功能** 的前提下，根据 **当前实际音频路径** 与 **控件状态**，动态决定每个可管理单元的上电/下电，使未参与信号通路的模块保持关闭或低功耗状态。与简单 **全局 suspend** 不同，DAPM 允许 **播放进行时** 仍关闭 **未接入混音器的麦克风通道**，对 **会议免提加闭麦**、**导航播报且未插耳机** 等场景尤为关键。

```text
传统静态上电                    DAPM 动态上电
┌─────────────────┐            ┌─────────────────┐
│ Codec 全模块 ON │            │ 仅活跃 Path ON  │
│ 待机仍耗电      │     →      │ 其余 Widget OFF │
└─────────────────┘            └─────────────────┘
```

---

## 2. DAPM 三要素：Widget、Route、Path

### 2.1 Widget：电源管理的最小单元

Widget 是 DAPM 图中的 **节点**，对应一个可独立参与电源决策的逻辑块（如某路 Mixer、某级 PGA、某端点）。

**常见 Widget 类型（内核 `include/sound/soc-dapm.h` 中枚举，节选说明）**

| 宏/类型概念 | 典型含义 |
|-------------|----------|
| `snd_soc_dapm_input` / `output` | 端点：CPU DAI、Codec 引脚、麦克风/扬声器等 |
| `snd_soc_dapm_pga` | 可编程增益放大 |
| `snd_soc_dapm_mixer` / `mux` | 混音或多路选择 |
| `snd_soc_dapm_adc` / `dac` | 模数/数模转换 |
| `snd_soc_dapm_supply` | 电源轨、偏置、电荷泵等 **必须先于消费者上电** |
| `snd_soc_dapm_clock` | 时钟域相关 |
| `snd_soc_dapm_aif_in` / `aif_out` | 音频接口（DAI）侧逻辑 |
| `snd_soc_dapm_hp` / `mic` / `spk` | 耳机、麦克风、扬声器等外设类 |
| `snd_soc_dapm_switch` | 通断开关 |
| `snd_soc_dapm_dai_*` | 与 DAI 绑定的 in/out |

**状态机**：每个 Widget 在 DAPM 意义下主要区分 **powered on** 与 **powered off**（内部还可与 `SND_SOC_DAPM_STREAM_*` 等流状态协同）。是否上电不由单一寄存器位“拍脑袋”决定，而由 **是否处于任意一条当前活跃 Path** 及 **相关 kcontrol** 共同推导。

**定义宏与用法（Codec 驱动片段）**：

```c
/* 端点 + 混音 + ADC 链示例 */
SND_SOC_DAPM_INPUT("MIC1"),
SND_SOC_DAPM_PGA("MIC1 PGA", SND_SOC_NOPM, 0, 0, NULL, NULL),
SND_SOC_DAPM_ADC("ADC1", NULL, SND_SOC_NOPM, 0, 0),

static const struct snd_kcontrol_new mic1_pga_switch[] = {
    SOC_DAPM_SINGLE("Switch", REG_MIC1, BIT_SW, 1, 0),
};

SND_SOC_DAPM_MIXER("MIC1 Mixer", SND_SOC_NOPM, 0, 0,
                   mic1_pga_switch, ARRAY_SIZE(mic1_pga_switch)),
```

**自定义 event 回调**：在 `SND_SOC_DAPM_*` 部分宏中可挂接 `event` 函数，在 DAPM 决定翻转电源状态时执行额外寄存器序列或 GPIO：

```c
static int my_supply_event(struct snd_soc_dapm_widget *w,
                           struct snd_kcontrol *kcontrol, int event)
{
    struct snd_soc_component *c = snd_soc_dapm_to_component(w->dapm);

    switch (event) {
    case SND_SOC_DAPM_PRE_PMU:
        /* 上电前：打开 LDO、预充电 */
        break;
    case SND_SOC_DAPM_POST_PMU:
        break;
    case SND_SOC_DAPM_PRE_PMD:
        break;
    case SND_SOC_DAPM_POST_PMD:
        /* 下电后：关断电源 */
        break;
    }
    return 0;
}

SND_SOC_DAPM_SUPPLY("AVDD", SND_SOC_NOPM, 0, 0, my_supply_event,
                    SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_POST_PMD),
```

---

### 2.2 Route：Widget 之间的连接关系

Route 描述 **有向信号或电源依赖边**。在 ASoC 中常表示为 **三元组 `{sink, control, source}`**：

- **sink**：信号/电源的 **接收端** Widget；
- **source**：**发送端** Widget；
- **control**：可选的 `snd_kcontrol` 名称；非 `NULL` 时表示该边受 mixer/mux/switch 状态约束（通路被“关掉”时边不活跃）。

**静态路由**：在驱动初始化时通过 `SND_SOC_DAPM_ROUTE` 或 `snd_soc_dapm_add_routes` 一次性注册，图结构固定。

**动态路由**：可在运行时通过 `snd_soc_dapm_add_path` / `snd_soc_dapm_del_path` 或 Machine 层 `snd_soc_dapm_add_routes` 增补，用于插拔、外部开关切换导致的拓扑变化。

```c
static const struct snd_soc_dapm_route audio_map[] = {
    /* sink,           control,    source */
    { "MIC1 Mixer",     "Switch",   "MIC1" },
    { "MIC1 PGA",       NULL,       "MIC1 Mixer" },
    { "ADC1",           NULL,       "MIC1 PGA" },
};
```

---

### 2.3 Path：Route 实例化后的实际通路

**Path** 是从某一 **output endpoint**（如 `HP` 或 `AIF1 Out`）沿 **活跃边** 反向追溯到 **input endpoint**（如 `MIC` 或 `AIF1 In`）的 **连通链**。DAPM 的核心规则可以概括为：

> **只有落在至少一条“当前用户可见的活跃 Path”上的 Widget，才应保持上电（或按 supply 规则参与排序上电）。**

**遍历直觉**（简化）：从所有标记为“输出端”的 Widget 出发，按路由表回溯，跳过被 kcontrol 关闭的边；收集访问到的节点集合，即为“应上电”集合。未访问到的消费类 Widget 可下电（需满足无其它 Path 依赖）。

```mermaid
flowchart LR
    subgraph 录音 Path
        MIC[MIC1 Input] --> MIX[MIC1 Mixer]
        MIX --> PGA[MIC1 PGA]
        PGA --> ADC[ADC1]
        ADC --> AIF[DAI OUT]
    end
```

**电源决策**：若用户打开 **capture** PCM 且 Mixer 选中 MIC1，则上图链上 Widget 为活跃；若仅播放且 MIC 支路 Mixer 全关，则 MIC→ADC 链可下电。

**Path 遍历与输出端点（实现视角）**：内核实现会从 **sink widget 列表**（与播放/录音端相关的 endpoint）出发，结合 **stream 状态** 与 **kcontrol 当前值**，在 **有向图** 上做可达性分析。`control` 非空的边相当于 **条件边**：仅当对应 mixer/mux 选中该输入时，边才视为 **导通**。因此 **同一物理节点** 可能同时属于 **播放子图** 与 **录音子图**；只要任一子图需要，它便保持上电。`SND_SOC_DAPM_SUPPLY` 边则表达 **依赖**：消费者上电前必须先满足 supply 的 PMU 顺序。

```text
反向追溯（概念）:
  Output Endpoint (如 HP Out)
       ↑ 仅沿“导通”的 Route 回溯
  Mixer / DAC / ...
       ↑
  直至 Input 或 Supply
```

---

## 3. DAPM 电源状态更新流程

典型序列可归纳为五步：

1. **用户操作触发**：`open` PCM、`hw_params`、改变 `amixer` 某 kcontrol、Jack 插拔上报等。
2. **标记 dirty**：相关 Widget 或整条子图被标记需重新计算（`snd_soc_dapm_sync` 路径上可见）。
3. **路径遍历**：根据当前流状态与控件值，计算连通性，得到目标上电集合。
4. **有序执行**：按 **supply first**、**ADC 优先于 DAC** 等内核排序规则调用 `power_up` / `power_down`，避免毛刺与顺序违规（例如消费者早于电源上电）。
5. **写硬件**：通过寄存器缓存或 `regmap` 批量写出。

**排序要点（概念）**：`SND_SOC_DAPM_SUPPLY` 类 Widget 通常需在其 **消费者之前** 上电、**之后** 下电；ADC/DAC 与电荷泵的先后在内核 `dapm.c` 中有显式优先级比较，以减少 pop 与锁定问题。

```mermaid
sequenceDiagram
    participant U as 用户空间
    participant C as Control/PCM
    participant D as DAPM 核心
    participant H as Codec HW
    U->>C: amixer / aplay 打开
    C->>D: 标记 dirty + sync
    D->>D: 遍历 Path / 排序
    D->>H: 寄存器上电序列
```

**与 Codec bias 的关系**：除 Widget 级开关外，Codec 驱动常实现 **`set_bias_level`**（`SND_SOC_BIAS_OFF/STANDBY/ON` 等）。DAPM 在 **细粒度** 上关断未用通路，bias 在 **粗粒度** 上配合 **挂起/休眠**。二者需一致：若 bias 已 `OFF` 而 DAPM 仍认为某 Widget `On`，会出现 **状态不一致**；故 suspend 路径上通常会 **强制同步** 或 **屏蔽** 部分控件写入。

**常见触发点列举**：`snd_soc_dapm_stream_event`（PCM 启停）、`snd_soc_dapm_put_volsw` 等 **kcontrol put**、Jack notifier、`snd_soc_dapm_sync_unlocked`（驱动显式调用）。理解触发点有助于解释 **“为什么只改了一个 amixer，寄存器就一连串变化”**。

---

## 4. DAPM 上下文层次

- **Card 级**：`struct snd_soc_card`，聚合多条 DAI Link，Machine 注册的 `snd_soc_dapm_route` 挂在此层，描述 **板级** 与 Codec/CPU 之间的连接。
- **Codec 级**：`struct snd_soc_component`（Codec 侧），内含 Codec 内部 Widget 与 Route（芯片数据手册中的信号流图）。
- **Platform/CPU DAI 级**：DMA 引擎、CPU DAI Widget（如 `AIF1 OUT`），与 Codec 通过 Machine 路由衔接。

三层图在 **同一 DAPM 宇宙** 中通过 Machine 路由 **缝合**，一次 `dapm_sync` 可跨组件推进。

**跨组件路由示例**（Machine 把 CPU 与 Codec 端点相连）：

```c
static const struct snd_soc_dapm_route cross_map[] = {
    /* Codec AIF 与 CPU DAI Widget 由各自驱动注册，Machine 只连“外部”边 */
    { "Codec AIF1 RX", NULL, "CPU DAI TX" },
    { "CPU DAI RX", NULL, "Codec AIF1 TX" },
};
```

上述字符串 **必须** 分别在 Codec 与 Platform 驱动的 `SND_SOC_DAPM_AIF_*` 或等价端点中 **同名注册**。嵌入式项目常把这些名字 **#define 成宏** 放在 **共享头文件**，供 Machine、Codec、DTS 文档一致引用。

---

## 5. 完整拓扑示例（MIC → PGA → ADC 与 DAC → Mixer → HP/SPK）

```mermaid
flowchart TB
    subgraph 录音
        MI[MIC In] --> MM[Mic Mixer]
        MM --> MP[Mic PGA]
        MP --> AD[ADC]
        AD --> DI[DAI Capture]
    end
    subgraph 播放
        DO[DAI Playback] --> DA[DAC]
        DA --> MX[HP Mixer]
        MX --> HP[HP Out]
        MX --> SP[SPK Out]
    end
    SUP[AVDD/Charge Pump] -.-> MM
    SUP -.-> MX
```

上图中 **SUP** 以虚线表示 **supply** 依赖：只要 HP/SPK 或 Mic 链任一活跃，共享电源可能被保持；具体是否关断由所有 Path 与 supply Widget 的引用计数式逻辑决定。

---

## 6. Debugfs：`/sys/kernel/debug/asoc/<codec_name>/dapm/`

内核在 `CONFIG_DEBUG_FS` 打开时导出 DAPM 调试视图（路径随内核版本与注册名略有差异，常见为 `asoc` 下组件目录）：

- **`dapm_bias`**：当前 bias 级别（`off`/`standby`/`on` 等）。
- **各 Widget 文件**：可读当前 **电源状态**、连接度、pending 等（具体字段以当前内核为准）。

排查 **“有流无声”** 或 **“异常耗电”** 时，可对照用户空间通路（哪些 PCM 打开、哪些 switch 打开）与 debugfs 中 Widget 是否 `On`，快速判断是 **路由未连通** 还是 **寄存器/event 未执行**。

```bash
# 示例（需 root 与 debugfs 挂载）
mount -t debugfs none /sys/kernel/debug
ls /sys/kernel/debug/asoc/
cat /sys/kernel/debug/asoc/*/dapm/dapm_bias
```

**debugfs 树形示意**（不同版本目录名可能为组件 `name` 或 `of_node` 衍生名）：

```text
/sys/kernel/debug/asoc/
├── <card或组件名>/
│   ├── dapm/
│   │   ├── dapm_bias
│   │   ├── Mic1
│   │   ├── DAC1
│   │   └── ...
│   └── ...
```

阅读单个 Widget 文件时，关注 **是否处于 On**、**连接计数** 或 **pending 状态**（字段名随内核演进）。若 Widget 名与 Codec 驱动字符串 **不一致**（例如 Machine 路由写错别名），此处可能 **看不到预期节点** 或 **始终 Off**。

**与 `amixer contents` 联调**：一边 toggling `Simple mixer control`，一边 `cat` 对应 Widget 状态，可验证 **kcontrol 与 DAPM 边** 是否绑定正确；若 kcontrol 变化但 Widget 不变，优先检查 **路由三元组 control 字符串** 是否与 `SOC_DAPM_SINGLE` 的 **sname** 一致。

---

## 7. 实践清单：编写 Codec DAPM 时的检查项

一、**数据手册对照**：将芯片框图中的 **每一个可关断模块**（MICBIAS、HP 驱动、PLL、DAC 静噪等）映射到 **Widget**；遗漏模块会导致 **实测功耗** 与 **预期** 不符。二、**Supply 边完整性**：凡写寄存器前需 **先开 LDO/电荷泵** 的模块，应用 **`SND_SOC_DAPM_SUPPLY` 或 supply 边** 表达依赖，否则易出现 **上电次序 pop** 或 **寄存器写无效**。三、**Mixer 边与控件名**：`SOC_DAPM_SINGLE("Input Switch", ...)` 与路由 `{ "Mixer", "Input Switch", "Input" }` 中的 **字符串必须一致**，否则 DAPM 认为边 **永远断开或永远导通**。四、**端点命名**：`INPUT`/`OUTPUT`/`MIC`/`HP` 等端点字符串是 Machine **板级路由** 的锚点，改名需 **同步修改 DTS** 与硬件文档。五、**验证顺序**：先 **`amixer` 开关最小通路** 听音/录音，再 **`aplay` 压力测试** 观察功耗电流，最后用 **debugfs** 确认 **未用支路** 已 Off。

## 8. 与 PM 域、时钟门控的边界

DAPM 管理的是 **Codec/音频组件内部模拟与数字子模块** 的 **音频语义电源**；SoC 侧 **电源域开关**、**总线时钟门控** 通常由 **runtime PM** 与 **platform 驱动** 负责。二者衔接方式常见为：**PCM 打开** 时 `pm_runtime_get_sync` 打开音频域时钟，**关闭** 时 `put`；Codec 仍由 DAPM 细调内部模块。若 **仅关 SoC 时钟** 而 DAPM 仍认为 Widget On，可能在下次播放时出现 **长启动延迟** 或 **首次样本丢失**，需在 `platform_driver` 的 **suspend/resume** 与 ASoC **ops** 间做好 **状态握手**。

## 9. 小结

DAPM 将 **音频拓扑建模为有向图**，以 **Widget** 为顶点、**Route** 为边、**Path** 为运行时活跃子图，并在 **kcontrol/PCM/Jack** 变化时 **增量重算** 上电集合。理解 **三元组路由**、**supply 顺序**、**bias 协同** 与 **Machine 缝合三层图**，是阅读 Codec/Machine 驱动与功耗调优的基础；结合 **debugfs** 与 **电流表** 交叉验证，可系统化收敛 **异音、串音与待机耗电** 类问题。

## 10. 术语与翻译约定

文中 **Path** 指 **活跃信号/电源链**，勿与文件系统路径混淆；**Route** 指 **静态注册的有向边**；**Widget** 保留英文，便于与 **内核符号** 对齐。**PMU/PMD** 分别表示 **上电前后**、**下电前后** 的事件阶段，与 **芯片模拟时序** 文档中的 **Power Up/Down** 序列对应。阅读英文邮件列表时，**“DAPM path”** 与 **“audio route”** 常被混用，但在 **ASoC 源码** 中 **语义不同**，排查 **mailing list** 时需对照 **上下文**。

## 11. 版本差异提示

不同 **Linux 主版本** 对 DAPM **调试接口路径**、`component` **绑定方式**、以及 **`snd_soc_card` 字段** 可能有 **非兼容调整**。本文不绑定单一 **LTS 号**；若你发现 **debugfs 目录层级** 与文中不同，请以 **运行中内核的 `Documentation/sound`** 与 **`soc-dapm.c` 当前实现** 为准，并欢迎在 **内部笔记** 中记录 **实际路径** 供团队同步。
