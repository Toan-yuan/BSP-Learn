# 高通 Sensor 驱动开发

## 一、架构：XML 与内核驱动分工

高通平台 **Sensor** 侧通常采用 **上层 XML 模块描述 + 内核 cam_sensor 驱动** 的组合。**XML**（如 sensor module XML）描述 Sensor 的 **分辨率、帧率、曝光行、增益范围、OTP、融合模式** 等，供 CamX/Chi 与用户空间解析；**内核驱动**（`cam_sensor_module` 或平台变体）负责 **probe、电源时序、I2C/I3C 通信、与 KMD 注册子设备**。

二者必须一致：XML 声明的 **mode** 与驱动里 **res_settings** 不一致会导致开流失败或花屏。版本升级时建议同时 diff XML 与驱动中的 **init/setting** 数组。

## 二、Sensor SDK 与 cam_sensor_module

高通提供 **Sensor Driver SDK** 或参考实现，便于在统一框架下实现 **s_ctrl、stream on/off、probe**。**Probe** 阶段完成 **of_match、GPIO/Regulator、clk** 解析，向 **cam_sensor** 框架注册；**config** 阶段根据选中的 **mode** 写入 **PLL、line_length、frame_length** 等；**stream on** 使能输出时钟与 MIPI，配合 **CSIPHY/CSID** 开始收数。

调试时可借助 **sysfs**、**dmesg** 与 **camx/camx-log** 查看是否成功 **apply setting**，并确认 **slave address**、**I2C bus** 与原理图一致。

## 三、Flash、Actuator、OIS、EEPROM

**Flash**（LED/IR）常作为独立 **subdev** 或通过 **Sensor 联合控制**，需配置 **torch/flash** 电流与 **timeout**，并与 **AE** 统计同步。**Actuator**（VCM）驱动实现 **MOVE_FOCUS、SET_POSITION**，依赖 **AF** 算法下发的 **DAC** 或 **Hall** 闭环。**OIS** 为光学防抖，部分方案通过独立 IC 与 **I2C** 控制，需与 **Gyro** 数据通路协同。**EEPROM** 存储 **模组信息、校准数据**，驱动需在开机或首次打开相机时读取并上报给上层 **Chromatix/OTP** 路径。

## 四、电源序列与 CSIPHY

**电源序列**（Power Sequence）在设备树或驱动中定义 **PON、RESET、MCLK** 的先后与延时；违反时序会导致 **I2C 无应答** 或 **MIPI 不稳定**。**CSIPHY** 配置包括 **Lane 数、速率、Settle Count** 等，需与 Sensor **MIPI timing** 及 **board** 走线匹配；错误配置表现为 **CRC 错误、帧率不稳、竖条**。

## 五、调试方法

常用手段：**（1）** 用 **CCI/I2C 工具** 读寄存器确认 Sensor 是否 alive；**（2）** 降低 **MIPI rate** 或 **Lane** 做交叉验证；**（3）** 抓取 **CSID/IFE RAW** 看是前端还是 ISP 问题；**（4）** 对比 **Reference board** 的 XML 与 DTS。**Log** 中关注 **cam_sensor_stream_on**、**CSIPHY IRQ** 与 **SOT/EOT** 相关报错。

Sensor 驱动开发是 Camera BringUp 的基石，建议与 **DTS、XML、CSIPHY** 同步迭代，避免单点修改。

## 六、I3C、CCI 与速率选择

新平台逐步引入 **I3C** 或更高 **CCI 时钟**，需对照 Sensor 规格书配置 **SCL 频率、开漏/推挽、HDR 模式**。速率过高会在 **长线或连接器阻抗不佳** 时偶发 **NACK**；过低则影响 **快速对焦与曝光收敛**。建议在驱动中提供 **可配置默认速率**，并在 **dts** 中暴露 **cci-master** 绑定关系。**多从设备共享总线** 时，注意 **仲裁** 与 **camera 打开顺序**，避免与 **触摸屏、指纹** 等设备冲突。

## 七、模组 OTP、LSC 与 EEPROM 映射

**EEPROM** 除存放 **模组 ID** 外，常含 **LSC、AWB、PD 校准**。驱动需在 **probe 或首次上电** 读取并缓存，通过 **sysfs 或 vendor ioctl** 暴露给用户空间 **Chromatix 加载器**。若 **页地址、CRC 规则** 与模组厂不一致，会导致 **静默失败**（始终走默认校准），表现为 **边缘偏红、亮度不均**。应在实验室用 **金样模组** 校验 **read 流程**，并在日志打印 **checksum 结果** 便于产线筛查。

