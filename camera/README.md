# Camera 驱动知识库

> 系统性的 Camera 驱动开发学习资料，涵盖基础原理、驱动框架、Sensor 开发、ISP Pipeline、Bring Up 流程及调试技巧。

## 目录结构

```
camera-learn/
├── 01-基础知识/
│   ├── 01-Camera硬件架构.md          # 模组结构、Lens/Sensor/ISP 硬件组成
│   ├── 02-图像传感器原理.md           # CCD vs CMOS、Bayer 阵列、像素结构
│   └── 03-Camera接口协议.md           # MIPI CSI-2、I2C、SPI、MCLK 等
│
├── 02-驱动框架/
│   ├── 01-V4L2框架详解.md             # Video4Linux2 子系统架构
│   ├── 02-Media-Controller框架.md     # Media Entity、Pad、Link 概念
│   └── 03-Subdev与控制流.md           # V4L2 Subdev、Control、Event 机制
│
├── 03-Sensor驱动开发/
│   ├── 01-Sensor驱动结构.md           # 驱动代码框架、probe/remove 流程
│   ├── 02-I2C寄存器操作.md            # 寄存器读写、初始化序列
│   ├── 03-分辨率与帧率配置.md          # Mode 配置、PLL 计算、Timing 参数
│   └── 04-Sensor控制功能.md           # 曝光/增益/白平衡/Flip 等控制
│
├── 04-ISP与图像Pipeline/
│   ├── 01-ISP基础概念.md              # ISP 功能模块概述
│   ├── 02-3A算法概述.md               # AE/AF/AWB 算法原理
│   └── 03-图像Pipeline架构.md         # 数据流、Buffer 管理、Pipeline 拓扑
│
├── 05-BringUp流程/
│   ├── 01-BringUp准备工作.md          # 硬件确认、资料收集、环境搭建
│   ├── 02-DTS配置详解.md              # Device Tree 节点配置
│   ├── 03-驱动代码适配.md              # 驱动移植与适配步骤
│   ├── 04-点亮验证流程.md              # 从上电到出图的完整验证
│   └── 05-BringUp-Checklist.md        # Bring Up 检查清单
│
├── 06-调试与问题排查/
│   ├── 01-常用调试工具.md              # v4l2-ctl、media-ctl、debugfs 等
│   ├── 02-常见问题与解决方案.md         # FAQ：不出图、花屏、帧率异常等
│   └── 03-Log分析技巧.md              # dmesg、trace、抓包分析
│
├── 07-平台参考/
│   ├── 01-Qualcomm-Camera架构.md      # Qualcomm CamX/Chi 架构参考
│   ├── 02-MTK-Camera架构.md           # MTK ISP 架构参考
│   └── 03-其他平台参考.md              # Rockchip、Allwinner、Samsung 等
│
└── 08-参考资料/
    └── 参考链接与文档.md               # 官方文档、社区资源、推荐书籍
```

## 学习路径建议

### 入门路径（1-2 周）
1. **基础知识** → 了解 Camera 模组硬件构成和成像原理
2. **接口协议** → 掌握 MIPI CSI-2、I2C 等核心接口
3. **V4L2 框架** → 理解 Linux Camera 子系统架构

### 进阶路径（2-4 周）
4. **Sensor 驱动** → 学习 Sensor 驱动编写全流程
5. **ISP Pipeline** → 理解图像处理链路
6. **Bring Up 流程** → 掌握从零点亮 Camera 的完整步骤

### 高级路径（持续积累）
7. **平台架构** → 深入特定芯片平台 Camera 架构
8. **调试技巧** → 积累问题排查经验
9. **3A 与调优** → 图像质量调优

## 适用读者

- 嵌入式 Linux 驱动开发工程师
- Camera 系统工程师
- BSP 工程师（涉及 Camera 模块）
- 对 Camera 驱动感兴趣的开发者

## 前置知识

- Linux 内核基础（模块、设备模型、中断）
- C 语言编程
- 基本的硬件知识（电路原理图阅读）
- Device Tree 基础概念
