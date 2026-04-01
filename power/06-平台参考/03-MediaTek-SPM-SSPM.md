# MediaTek SPM 与 SSPM

## 概述

**MediaTek** 平台广泛使用 **SPM（System Power Manager）** 控制 **系统级低功耗模式** 与 **电源序列**，固件在 **深度 idle** 与 **suspend** 路径扮演关键角色。**SSPM（Subsystem Power Manager）** 作为 **协处理器** 处理 **子系统电源、DVFS、部分 thermal** 协同，与 **AP** 通过 **IPC** 通信。与 **高通 RPMh** 类似，具体 **寄存器、消息格式** 随 **芯片代际** 变化，需以 **MTK BSP** 文档为准。

BringUp **MTK** 机型时，**SPM** **profile**、**LPM** **开关**、**SODI/SR** 等 **缩写** 常在 **内部文档** 出现；理解其 **目标**（**更深 sleep** vs **唤醒延迟**）比死记 **缩写** 更重要。本文提供 **分层图** 与 **调试入口** 思路。

## 核心概念

- **SPM FW**：**MCU** 侧 **固件** 执行 **wfi/sleep** **序列，与 **PMIC** **握手**。
- **SSPM**：** offload** **部分 power policy**，减轻 **AP** **负担**。
- **SODI / Deep idle**：**浅层** **CPU idle** 与 **系统级** **DDR** **自刷新** **组合状态**（名称以 **平台** 为准）。
- **PMIC 配对**：**MT635x** 等 **PMIC** **EINT** **唤醒** **路径** 需 **DTS** **pinctrl** **一致**。
- **调试节点**：**/sys/kernel/spm**、**debugfs** **路径** **因内核分支** **差异大**。

## 代码示例（DTS 唤醒源示意）

```dts
&pio {
	key_pins: key-pins {
		pins_cmd_dat {
			pinmux = <PINMUX_GPIOX__FUNC_GPIO>;
			slew-rate = <0>;
			bias-disable;
		};
	};
};

&spm {
	/* 具体属性以平台 DTS 为准 */
};
```

## 命令示例

```bash
# 搜索 spm 相关 debugfs（示例）
find /sys/kernel/debug -maxdepth 2 -iname '*spm*' 2>/dev/null

# idle 状态（若有）
cat /sys/devices/system/cpu/cpu0/cpuidle/state*/name
```

## 架构图（ASCII）

```
 +------+       IPC        +------+
 | AP   | <--------------> | SSPM |
 +------+                  +---+--+
                               |
                               v
                         +-----------+
                         | SPM + PMIC |
                         +-----------+
                               |
                               v
                         Deep sleep / wake
```

## 实用技巧

1. **分支锁定**：**mtk kernel** **git tag** 与 **机型** **一一对应**，勿 **混用 DTS**。
2. **对比高通**：**投票主体** 不同，但 **Linux 侧 cpufreq/thermal** **调试方法** **可迁移**。
3. **抓 hang**：**SPM** **序列错误** 常表现为 **随机 freeze**，需 **spm dump**（**厂商工具**）。
4. **功耗基线**：**关闭 modem** **与** **sensor hub** **实验** **隔离** **子系统** **漏电**。

完成 **平台参考** 三篇后，可回到 **知识图谱** **「高通电源框架」** Tab，与 **通用 Linux** **章节** **对照记忆**。
