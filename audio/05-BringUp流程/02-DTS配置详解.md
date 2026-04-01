# DTS 配置详解（音频子系统）

## 一、音频相关 DTS 节点总览

理解设备树音频节点时，可把它想象成 **“硬件连线的文字版”**：I2C 上的 Codec、SoC 内部的 I2S 控制器、以及把两者绑成一张声卡的 Machine，都要在树里各就其位。遗漏任一环节，内核要么 deferred probe，要么注册了不完整声卡。BringUp 工程师应能指着原理图上的每一根音频相关走线，说出它在 DTS 中的对应属性或节点，这种一一映射能力是后续排障的基本功。后续章节将按 Codec、CPU DAI、Machine、功放与检测顺序展开，建议对照本目录 `01-BringUp准备工作` 中的参数表同步阅读。

在嵌入式 Linux 中，音频链路通常涉及以下设备树节点类型：

| 节点角色 | 典型路径示例 | 作用 |
|---------|--------------|------|
| Codec | `/i2c@xxx/es8388@10` | I2C 挂接的音频编解码器 |
| CPU DAI | `/i2s@fe400000` 或 `&i2s0_8ch` | SoC 侧 I2S/PDM 控制器 |
| Clock / Pinmux | `&cru`、`&pinctrl` | MCLK、BCLK 父时钟与引脚复用 |
| Machine | `sound` 节点 | 绑定 CPU DAI 与 Codec DAI，描述格式与路由 |
| 功放 / Jack | `gpio-keys`、Codec 子节点或独立芯片 | 使能脚、检测脚 |

关系：**Codec 与 I2S 各自描述硬件；Machine 节点通过 `sound-dai` 或 `simple-audio-card` 把二者连成声卡。**

---

## 二、Codec I2C 节点配置

### 2.1 基本属性

```dts
&i2c4 {
    status = "okay";
    clock-frequency = <400000>;

    es8388: es8388@10 {
        compatible = "everest,es8388";
        reg = <0x10>;
        clocks = <&cru I2S0_MCLKOUT>;
        clock-names = "mclk";
        /* 若 Codec 需外部 LDO 名，与 regulator 节点对应 */
        AVDD-supply = <&vcc_3v3>;
        DVDD-supply = <&vcc_1v8>;
        /* 复位 GPIO：低有效示例 */
        reset-gpios = <&gpio1 RK_PA0 GPIO_ACTIVE_LOW>;
    };
};
```

要点说明：

- **`compatible`**：必须与内核驱动 `of_match_table` 一致，否则不会绑定 `es8388` 驱动。
- **`reg`**：I2C 7 位地址；勿与 8 位写地址混淆。
- **`clocks` / `clock-names`**：若 Codec 需要 SoC 输出 MCLK，在此声明；具体时钟名依 SoC BSP 而定。
- **电源 `*-supply`**：引用 `regulator-fixed` 或 PMIC 子节点，便于内核做电源与 DAPM 联动。
- **`reset-gpios`**：上电时序依赖复位时，务必与硬件极性一致。

---

## 三、CPU DAI / I2S 控制器节点

SoC 侧通常在 SoC dtsi 中已定义，板级 dts 中 `status = "okay"` 并配置 `pinctrl`：

```dts
&i2s0_8ch {
    status = "okay";
    rockchip,capture-channels = <2>;
    rockchip,playback-channels = <2>;
    pinctrl-names = "default";
    pinctrl-0 = <&i2s0_lrck
                 &i2s0_sclk
                 &i2s0_sdi0
                 &i2s0_sdo0
                 &i2s0m0_mclk>;
};
```

不同平台属性名不同（如 `fsl,sai`、`ti,daisy`）；BringUp 时以 **厂商参考板 dts** 为准复制再改。

