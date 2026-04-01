# 电源 BringUp 流程

## 概述

**电源 BringUp** 是从 **样机通电** 到 **OS 可稳定休眠/唤醒**、**外设 idle 漏电达标** 的系统性工程。推荐顺序：**电源树与上电时序** → **DTS Regulator/Clock/Reset** → **最小内核启动** → **外设 probe 与 Runtime PM** → **Suspend/Resume 压测** → **功耗与热设计验证**。每一阶段需 **可观测指标**（**轨电压**、**电流**、**dmesg**、**wakeup_sources**），避免 **多变量同时改动**。

跨团队协作上，**硬件** 提供 **PMIC 脚本** 与 **参考设计**，**BSP** 落地 **驱动与 DTS**，**测试** 定义 **STR 用例** 与 **温升曲线**。本文给出 **检查清单** 思维与 **ASCII** 流程图，并与 **`04-power_driver_template.c`** 对齐 **驱动钩子**。

## 核心概念

- **Power-on reset (POR)**：首次上电 **PMIC 默认轨** 必须满足 **SoC POR** 要求。
- **Sequencing**：**Core 先于 IO** 或相反，以 **TRM** 为准；**复位释放** 在 **时钟稳定** 之后。
- **Blind bring-up**：无 **OS** 下 **JTAG/测试固件** 点灯、读 **Chip ID**，缩小 **硬件/软件** 责任。
- **Incremental enable**：**逐个外设** 打开 **clock/reg**，定位 **浪涌** 或 **干扰** 源。
- **Sign-off**：**电流基线**、**唤醒时延**、**充电+亮屏** **热稳态** 达成 **门禁**。

## 代码示例（DTS 片段）

```dts
&i2c1 {
	pmic@34 {
		compatible = "vendor,pmic";
		reg = <0x34>;
		regulators {
			ldo1_reg: LDO1 {
				regulator-name = "vdd_sensor";
				regulator-min-microvolt = <1800000>;
				regulator-max-microvolt = <1800000>;
			};
		};
	};
};

sensor@50 {
	reg = <0x50>;
	vdd-supply = <&ldo1_reg>;
	clocks = <&clks I2C_GATE>;
	clock-names = "i2c";
};
```

## 命令示例

```bash
# 启动后检查 regulator 与 deferred probe
dmesg | grep -iE "regulator|deferred|probe"

# runtime 状态抽检
find /sys/bus/platform/devices -name runtime_status | head

# 休眠冒烟
rtcwake -m mem -s 5
```

## 架构图（ASCII）

```
  HW PMIC
     |
     v
  DTS 描述轨/时序
     |
     v
  最小镜像 boot
     |
     v
  外设驱动 + RPM
     |
     v
  STR 压测 + 唤醒源
     |
     v
  功耗/热 sign-off
```

## 实用技巧

1. **冻结基线**：每里程碑保存 **defconfig + DTS + 电流照片**，便于 **回归**。
2. **suspend_stress**：长期 **循环 mem** 脚本暴露 **偶发 hang**。
3. **日志分区**：**UART** 与 **pstore** 防止 **死机无 log**。
4. **模板驱动**：用 **`power_driver_template.c`** 做 **新 IP** 起点，减少 **PM 遗漏**。

配合 **《功耗测量与分析》**、**《电源调试工具》** 完成 **闭环**。

## 延伸阅读

**U-Boot/UEFI** 阶段若已初始化部分 **Rail**，需与 **Linux regulator** **默认状态** 对齐，避免出现 **二次上电毛刺**。**Secure Boot** 与 **DM-Verity** 不影响 **电源时序**，但会拉长 **首次开机** 时间，**电流曲线** 解读时要 **扣除** **验证开销**。新 **IP** 建议先在 **FPGA/emu** 验证 **复位序列**，再上 **硅片**，可显著减少 **硅后** **返工**。团队内可维护 **一页纸 BringUp Checklist**：**DTS 节点**、**测量照片链接**、**已知 issue ID**，保证 **知识不随人员流失**。
