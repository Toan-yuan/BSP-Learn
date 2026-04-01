# Regulator 框架

## 概述

**Regulator** 子系统把 **PMIC 输出轨** 抽象为 **`struct regulator`**，消费者驱动通过 **`regulator_get`** 获得句柄，调用 **`regulator_enable`/`disable`**、**`regulator_set_voltage`** 控制供电与电压。内核负责 **共享计数**（多消费者同一 **LDO**）、**约束传递**（**min_uV/max_uV**）与 **DTS** 映射（**`*-supply`** phandle）。BringUp 阶段常见问题包括：**supply 未配** 导致 **probe defer**、**电压步进** 与 **硬件不一致**、以及 **suspend** 路径 **disable** 顺序与 **唤醒** 需求冲突。

**Regulator** 与 **Clock**、**genpd** 同属“硬件资源抽象层”，是 **Runtime PM** 回调里最常见的操作对象。本文说明 **consumer**、**provider**、**coupled**（耦合轨）等概念，并给出 **DTS** 与 **debug** 命令。

## 核心概念

- **Provider**：**PMIC 驱动**或 **fixed regulator** 注册 **`regulator_desc`**，暴露 **ops**。
- **Consumer**：外设驱动通过 **name**（如 **`"vdd"`**）匹配 **DTS** `xxx-supply`。
- **Mode**：**NORMAL/STANDBY/FORCE** 等影响 **LDO** 静态电流与噪声。
- **Always-on**：启动阶段即常开的轨，仍可能被 **驱动** 作为 **consumer** 引用以调压。
- **Bypass / Drms**：部分 **Buck** 支持旁路或 **drop compensation**，需读芯片手册。

## 代码示例

```c
struct regulator *vdd;

vdd = devm_regulator_get(dev, "vdd");
if (IS_ERR(vdd))
	return PTR_ERR(vdd);

ret = regulator_set_voltage(vdd, 800000, 800000);
if (ret)
	return ret;

ret = regulator_enable(vdd);
if (ret)
	return ret;

/* runtime_suspend 中 regulator_disable(vdd); */
```

可选 **`devm_regulator_get_optional`**：无 **supply** 时返回 **NULL** 指针封装（**ERR_PTR(-ENODEV)** 需自行判断）。

## 命令示例

```bash
# 列出 regulator 名称与状态（视内核配置）
for r in /sys/class/regulator/regulator*/name; do echo "$(dirname $r): $(cat $r)"; done

# debugfs regulator_summary
cat /sys/kernel/debug/regulator/regulator_summary 2>/dev/null | head -n 30
```

## 架构图（ASCII）

```
   DTS: foo { vdd-supply = <&reg_ldo1>; }
                    |
                    v
            +----------------+
            | Consumer 驱动   |
            +-------+--------+
                    | enable/set_voltage
                    v
            +----------------+
            | regulator core |
            +-------+--------+
                    |
                    v
            +----------------+
            | PMIC 驱动       |
            +----------------+
```

## 实用技巧

1. **Defer probe**：**`-EPROBE_DEFER`** 表示 **supply 尚未注册**，勿当作硬错误跳过。
2. **Suspend 保持**：**RTC/DRAM** 相关轨在 **suspend** 中应保持或进入 **低功耗模式** 而非硬断。
3. **测量验证**：**LDO** 压降与 **负载** 相关，**满载纹波** 需在板级实测。
4. **与 OPP 对齐**：**CPUFreq** 升频前确保 **PMIC** 轨已 **set_voltage** 到位（平台驱动通常封装）。

下一章 **《Clock 框架》** 与本文共同构成 **设备上电三要素**：电、钟、复位（复位常由 **Pinctrl/Reset** 子系统管理）。
