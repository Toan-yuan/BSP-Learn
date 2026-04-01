# Qualcomm DCVS 与 DCVSH

## 概述

**DCVS（Dynamic Clock and Voltage Scaling）** 是 **Qualcomm** 侧根据 **负载与 QoS** 调节 **子系统频率/电压** 的机制；**DCVSH** 强调 **硬件加速器** 参与闭环（**h 表示 hardware 辅助**）。与 **Linux CPUFreq** 类似，但覆盖 **GPU、DDR、互连** 等 **非 CPU master**。**devfreq governor**、**qcom-cpufreq-hw** 等与 **芯片代际** 强相关，**BSP** 需对照 **发布说明** 启用 **正确模块**。

调试 **卡顿** 时，若 **CPU 频率充足** 仍 **掉帧**，需看 **GPU/DDR** **DCVS** 是否 **过于激进**；**待机漏电** 则看 **idle 投票** 是否 **未及时释放**。本文概述 **软件栈位置** 与 **观测思路**。

## 核心概念

- **Bus DCVS**：**NoC/DDR** **带宽** 与 **latency** **需求** 映射为 **频率台阶**。
- **GPU DCVS**：**KMD** 与 **devfreq** 协作；**游戏** **场景** **burst** 明显。
- **QoS hint**：**显示管线**、**相机** **pipeline** 可能注册 **最小带宽**。
- **Hardware governor**：部分决策在 **固件** 完成，**内核** 仅 **配置表**。
- **Trace marker**：**systrace/Perfetto** 中 **Graphics** 与 **freq** 曲线 **对齐** 分析。

## 代码示例（用户态读取）

```bash
for f in /sys/class/devfreq/*; do
  echo "== $f =="
  cat "$f/cur_freq" 2>/dev/null
  cat "$f/governor" 2>/dev/null
done
```

## 命令示例

```bash
# cpufreq 硬件加速路径（若存在）
ls /sys/devices/system/cpu/cpufreq/policy*/

# 观察 thermal 限频是否与 freq 相关
watch -n1 'cat /sys/class/thermal/thermal_zone0/temp; \
  cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq'
```

## 架构图（ASCII）

```
 Load sensor (GPU/NoC/DDR)
            |
            v
     +--------------+
     | DCVS policy  |
     +------+-------+
            |
            v
     +--------------+
     | Vote to RPMh |
     +--------------+
            |
            v
     Freq / Voltage on rail
```

## 实用技巧

1. **表项核对**：**OPP** **表** 与 **DCVS 台阶** 不一致会导致 **抖动**。
2. **对比机**：**同芯片** **不同软件版本** **AB** 测试 **最有效**。
3. **日志敏感词**：**throttle、cx-collapse、bus-vote** 在 **vendor log** 中常出现。
4. **回灌主线理解**：阅读 **Linux devfreq** **文档** 有助于 **抽象** **厂商实现**。

与 **RPM/RPMh**、**Thermal** 章节合并阅读，可拼出 **高通电源软件栈** **鸟瞰图**。

## 延伸阅读

**GPU bound** 与 **memory bound** 场景下 **DCVS** 表现不同：**前者** 需 **更高 shader clock**，**后者** 需 **DDR/NoC** **带宽**。使用 **Android GPU Profiler** 或 **Skia 调试** 叠加 **freq** 曲线，可快速 **分类瓶颈**。**游戏稳帧** 常要求 **最小 DDR OPP**，需在 **功耗预算** 内 **与产品** **折中**。**主线 Linux** 的 **schedutil** 思想与 **厂商 governor** **并行存在** 时，避免 **双重打架**（**同时** **强拉频率** 又 **强压**），否则 **jitter** 明显。建议 **建立 OPP 表变更评审**：任何 **台阶** **增删** 必须 **附带** **性能与电流** **AB 数据**。
