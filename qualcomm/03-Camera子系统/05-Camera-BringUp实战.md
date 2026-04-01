# 高通 Camera BringUp 实战

## 一、整体流程

**Camera BringUp** 建议按阶段推进：**硬件原理图与模组资料核对** → **内核 DTS（GPIO、Regulator、I2C、时钟）** → **Sensor XML 与驱动** → **CSIPHY/CSID 通流** → **IFE 出图** → **完整 Pipeline 与 HAL** → **Chromatix 基础调优** → **多摄与压力测试**。

每一阶段保留 **最小可复现配置**（如固定分辨率、单 Lane），便于回退定位。

## 二、文档与工具

必备资料：**平台 Camera 集成指南、Sensor 数据手册、模组厂 Layout、MIPI 时序、OTP 说明**。工具包括：**ADB、高通相机日志、QACT/Chromatix、示波器/逻辑分析仪（MCLK/RESET）**、可选 **CSI 分析仪**。内部项目还需 **BSP 发布说明** 与 **已知问题列表**。

## 三、XML 与 DTS

**XML** 配置 Sensor **mode、capability、OTP、CSIPHY 索引**；与 **Chi/CamX** 拓扑引用一致。**DTS** 声明 **cci/i2c、reset、pwdn、clk、supply**，`status = "okay"` 与 **pinctrl** 需在 BringUp 早期验证。常见错误：**I2C 地址错误、GPIO 极性反、MCLK 频率与 Sensor 要求不符**。

## 四、CSIPHY、CSID、IFE 验证

先在内核或测试节点 **仅开 RAW 路径**：确认 **CSIPHY settle、lane mapping** 正确；**CSID** 无 **CRC/ECC** 风暴；**IFE** dump 的 RAW 宽高与 **embedded line** 符合预期。再打开 **YUV 预览**，检查 **UBWC、stride** 与 **Gralloc** 格式。

## 五、Chromatix 基础调优

首版可加载 **参考机或默认 Chromatix**，重点校正 **黑电平、AWB 灰点、Gamma**，避免 **过曝死白、整体偏绿/红**。待通路稳定后再做 **NR/Sharpness** 细化。

## 六、常见问题排查

- **I2C**：无应答查供电、地址、上拉、CCI 速率。
- **MIPI**：花屏/断流查 **Rate、Settle、Skew、连接器**。
- **ISP**：偏色查 **Bayer order、Chromatix**；噪声查 **增益与 NR**。
- **Format**：Stride 错误、HAL 与内核 **fourcc** 不一致导致 **绿屏/碎块**。
- **Color**：CCM、Gamma 与 **Sensor RGB sequence** 不匹配。

BringUp 本质是 **分层证明数据正确**：从 **电气→寄存器→RAW→YUV→应用** 逐级闭环，文档化每一步的 **寄存器快照与截图**，可显著缩短后续机型迁移周期。

## 七、检查清单：从原理图到量产

建议打印以下清单逐项勾选：**（1）** Sensor **供电序、纹波、上电时间** 符合数据手册；**（2）** **MCLK** 频率与 **SRC 分配** 正确；**（3）** **I2C/I3C** 上拉、ESD 器件未过度拉偏总线；**（4）** **MIPI 走线、阻抗、连接器** 通过 SI 评审；**（5）** **DTS** 中 **cci、gpio、clk、supply** 与 **XML slaveInfo** 一致；**（6）** **OTP/EEPROM** 读写校验通过；**（7）** **闪光灯、对焦、OIS** 子设备枚举成功；**（8）** **HAL3** 枚举的 **StreamCombination** 与 **CamX Topology** 一致；**（9）** **CTS/VTS** 相机相关项与 **压力测试**（连续预览、切换、温度）通过。

## 八、工具链组合与抓包习惯

除 ADB 外，建议固定使用 **高通相机日志解析脚本**、**Chromatix 对比工具**、**示波器模板**（MCLK/RESET/MIPI LP）。遇到 **MIPI** 疑难，可借 **逻辑分析仪** 看 **Lane state**；遇到 **ISP** 疑难，先 **dump RAW/YUV** 再决定调 **XML 还是 Chromatix**。团队应约定 **log 打包格式**（含 **build fingerprint、dmesg、camx log、问题录像**），减少往返沟通。

## 九、LK 与早期启动对相机的占用

部分项目在 **LK** 或 **早期内核** 阶段初始化 **显示或相机** 用于 **开机 Logo**。若与 Android **HAL** 复用 **GPIO/时钟**，可能出现 **二次初始化冲突**。要明确 **MCLK、reset 主控权**，必要时 **软复位** 或 **refcount**。此类问题常表现为 **首次开相机失败、第二次正常**。

## 十、多摄与产线一致性

多摄机型要分别对 **广角、主摄、长焦** 建立 **最小可工作配置**，再叠加 **融合 Topology**。产线需 **分 SKU 校验镜头批次**，避免 **LSC 混用**。若某颗 Sensor **OTP 缺项**，软件需 **降级策略**（限模式或限帧率），并在 **发布说明** 写明。

## 十一、回归与知识沉淀

每轮 **BSP 升级** 后执行 **相机专项回归**：**冷启动、热启动、压力、低电、高温、通话中拍照、旋转、多应用抢占**。将 **问题根因** 归为 **硬件、驱动、XML、ISP、HAL、算法** 六类并季度复盘。维护 **Wiki** 链接本文各节，便于新人培训。

## 十二、小结

高通 Camera BringUp 跨硬件、内核、BSP、算法：**文档与工具** 提效，**分层验证** 保质，**清单与回归** 保量产。坚持「每层有证据、变更可追踪」，才能把攻关变成可复制能力。