**pinctrl 要点**：`pinctrl-0` 中列出的每一个组都会把对应引脚切到音频功能；若遗漏 MCLK 组，可能出现 I2S 数据线上有波形但 Codec 仍报时钟错误的现象。`pinctrl-1`/`sleep` 状态若在休眠态把 I2S 脚设为 GPIO 并拉低，需确认与 Codec 待机脚时序兼容，否则 Resume 后首帧可能异常。Rockchip 等平台常在 dtsi 中预定义多组 `i2s0m0_mclk` / `i2s0m1_mclk`，板级必须选择与 **原理图走线一致** 的那一组，不能只看“能编译”。

**DMA 与通道数**：部分 SoC 通过 `rockchip,playback-channels` 等属性限制最大声道数；若硬件为立体声而此处写成 8，通常无害，但若写成 1 会导致用户态无法打开双声道流。BringUp 验收立体声时务必核对此项。

---

## 四、Machine 驱动：Simple-Audio-Card

### 4.1 常用属性说明

```dts
/ {
    sound {
        compatible = "simple-audio-card";
        simple-audio-card,name = "rockchip,es8388";
        simple-audio-card,format = "i2s";
        /* MCLK = LRCK * mclk-fs；如 48000*256=12.288MHz */
        simple-audio-card,mclk-fs = <256>;
        /* 谁输出 BCLK/LRCK：通常 CPU 为 master */
        simple-audio-card,bitclock-master = <&sound_cpu>;
        simple-audio-card,frame-master = <&sound_cpu>;

        simple-audio-card,cpu {
            sound-dai = <&i2s0_8ch>;
        };

        simple-audio-card,codec {
            sound-dai = <&es8388>;
        };
    };
};
```

- **`simple-audio-card,name`**：出现在 `/proc/asound/cards` 中的短名称。
- **`simple-audio-card,format`**：`i2s`、`lj`、`rj`、`dsp_a` 等，须与 Codec 寄存器配置及硬件接线一致。
- **`simple-audio-card,mclk-fs`**：MCLK 相对采样率的倍数；错误时易出现无法设置速率或时钟畸形。
- **`bitclock-master` / `frame-master`**：指向提供 BCLK/LRCK 的一端；Codec 为 slave 时一般两项都指向 CPU 子节点引用。

### 4.2 cpu / codec dai 节点

`sound-dai` 指向已定义的 `i2s` 与 `es8388` 标签；若有多路 DAI，需使用 `dai-tdm-slot` 等扩展属性（依内核版本与绑定文档）。

---

## 五、Audio Graph Card

复杂路由（多 Codec、多端点）可使用 `asoc-audio-graph-card`：

```dts
/* 示意：具体端点名依 graph 绑定 */
sound-graph {
    compatible = "audio-graph-card";
    label = "AGC-Sound";
    routing = "MIC1", "Mic Jack",
              "Headphone Jack", "HPOL";
    dais = <&i2s0_port &codec_port>;
};
```

BringUp 初期若仅需立体声播放/录音，**优先 simple-audio-card**，降低图描述错误概率。

从维护角度看，Audio Graph 的优势在于 **端点（endpoint）与路由的声明式描述** 更接近真实硬件拓扑，便于多 DAI、多 Codec 复用；缺点是绑定规则更复杂，`port` 与 `remote-endpoint` 指向错误会导致图不完整而无法 probe。团队规范可约定：第一代样机先用 simple-audio-card 打通，功能稳定后再评估是否迁移 graph，避免两条线并行拖慢进度。

---

## 六、功放 DTS 配置

### 6.1 GPIO 功放使能

```dts
amp_gpio: amp-gpio {
    compatible = "gpio-leds";  /* 或专用 simple-amplifier 绑定，视 BSP */
    pinctrl-names = "default";
    pinctrl-0 = <&amp_en_pin>;
    speaker-amp {
        gpios = <&gpio3 RK_PB5 GPIO_ACTIVE_HIGH>;
        default-state = "off";
    };
};
```

