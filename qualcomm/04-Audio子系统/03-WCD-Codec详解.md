# WCD Codec 详解

## 一、WCD9380、WCD9385、WCD9395 系列对比

**WCD9380** 与 **WCD9385** 常见于近年旗舰与中高端平台，在 **ADC 动态范围、DAC 底噪、耳机输出摆幅、D 类接口** 上相对前代有提升；具体 **SNR、功耗、封装** 差异需查阅对应 **Data Sheet** 与 **QRD 参考设计**。**WCD9395** 面向更新一代平台，可能在 **SoundWire 通道数、内置处理、耳机驱动能力** 上进一步增强，并与 **WSA 智能功放** 协同更紧密。选型时要同时考虑 **PMIC 配套、主板面积、耳机孔方案（3.5 mm / Type-C 数字 / 无孔）** 与 **认证（Hi-Res、通话认证）**。

## 二、WCD 硬件架构要点

**ADC 路径**：**DMIC（PDM）** 与 **AMIC（模拟麦）** 经 **PGA、高通滤波** 进入 **Σ-Δ ADC**；**多路麦克风** 支持 **立体声录音、波束成形、ANC 反馈**。**DAC 路径**：**立体声主通路** 驱动 **耳机或线路输出**；与 **扬声器** 常通过 **WSA** 或 **外置 D 类** 连接。**PA（功率放大）** 部分集成或外置取决于方案。**MBHC（Multi Button Headset Control）** 负责 **耳机按键、类型识别（三段/四段）、插入检测**。**MAD（Mic Activity Detection）** 等特性用于 **低功耗语音唤醒** 路径。

## 三、SoundWire 与 SLIMBUS 接口

新平台更多采用 **SoundWire（MIPI SWR）**：**单总线多从设备**、**可寻址寄存器映射**、相对 **SLIMBUS** 更高的 **带宽与扩展性**。**SWR Master** 位于 **SoC 或 PMIC 侧**，**Codec、WSA** 为 **Slave**。BringUp 要核对 **SWR 时钟、帧长、设备地址** 与 **DTS** 一致；**probe 顺序** 错误会导致 **子设备未枚举**。**SLIMBUS** 在老平台仍常见，调试方法类似，但 **拓扑工具链** 不同。

## 四、WCD 驱动架构：regmap、IRQ、Jack

**ASoC** 框架下，WCD 驱动通常拆分 **Codec DAI、Codec Driver、Machine Driver、DSP 拓扑**。寄存器访问经 **regmap**，支持 **cache、volatile、batch**。**IRQ** 处理 **插拔、按键、过温、短路保护**。**Jack 检测** 需配置 **debounce、湿电流、阻抗阈值**，以区分 **耳机、耳机麦、线控按键**。Type-C **音频配件** 可能走 **Alt Mode**，驱动要与 **Type-C 栈** 协同。

**DAPM（Dynamic Audio Power Management）** 控制 **widget 电源节点**，错误 **route** 会导致 **通路无声或额外功耗**。**Widget 连接** 要与 **硬件原理图** 一字不差对齐。

## 五、Codec 调试方法

**（1）寄存器对比**：与 **QRD golden 值** 在 **同 use case** 下 diff。**（2）信号追踪**：**示波器** 看 **BCLK/LRCK/MCLK**；**万用表** 看 **偏置电压**。**（3）旁路验证**：用 **tinymix** 切换 **direct path** 判断问题在 **DSP** 还是 **Codec**。**（4）热与电源**：**纹波、地弹** 会引入 **底噪与谐波**。

## 六、音频通路配置：UCM 与 tinymix

**UCM（Use Case Manager）** 文件描述 **Verb、Device、Modifier**，把 **Android use case** 映射到 **mixer 控件组合**。**tinymix** 列出 **kcontrol**，用于 **手工实验**。发布前 **UCM** 要与 **PAL/ACDB** 一致，否则 **音量曲线、设备切换** 会异常。建议维护 **「use case → tinymix 脚本」** 便于客诉复现。

## 七、扬声器保护与智能功放 WSA

**WSA883x** 等 **智能功放** 通过 **IV sense** 估计 **温度与位移**，配合 **保护算法** 防止 **破音与烧毁**。**箱体参数** 与 **滤波器** 需 **声学团队** 标定。调试 **大音量失真** 时，同时检查 **电池内阻、VBAT droop** 与 **DRC 设置**。

## 八、ESD、EOS 与产线测试模式

**耳机座、USB 口** 易受 **ESD** 冲击，**Codec** 需正确配置 **过压保护、限流、检测脚滤波**。**产线 MMI** 常调用 **loopback、固定频率播放**，要在 **驱动** 中提供 **安全音量上限**，避免 **产线误操作损伤扬声器**。**FLT（Factory Line Test）** 与 **正常播放路径** 的 **widget 序列** 应分离，防止 **测试残留状态** 流入用户模式。

## 九、多 Codec、分体式 PMIC 与板级坑

部分高端方案采用 **主 Codec + 辅助 Codec/编解码器** 或 **分体式 PMIC**，**Machine Driver** 要正确声明 **DAI link 绑定** 与 **时钟提供者**。**MCLK 复用** 错误会导致 **录音谱线出现镜像频率**。**地分割** 不当会在 **耳机模式** 下引入 **嗡嗡声**，需硬件与软件 **AGND/DGND** 策略一致。

## 十、文档与交付物

建议交付：**寄存器初始化脚本、UCM、mixer 说明表、已知噪声点列表、ESD 整改记录**。客诉分析时 **优先复现 tinycap/tinyplay**，再上升到 **Framework**，可显著减少 **无结论来回**。

## 十一、小结

WCD 系列 Codec 是 **模拟前端/后端 + 数字控制 + 总线接口** 的综合体：**SoundWire/SLIMBUS** 决定连接方式，**ASoC/regmap/IRQ** 决定软件可控性，**UCM/tinymix** 决定上层体验。**产线安全、ESD、多芯片时钟地** 是量产期高频痛点。BringUp 以 **参考机寄存器集** 为基线，以 **示波器与旁路实验** 为手段，以 **UCM、ACDB、交付表** 同步为交付标准，可系统降低 **无声、噪声、插拔异常** 类问题密度并缩短客诉闭环。
