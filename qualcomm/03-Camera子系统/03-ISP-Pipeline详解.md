# ISP Pipeline 详解（IFE、BPS、IPE、OFE）

## 一、IFE：Image Front End

**IFE** 位于 CSID 之后，是 ISP 流水线的最前端之一。常见功能模块包括：**BLS**（Black Level Subtraction）扣除黑电平；**Demosaic** 将 Bayer 转为 RGB；**BPC**（Bad Pixel Correction）修复坏点；**ABF**（Adaptive Bayer Filter）在 Bayer 域降噪；**HDR** 相关处理在多曝光融合流程中与 Sensor/短长帧配合；**Rolloff** 补偿镜头渐晕；**WB**（White Balance）应用白平衡增益；**GTM**、**Gamma** 等完成色调与亮度映射；**BH**ist 等 **统计模块** 为 3A（AE/AWB/AF）提供直方图与区域统计。

IFE 的输出可为后续 BPS/IPE 提供 Bayer 或已部分插值的中间格式（依平台与 Usecase 而定）。调优时需区分「Sensor 输出 Raw 特性」与「IFE 模块顺序」，错误关闭某统计会导致 AE 闪烁或 AWB 偏色。

## 二、BPS：Bayer Processing Segment

**BPS** 专注于 **Bayer 域** 的深层处理，常见于高像素拍照路径：进一步降噪、细节增强、部分 **HDR** 或 **Motion Filter** 相关处理。BPS 与 IFE 分工随代际变化，部分平台将重负载 Bayer 处理下沉到 BPS 以降低 IFE 压力。配置错误时易出现涂抹过重或细节丢失，需结合 **Chromatix** 中 BPS 相关参数与场景开关调试。

## 三、IPE：Image Processing Engine（NPS + PPS）

**IPE** 在 **RGB/YUV** 域工作，通常分为 **NPS**（Noise Processing Segment）与 **PPS**（Post Processing Segment）。NPS 侧重时域/空域降噪、边缘保护；PPS 侧重色彩矩阵、饱和度、锐化、Gamma 与局部对比度等。IPE 还常承担 **缩放**、**旋转** 以及与 **UBWC** 压缩格式的协同。预览与拍照可能走不同 IPE 配置或不同 Pass，需注意 **Stripe** 与超大分辨率下的 **Tile** 处理边界。

## 四、OFE：新一代光学前端

**OFE** 在较新平台中作为 **IFE 的演进或补充**，用于更高效地承接 Sensor 输出、与多摄/多管道协同。具体模块划分需查阅对应 **SMxxxx** 平台文档。BringUp 时若混淆 IFE 与 OFE 的启用条件，可能导致无法出图或能力集与 HAL 声明不一致。

## 五、ISP 调优：Chromatix 与 Camera Tuning

**Chromatix** 是高通 ISP 参数的核心载体，以结构化数据描述各模块在不同 **Lux Index、色温、场景** 下的曲线与开关。**Camera Tuning** 流程一般包括：实验室 **Light Box** 与 **Chart** 采集、使用 **QACT** 等工具导入、拟合 **AWB/CCM、Gamma、NR、Sharpening**，再在实机多场景回归。

调优原则：**先线性区与色彩准确，再降噪与锐化**；避免为压噪过度牺牲纹理；多摄需统一 **色彩一致性** 与 **亮度匹配**。参数下发路径需确认经 **ACDB/Chi** 或厂商私有路径与运行时 **Use Case** 一致，否则会出现「工具里好、手机上差」的现象。

## 六、模块依赖与调优顺序建议

实际调优建议遵循 **由前向后、先线性后风格化** 的原则：**BLS、Demosaic 之前** 先确认 **Sensor Black Level** 与 **OTP**；**WB、CCM** 之后再动 **Gamma、LUT**；**NR、Sharpening** 放到中后段，并避免与 **Demosaic 强度** 反复打架。若 **BHIST、AWB 统计** 窗口被裁剪错误，会出现 **室内偏蓝、室外偏黄** 等难以用单一 CCM 修正的问题。拍照与预览若共用部分模块参数，要注意 **Lux Index 切换边界** 上的 **闪烁**，可通过 **迟滞区间** 与 **时间平滑** 缓解。

## 七、BPS 与 IFE 分工的平台差异

不同 **骁龙代际** 上 **IFE/BPS** 能力划分可能调整：有的平台将 **Motion Filter、HDR 多帧** 主要放在 BPS，有的则在 IFE 内完成更多 **Bayer NR**。移植 Chromatix 时 **不可直接拷贝** 旧平台参数文件，应使用高通提供的 **迁移工具** 并对照 **Release Note** 检查 **模块开关位**。错误假设会导致 **细节发糊** 或 **功耗异常升高**。阅读 **KMD 侧 ISP context** 日志可确认当前帧实际启用了哪些 **HW block**。

