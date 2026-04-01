# Camera Bring Up Checklist

## 使用说明

每完成一项验证，勾选对应的 checkbox。建议按顺序执行，前一阶段通过后再进入下一阶段。

---

## Phase 0: 准备阶段

### 资料准备
- [ ] 获取 Sensor Datasheet
- [ ] 获取 Sensor 初始化寄存器列表（全局 + 各 Mode）
- [ ] 获取模组规格书（引脚定义、电源需求）
- [ ] 获取硬件原理图
- [ ] 确认 Chip ID 寄存器地址和期望值
- [ ] 确认 I2C 从设备地址
- [ ] 确认上电时序要求
- [ ] 确认 MCLK 频率

### 开发环境
- [ ] 内核编译环境就绪
- [ ] 调试工具准备（v4l2-ctl, media-ctl, i2c-tools）
- [ ] adb / ssh 到设备的连接正常
- [ ] 串口 console 可用（推荐）

---

## Phase 1: DTS 配置

- [ ] Sensor I2C 节点已添加
- [ ] compatible 字符串正确
- [ ] I2C 地址正确
- [ ] MCLK 时钟源配置正确
- [ ] MCLK 频率配置正确
- [ ] AVDD regulator 配置正确
- [ ] DVDD regulator 配置正确
- [ ] IOVDD regulator 配置正确
- [ ] Reset GPIO 配置正确（极性）
- [ ] PWDN GPIO 配置正确（极性）
- [ ] CSI endpoint 配置正确
- [ ] data-lanes 数量和顺序正确
- [ ] link-frequencies 值正确
- [ ] remote-endpoint 连接正确
- [ ] 所有相关节点 status = "okay"
- [ ] DTS 编译无错误

---

## Phase 2: 驱动准备

- [ ] 驱动源文件已添加到内核源码树
- [ ] Makefile 已更新
- [ ] Kconfig 已更新
- [ ] 内核配置已开启对应选项
- [ ] 编译无错误、无严重 warning
- [ ] 模块/内核镜像已部署到设备

---

## Phase 3: I2C 验证

- [ ] `i2cdetect` 能扫描到 Sensor 地址
- [ ] Chip ID 读取正确
- [ ] 驱动 probe 成功（dmesg 确认）
- [ ] `/dev/v4l-subdevX` 设备节点已创建
- [ ] `/dev/videoX` 设备节点已创建
- [ ] `/dev/mediaX` 设备节点已创建

---

## Phase 4: Pipeline 验证

- [ ] `media-ctl -p` 显示正确的拓扑
- [ ] Sensor entity 已注册
- [ ] Sensor → CSI link 已建立
- [ ] CSI → ISP link 已建立（如有）
- [ ] ISP → Video Device link 已建立
- [ ] 所有 link 状态为 ENABLED
- [ ] Pad 格式配置无报错

---

## Phase 5: 测试图案出图

- [ ] 测试图案使能成功
- [ ] `VIDIOC_S_FMT` 设置格式成功
- [ ] `VIDIOC_REQBUFS` 分配 buffer 成功
- [ ] `VIDIOC_STREAMON` 启动流成功
- [ ] 成功采集到帧数据
- [ ] 帧数据大小正确
- [ ] Color Bar 图案颜色正确
- [ ] 无花屏、拉丝现象
- [ ] 帧率正确

---

## Phase 6: 实际出图

- [ ] 关闭测试图案后能正常出图
- [ ] 图像颜色基本正常
- [ ] 图像无明显偏移
- [ ] 图像无明显噪声异常
- [ ] 帧率稳定

---

## Phase 7: 控制功能验证

### 曝光控制
- [ ] 设置最小曝光值有效
- [ ] 设置最大曝光值有效
- [ ] 中间值曝光变化线性
- [ ] 曝光范围正确（与 VBLANK 联动）

### 增益控制
- [ ] 模拟增益控制有效
- [ ] 数字增益控制有效（如支持）
- [ ] 增益范围正确

### 翻转/镜像
- [ ] 水平翻转有效
- [ ] 垂直翻转有效
- [ ] 翻转后 Bayer 格式正确更新

### 测试图案
- [ ] 所有测试图案模式可用

### 帧率控制
- [ ] VBLANK 控制有效
- [ ] 帧率随 VBLANK 正确变化

---

## Phase 8: 多 Mode 验证

- [ ] Mode 0: ______×______ @______fps ✓
- [ ] Mode 1: ______×______ @______fps ✓
- [ ] Mode 2: ______×______ @______fps ✓
- [ ] Mode 间切换正常
- [ ] 切换后格式和帧率正确

---

## Phase 9: 稳定性验证

- [ ] 连续采集 1000+ 帧无异常
- [ ] Stream on/off 循环 100+ 次无异常
- [ ] 模块 insmod/rmmod 循环 50+ 次无异常
- [ ] 不同 Mode 交替切换 50+ 次无异常
- [ ] 长时间运行（>30 分钟）稳定
- [ ] Suspend/Resume 后正常恢复
- [ ] 无内存泄漏（监控 /proc/meminfo）
- [ ] 无内核 WARNING/BUG 日志

---

## Phase 10: 性能验证

- [ ] 最高分辨率帧率达标
- [ ] MIPI 误码率可接受（< 10^-12）
- [ ] CPU 占用率合理
- [ ] DMA 传输效率正常
- [ ] 3A 统计数据正常输出（如适用）

---

## 签署

| 项目 | 内容 |
|------|------|
| 验证人 | ______________ |
| 日期 | ______________ |
| Sensor 型号 | ______________ |
| 平台 | ______________ |
| 内核版本 | ______________ |
| 验证结果 | □ PASS  □ FAIL |
| 备注 | ______________ |