实际项目常通过 **Regulator fixed + `gpio`** 或 Machine 驱动在 `late_probe` 拉高；DTS 仅描述 GPIO 资源。

描述功放时宜区分 **仅使能脚** 与 **带数字控制的 SmartPA**：前者常只需 GPIO/regulator，播放前手动拉高即可验证通路；后者必须加载 I2C 驱动并写寄存器，否则易出现 **Codec 有输出但功放仍处于关断** 的假无声。排障时可先量 EN 电平，再用示波器看功放输入端是否有模拟波形，以划分数字段与后级责任。

### 6.2 I2S SmartPA

独立 I2C 芯片需在 `i2c` 下增加子节点，`compatible` 匹配对应驱动，并在路由或用户空间完成初始化序列。部分方案将同一组 I2S 数据同时送到 Codec 与 SmartPA，需在 Machine 层严格遵循芯片厂参考设计，避免 BCLK 负载过重引起边沿退化或时序裕量不足。

---

## 七、耳机检测 DTS

### 7.1 GPIO Jack

```dts
gpio-keys {
    compatible = "gpio-keys";
    pinctrl-names = "default";
    pinctrl-0 = <&hp_det_pin>;

    hp-det {
        label = "Headphone";
        linux,code = <KEY_HEADSETHOOK>; /* 或使用专用 jack 驱动 */
        gpios = <&gpio0 RK_PA1 GPIO_ACTIVE_LOW>;
        wakeup-source;
        debounce-interval = <20>;
    };
};
```

更常见做法是使用 **`snps,audio-jack` 类绑定** 或 Codec 内置 Jack Detect 引脚接至 Codec，由 Codec 驱动上报 `snd_jack`。

### 7.2 Codec 内部检测

在 Codec 节点增加厂商指定属性，例如 `micbias1-microvolt`、Jack 管脚描述等（查阅具体 Codec 绑定文档 `Documentation/devicetree/bindings/sound/`）。

---

## 八、多声卡 DTS

多块声卡时定义多个 `sound` 节点，**`simple-audio-card,name` 必须唯一**，例如：

```dts
sound_hdmi { compatible = "simple-audio-card"; ... };
sound_es8388 { compatible = "simple-audio-card"; ... };
```

避免两个节点使用相同 `name` 导致 ALSA 编号混乱或 udev 规则冲突。

---

## 九、常见 DTS 错误与调试

| 现象 | 可能原因 |
|------|----------|
| Codec 未 probe | `compatible`/`reg` 错误；I2C 总线 `status` 未 okay |
| 无声但 probe 成功 | `format` 与硬件不符；功放未使能；路由未连接 |
| 采样率设置失败 | `mclk-fs` 错误；SoC 未提供对应 PLL/MCLK |
| 仅单声道 | `playback-channels` 或 dai slot 配置错误 |

调试命令（板端）：

```bash
dmesg | grep -iE "asoc|es8388|i2s|sound"
```

**深入说明**：`deferred probe pending` 往往表示某依赖（时钟、regulator、reset GPIO）尚未就绪，此时单看 Codec 节点看不出问题，需要向上追溯 phandle。`Unknown clock` 类错误说明 `clocks = <&cru XXX>` 中的 `XXX` 在 SoC dtsi 中不存在或拼写错误。部分 BSP 在启动早期用 bootloader 固定了某几路 PLL，若 DTS 又与 U-Boot 重复配置，可能表现为偶发时钟漂移——此类问题需结合芯片手册与 bootloader 日志，已超出纯 DTS 字面调试范围，但 BringUp 报告应记录现象以便架构同事跟进。

---

## 九点五、TDM 与多 slot（扩展场景）