## 八、Flash：预闪、测温与安全性

**Flash** 驱动除 **torch/flash 电流档位** 外，还要实现 **timeout、过热保护** 与 **预闪（pre-flash）** 时序，以满足 **红眼减轻** 与 **AE 测光**。与 **PMIC** 的 **OCP、软启动** 配置不当会导致 **大电流瞬间跌落**，引发 **Sensor 掉电复位**。建议在架构评审中明确 **闪光灯最大占空比** 与 **连续拍照降额策略**。

## 九、Actuator、OIS 与闭环校准

**VCM** 驱动要处理 **DAC 线性化、行程限位、温度漂移**；**OIS** 需与 **Gyro Hub** 或 **IMU** 对齐坐标系。**出厂校准数据** 应从 EEPROM 读取并下发到 **OIS 控制器**。调试 **AF 搜峰** 问题时，同时抓取 **lens position、PD 误差、陀螺仪噪声**，避免误判为 ISP 问题。部分项目将 **AF/OIS** 合并在同一 **I2C** 地址映射，需严格遵循模组厂 **寄存器手册**。

## 十、产线测试、老化与驱动开关

量产阶段常在 **MMI** 中调用 **camera HAL 测试接口** 或 **kernel sysfs** 做 **单测、OTP 写入校验**。驱动可预留 **debugfs**（仅 **eng/userdebug**）用于 **寄存器批量读写**，但发布前必须 **编译裁剪**，防止安全审计不通过。**老化测试** 要关注 **温度升高后 MIPI 眼图劣化**，必要时在驱动中实现 **动态降帧或降 Lane rate** 的保护逻辑。

## 十一、兼容性：模组混料与批次差异

量产中常见 **Sensor 批次、镜头镀膜、滤光片** 微差导致 **同一软件在不同批次上 AWB 偏移**。驱动与 XML 层可引入 **模组版本号** 与 **最小校准数据集** 分支；EEPROM **layout** 变更必须 **双向兼容** 读取。对 **二供模组** 要单独建立 **验证矩阵**，不可假设寄存器初始化完全一致。**RMA 机** 回流分析时，保留 **模组序列号与软件版本** 关联，有助于判断是 **来料** 还是 **软件回归**。

## 十二、安全与权限：debug 接口治理

**Engineering** 版本常打开 **寄存器读写、压力测试 ioctl**，发布前必须 **编译开关** 关闭或 **SELinux** 拒绝。**EEPROM 写** 路径要有 **权限校验**，防止恶意应用 **刷坏校准**。与 **Factory** 工具对接时，使用 **签名命令** 或 **受限 UID**，避免 **产线误操作** 大面积损坏数据。

## 十三、文档化模板建议

建议为每个新项目建立 **Sensor 一页纸**：**供电轨列表、上电时序图、I2C 拓扑、默认 mode 表、OTP 映射、已知坑（如某温度点需延长 reset）**。驱动 **Readme** 中写明 **如何抓取 cci dump**、**如何切换 test pattern**。这些文档在 **人员交接、供应商扯皮、客诉分析** 场景下回报极高。

## 十四、与工厂、产测、售后协同

**工厂烧录、校准工位** 依赖稳定 **I2C/EEPROM 驱动** 与 **超时重试策略**；驱动层应提供 **可读错误码** 便于 MES 采集。**售后 RMA** 常见 **镜头进灰、防抖失效**，软件侧要保留 **最后一次成功对焦参数、OIS 状态** 的 **日志开关**（注意隐私脱敏）。**区域法规** 对 **激光对焦、红外补光** 有功率限制，XML 与驱动中的 **duty 上限** 需可配置。**备件市场非原厂模组** 可能导致 **OTP 不匹配**，软件需 **优雅降级** 而非 **直接 panic**。

## 十五、小结

高通 Sensor 生态是 **XML 能力描述、内核 cam_sensor 框架与外设驱动** 的合体：任何一环与硬件或数据手册不一致都会在像素或控制通路上放大。团队应维护 **模组配置清单**、**一页纸模板** 与 **工厂/售后接口约定**，覆盖 **供电、总线、OTP、闪光灯、对焦、OIS、批次兼容、安全治理与降级策略**，并在每次改版做 **diff 评审**。如此可在人员流动、供应链波动与售后压力下仍保持 BringUp 效率、问题可追溯与量产质量稳定。