## 八、IPE：Stripe、Tile 与超大分辨率

高像素传感器在 **IPE** 上常采用 **Stripe 或 Tile** 分块处理，边界处若 **overlap、blend** 参数不佳，会出现 **竖条接缝** 或 **局部锐化突变**。调试时可 **降低输出分辨率** 验证是否为分块问题；若是，需在 **Chromatix IPE** 中调整 **stripe overlap** 相关项或更新 **FW 推荐值**。**旋转、镜像** 与 **EIS** 同时开启时，注意 **crop region** 与 **active array** 的坐标系一致，否则 **AF 窗口** 与 **人脸检测** 会对不齐。

## 九、OFE 与多管道协同

在支持 **OFE** 的平台上，**Sensor Mode、CSID 输出格式、OFE 输入契约** 必须对齐。部分 **Use Case** 会走 **OFE→IPE** 捷径以减少延迟，若 HAL 仍按旧路径声明 **最大尺寸**，会在 **CTS/SensorTest** 中失败。文档化每个 **Stream use case** 对应的 **ISP 段组合**（如 **预览：IFE+IPE，拍照：IFE+BPS+IPE**）有助于系统与算法团队统一预期。

## 十、Chromatix 版本管理与实机验证

Chromatix 常以 **二进制 blob** 或 **加密包** 形式下发，应与 **相机 APK、Chi、HAL** 版本绑定 **Git 标签**。实机验证需覆盖 **高低色温、室内外、逆光、点光源、夜景、运动场景**；录像还需 **不同帧率、EIS 开关、变焦倍率**。若实验室内 **Chart** 结果好而实拍差，优先检查 **AE 目标亮度、肤色保护、HDR 色调映射** 是否与 **品牌风格** 冲突。

## 十一、录像、EIS 与 IPE 负载

**录像** 路径常在 **预览分辨率** 与 **编码器** 之间插入 **EIS（电子防抖）** 或 **第三方稳像**，会改变 **有效裁剪区域** 与 **延迟预算**。**IPE** 在 **60fps、HDR10、多摄切换** 下负载陡增，可能出现 **热降频** 导致 **帧率下跌**。调优时要把 **功耗曲线** 与 **画质曲线** 放在同一张表上评估，并在 **Thermal** 策略中定义 **降级顺序**（如先关锐化、再降 NR、再降分辨率）。**VFR** 与 **慢动作** 还需核对 **Sensor 行时间与 VBLANK**，否则 **AE 不稳定**。

## 十二、主观评测与客观指标结合

除 **MTF、SNR、色彩误差** 等客观指标外，建议建立 **主观评分表**（肤色、树叶纹理、夜景噪声纹理、天空断层）。**ABF、LTM、局部对比度** 极易在 **Chart** 上得高分却在实拍中显「塑料感」。可固定 **黄金样张集** 做版本对比。**多摄一致性** 要用 **同场景拼图** 检查 **白点与饱和度跳变**。将 **问题截图 + 对应 Chromatix 版本 + Lux Index** 关联存档，可大幅缩短回归周期。

## 十三、与算法团队的数据接口

若 **NPU/GPU** 侧做人像分割、夜景多帧，需明确 **输入是 RAW、YUV 还是压缩格式**，以及 **时间戳、旋转、裁剪** 是否与 **ISP 输出一致**。**算法回流** 再经 **IPE** 叠加时，注意 **位深、色域、range（full/limited）** 一致，否则会出现 **边缘色彩晕圈**。在架构评审中把 **ISP 段输出契约** 写成表，可减少跨团队返工。

## 十四、常见问题速查表（画质类）

**整体发灰**：查 **Gamma、LTM、AE 目标**。**肤色蜡黄**：查 **肤色保护矩阵、色温拐点**。**夜景涂抹**：查 **NR 强度、运动检测、快门下限**。**文字边缘彩边**：查 **Sharpen、CAC、Demosaic**。**广角边缘噪声大**：查 **Rolloff、LSC、边缘 NR 分区**。**变焦切换色彩跳变**：查 **多摄 CCM 匹配、SAT Metadata**。将本表打印贴在调试工位，可减少 **「凭感觉拧参数」** 的随机性。

## 十五、小结

IFE、BPS、IPE、OFE 构成高通 ISP 的主干；理解各段域（Bayer/RGB/YUV）与统计依赖，有助于分层排查画质问题。与 Sensor、CSID、HAL Stream 格式对齐是 Pipeline 正确运行的前提。结合平台代际差异、分块处理、录像与热设计、客观与主观评测、算法接口契约与画质速查表，才能在分辨率、功耗、延迟与观感之间取得可持续的平衡，并支撑后续 OTA 与多项目复用。
