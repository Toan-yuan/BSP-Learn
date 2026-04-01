# DSI 与 DP 驱动

## 一、DSI 控制器：msm_dsi_host

**DSI（Display Serial Interface）** 控制器驱动（如 **msm_dsi_host**）负责 **HS/LP 模式切换、Packet 发送、Video/Command Mode 时序**。**Command Mode** 下通过 **TE（Tearing Effect）** 同步 **GRAM 写入**；**Video Mode** 下 **CRTC** 直接驱动 **像素流**。驱动需正确配置 **lane 数、速率、color format、burst/non-burst**。**PLL** 与 **byte clk、esc clk** 关系要满足 **面板与 PHY** 规格。

**ESD（静电检测）** 可通过 **读面板寄存器** 或 **硬件 TE 异常** 触发 **恢复流程**：**reset、重新 init、重新 ModeSet**。错误的 **ESD 策略** 会导致 **闪屏或误恢复死循环**。

## 二、DSI PHY：工艺节点与配置

**DSI PHY** 随 **7 nm、5 nm、4 nm** 等工艺迭代，**时序参数、阻抗校准、驱动强度** 不同。**DTS** 中 **phy-type、supply、reg setting** 要与 **参考设计** 一致。**skew、pre-emphasis** 等 **均衡参数** 影响 **EMI 与眼图**。BringUp 时常用 **示波器** 看 **CLK/Data lane**，配合 **PHY 寄存器 dump**。

## 三、DSI Panel 驱动适配

**Panel Driver**（DRM **panel-simple** 或 **自定义驱动**）提供 **`prepare`、`enable`、`disable`、`unprepare`** 钩子，内嵌 **上电时序、复位 GPIO、初始化命令序列（DCS）**。**延时** 不足会导致 **随机不出图**。**双 DSI（双屏、折叠内屏外屏）** 要区分 **master/slave** 与 **同步模式**。

**DSC（Display Stream Compression）** 在 **源端** 将 **RGB** 压缩后经 **DSI** 传输，**Panel** 侧 **集成 DSC Decoder**。需匹配 **slice width/height、bitrate、version**。**错误 DSC 参数** 表现为 **块状噪声或整条花屏**。

## 四、DP / eDP 控制器

**DP** 驱动实现 **Link Training（CR/CLK recovery、EQ）**、**Lane 数与速率协商**、**AUX 通道读写 DPCD**。**eDP** 多用于 **内屏**，时序类似但 **电源管理** 更敏感。**MST（Multi-Stream）** 与 **Hub** 在部分产品需要，复杂度显著上升。

**HDCP**、**内容保护** 在 **DP/HDMI** 上与 **TrustZone/GPU** 协同。**HDMI 转接** 可能经 **DP Alt Mode + LSPCON**，问题定位要 **分层**。

## 五、DP Link Training 与稳定性

**Training 失败** 常见原因：**线缆质量、连接器阻抗、EMI、VOLT swing/pre-emphasis 上限不足**。驱动需实现 **fallback**：**降 lane、降速率、重试**。日志中关注 **LTTPR、DPCD 地址**。**热插拔** 要 **debounce** 与 **重新训练**。

## 六、HDMI / DP 音频

**音频 InfoFrame** 与 **视频 timing** 绑定。**ADSP/AFE** 侧要选择 **与显示兼容的采样率策略**，否则 **A/V 不同步**。切换 **分辨率/刷新率** 时，**音频路由** 需 **重配**。

## 七、DSC 与带宽优化

**DSC** 降低 **线速率与功耗**，但增加 **两端 IP 复杂度**。要在 **画质主观评测** 与 **带宽节省** 间折中。**多区域 OSD + 视频** 场景注意 **压缩格式兼容矩阵**。

## 八、电源轨、电平转换与连接器

**面板 AVDD、IOVCC、ELVSS** 等 **上电顺序** 与 **纹波** 影响 **Flicker 与竖带**。**电平转换器** 若 **边沿过缓** 会导致 **高速误码**。**板对板连接器** 在 **折叠设备** 上为 **高故障点**，需 **冗余检测与训练重试**。

## 九、工厂测试与 OTP/Demura

部分 **AMOLED** 在 **模组厂** 烧录 **Demura、OTP**，手机端需 **匹配校验**。**MTP 读写** 失败会导致 **亮度不均**。产线 **MMI** 要点亮 **纯色、网格、渐变**；软件需提供 **安全亮度上限**。

## 十、EMI、时钟扩散与展频

**MIPI 时钟扩散** 与 **CPU/GPU 展频** 可能 **互相干扰**，表现为 **特定负载下闪线**。需 **屏蔽、阻抗控制** 与 **软件避开敏感频点** 协同。

## 十一、长电缆、扩展坞与兼容性矩阵

**DP 扩展坞、转接头** 质量参差不齐，需在 **兼容性列表** 中维护 **通过/失败设备**。**长线缆** 可能需 **限制最高模式** 或 **关闭 DSC**。**USB4/TB** 与 **DP Alt Mode** 交织时，**BIOS/EC** 也可能影响 **外显枚举**，手机侧 **Type-C DisplayPort** 同理要测 **正插反插、壳体接地**。

## 十二、小结

**DSI** 侧重 **面板时序、PHY、DCS、ESD、电源与连接器**；**DP/eDP** 侧重 **Training、DPCD 与链路鲁棒性**；**DSC** 影响 **两端与带宽**；**产线 Demura/OTP** 影响 **均匀性**；**外设线缆** 决定 **用户体验下限**。BringUp 以 **参考 PHY + 金样命令集** 为基线，以 **示波器、训练日志、MMI 图样、兼容性矩阵** 为证据，可系统解决 **点不亮、闪屏、花块、竖带** 等问题。
