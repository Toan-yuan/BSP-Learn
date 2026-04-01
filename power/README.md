# 电源管理知识库

面向 **Linux/Android 内核与平台工程师** 的电源管理（**Power Management**）结构化学习资料，覆盖从 **PMIC 与电源域** 到 **Runtime PM、系统休眠、温控与厂商框架** 的全链路。配套 **交互式知识图谱**（`power-knowledge-map.html`，粉色主题）便于建立整体心智模型；`05-BringUp与调试/power_driver_template.c` 提供可裁剪的 **platform 驱动模板**，整合 **Runtime PM、系统休眠、Regulator、Clock、Thermal** 等常见钩子。

---

## 完整目录结构

```
power/
├── README.md
├── power-knowledge-map.html
├── 01-基础知识/
│   ├── 01-电源管理概述.md
│   ├── 02-电源域与电压调节.md
│   └── 03-时钟与频率管理.md
├── 02-Linux电源框架/
│   ├── 01-Runtime-PM.md
│   ├── 02-CPUFreq-CPUIdle.md
│   ├── 03-Regulator框架.md
│   └── 04-Clock框架.md
├── 03-系统级电源管理/
│   ├── 01-Suspend-Resume.md
│   ├── 02-Hibernate与快速启动.md
│   └── 03-Thermal管理.md
├── 04-Android电源管理/
│   ├── 01-Doze与App-Standby.md
│   ├── 02-WakeLock与JobScheduler.md
│   └── 03-Battery-Service.md
├── 05-BringUp与调试/
│   ├── 01-电源BringUp流程.md
│   ├── 02-功耗测量与分析.md
│   ├── 03-电源调试工具.md
│   └── 04-power_driver_template.c
└── 06-平台参考/
    ├── 01-Qualcomm-RPM-RPMH.md
    ├── 02-Qualcomm-DCVS.md
    └── 03-MediaTek-SPM-SSPM.md
```

---

## 推荐学习路径

| 阶段 | 目标 | 建议阅读顺序 |
|------|------|----------------|
| **入门** | 建立术语与物理层概念 | `01-基础知识/` 三篇 → 打开 `power-knowledge-map.html` Tab「Linux 电源架构」 |
| **内核框架** | 能读驱动与 DTS | `02-Linux电源框架/` 四篇，对照模板 `04-power_driver_template.c` |
| **系统行为** | 能查休眠/唤醒/温控问题 | `03-系统级电源管理/` 三篇 → 图谱 Tab「Suspend/Resume」 |
| **Android** | 理解整机策略与 Job 调度 | `04-Android电源管理/` 三篇 |
| **实战** | BringUp、测量、工具链 | `05-BringUp与调试/` 前三篇 + 模板代码 |
| **平台深化** | 高通/联发科差异 | `06-平台参考/` 三篇 → 图谱 Tab「高通电源框架」「BringUp 流程」 |

**实践建议**：每读完一章，在目标板上用 `sysfs`、`debugfs` 与 `dmesg` 验证文中命令；修改模板驱动做 `suspend_stress` 或 `rtcwake` 压测，再对照 **wakeup_sources** 分析异常唤醒。

---

## 关键概念速查表

| 概念 | 一句话 | 典型接口/路径 |
|------|--------|----------------|
| **电源域（Power Domain）** | 可独立开关的一组逻辑/物理供电单元 | **genpd**、`pm_domain`、DTS `power-domains` |
| **DVFS** | 随负载调节电压与频率 | **CPUFreq**、**devfreq**、governor |
| **Runtime PM** | 设备空闲时自动省电，基于引用计数 | `pm_runtime_get/put`、`runtime_status` |
| **系统休眠（Suspend）** | 全局进入浅睡/深睡，设备按序挂起 | `/sys/power/state`、`suspend_set_ops` |
| **唤醒源（Wakeup Source）** | 阻止或触发系统退出休眠的事件 | `device_set_wakeup_capable`、`wakeup_sources` |
| **Regulator** | 内核抽象 LDO/SMPS 供电轨 | `regulator_enable`、`consumer_supply` |
| **Clock（CCF）** | 通用时钟框架，管理 PLL/MUX/GATE | `clk_get`、`clk_prepare_enable` |
| **Thermal Zone** | 温度传感器 + 冷却策略绑定 | `thermal_zone_device`、`cooling_device` |
| **Doze / App Standby** | Android 批量休眠应用与网络 | **AppStandby**、**DeviceIdleController** |
| **WakeLock** | 持有则阻止或延迟进入省电深度（历史与 HAL 电源相关） | 框架层 **PARTIAL**、厂商扩展 |
| **RPM / RPMh（高通）** | 侧载子系统上的资源仲裁与投票 | 平台节点、TZ/SMC 交互（文档化理解） |
| **SPM / SSPM（联发科）** | 系统/子系统电源管理与协处理器 | **SPM** 固件、**SSPM** 通信 |

---

## 图谱与源码模板

- **交互图谱**：浏览器打开 `power-knowledge-map.html`，点击节点弹出说明；四个 Tab 对应架构、休眠流、高通视角、BringUp 步骤。
- **驱动模板**：`05-BringUp与调试/04-power_driver_template.c` 需与具体 SoC 的 **DTS**、**Kconfig/Makefile** 联编；**Thermal** 部分可按产品裁剪为 cooling device 或删除。

---

*知识库持续可与实际项目对齐：内核版本、厂商分支与 defconfig 不同，部分 sysfs 路径与节点名请以目标系统为准。*