当使用 TDM（时分复用）或多于 2 个 slot 时，除 `format` 外常需配置 `dai-tdm-slot-num`、`dai-tdm-slot-width` 等属性（名称随绑定文档而定）。错误 slot 宽度会导致 **有效位数被截断** 或 **帧长度与 BCLK 不匹配**。若项目从立体声 I2S 升级到多麦阵列，建议在改版前用示波器重新测量 LRCK 周期内 BCLK 个数，与 `slot-num * slot-width` 对照后再写 DTS，避免仅凭旧板子经验复制参数。

---

## 十、实际示例：RK3588 + ES8388

以下为 **示意性** 片段，需与具体 RK3588 参考 dtsi 中时钟、标签对齐后合并使用：

```dts
/ {
    sound_es8388 {
        compatible = "simple-audio-card";
        simple-audio-card,name = "rk-es8388";
        simple-audio-card,format = "i2s";
        simple-audio-card,mclk-fs = <256>;
        simple-audio-card,bitclock-master = <&es8388_cpu>;
        simple-audio-card,frame-master = <&es8388_cpu>;

        es8388_cpu: simple-audio-card,cpu {
            sound-dai = <&i2s0_8ch>;
        };

        simple-audio-card,codec {
            sound-dai = <&es8388>;
        };
    };
};

&i2c4 {
    es8388: es8388@10 {
        compatible = "everest,es8388";
        reg = <0x10>;
        #sound-dai-cells = <0>;
        clocks = <&cru I2S0_MCLKOUT>;
        clock-names = "mclk";
    };
};

&i2s0_8ch {
    status = "okay";
    rockchip,playback-channels = <2>;
    rockchip,capture-channels = <2>;
    pinctrl-0 = <&i2s0_lrck &i2s0_sclk &i2s0_sdi0 &i2s0_sdo0 &i2s0m0_mclk>;
};
```

**注意**：RK3588 上 `i2s0_8ch`、`I2S0_MCLKOUT` 等标签以 **官方内核 dtsi** 为准；合并时删除冲突的旧 `sound` 节点。

---

## 十一、绑定文档查阅与内核版本差异

内核源码树中 `Documentation/devicetree/bindings/sound/` 提供各 Codec、Machine、graph 声卡的绑定说明。阅读时务必对照 **当前内核版本**，因为属性命名会随子系统演进调整（例如时钟、GPIO 从旧式写法迁移到 phandle）。若 BSP 厂商增加私有属性，一般在厂商维护的绑定片段或发布说明中列出。

建议查阅顺序：**SoC 主 dtsi 中的 I2C/I2S 范例 → Codec 专用绑定 → simple-audio-card 通用绑定**。当绑定文档与参考板 DTS 不一致时，以 **可工作的参考板** 为准再开 issue 澄清文档，以免纸上谈兵。

---

## 十二、DTS 变更评审要点

提交设备树补丁前建议互查：电气参数（`reg`、复位极性、电压）与原理图一致；MCLK 父时钟依赖链完整；`pinctrl` 与外设无复用冲突；`simple-audio-card,name` 与既有 Udev、中间件配置不撞名；关键节点带清晰 label 便于多声卡扩展。评审通过后再烧录验证，可减少“本地能编过、硬件不工作”的补丁流入主干。

补充检查项还包括：是否误删了内核 `aliases` 中 `sound0` 指向（若产品脚本依赖）；是否在板级 dts 与 overlay 中 **重复定义** 同一 `sound` 节点导致 `dtb` 后加载覆盖先加载；是否在多核 SoC 上为音频相关中断指定了合理 `interrupts` 属性（少数专用 Codec 芯片带中断脚时）。上述项并非每张板都存在，但评审人可按原理图快速扫一眼决定是否适用。

---

## 小结

DTS 的核心是：**Codec 与 I2S 硬件描述正确，Machine 节点正确声明格式、时钟主从与 DAI 绑定**。BringUp 阶段应以官方绑定文档与同芯片参考板为双基准，完成评审清单后再改 `name`、`reg`、引脚与 `mclk-fs`，并用分层验证命令确认行为与规格一致。
