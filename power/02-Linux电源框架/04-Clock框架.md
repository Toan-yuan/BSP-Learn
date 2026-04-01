# Clock 框架（CCF）

## 概述

**Common Clock Framework（CCF）** 提供 **`clk` API** 与 **时钟提供者（clk_provider）** 注册机制，将 **PLL/MUX/GATE** 统一为 **时钟树**。**`clk_core`** 维护 **enable 计数**、**rate cache** 与 **parent** 关系；**DTS** 通过 **`#clock-cells`** 与 **phandle** 描述依赖。**CCF** 与 **Regulator** 类似，强调 **引用计数** 与 **共享资源** 安全释放。

平台驱动（如 **CRG/SCC**）实现 **`clk_hw_onecell_get`** 等注册入口；设备驱动只消费 **`devm_clk_get`**。调试 **时钟未关**、**suspend 泄漏** 时，**`clk_summary`** 是最常用工具。本文概述 **API** 使用模式、**DTS** 绑定与 **CCF** 与 **Runtime PM** 的配合要点。

## 核心概念

- **clk_hw / clk**：对内 **`clk_hw`** 注册硬件操作；对外返回 **`struct clk *`** 句柄。
- **prepare_enable**：**prepare** 获取锁/睡眠，**enable** 快速开关 **gate**。
- **recalc_rate / set_rate**：计算与设置频率；可能级联到 **PLL** 重配。
- **orphan**：无 **consumer** 仍 **enabled** 的时钟，常见于 **bootloader** 默认打开的外设。
- **critical clock**：标记为 **不可关闭**，防止误关导致 **死机**。

## 代码示例

```c
struct clk *pclk, *bclk;

pclk = devm_clk_get(dev, "pll");
bclk = devm_clk_get(dev, "bus");
if (IS_ERR(pclk) || IS_ERR(bclk))
	return -EINVAL;

clk_set_rate(pclk, 480000000);

ret = clk_prepare_enable(pclk);
if (ret)
	return ret;
ret = clk_prepare_enable(bclk);
if (ret) {
	clk_disable_unprepare(pclk);
	return ret;
}
```

**Runtime suspend** 中 **`clk_disable_unprepare(bclk)`** 再 **`pclk`**，顺序与上电相反。

## 命令示例

```bash
# 全局时钟摘要
cat /sys/kernel/debug/clk/clk_summary 2>/dev/null | head -n 50

# 搜索某时钟名
cat /sys/kernel/debug/clk/clk_summary 2>/dev/null | grep -i uart
```

## 架构图（ASCII）

```
  clock-controller@... {
    #clock-cells = <1>;
    clocks = <&xtal>;
  };

  uart@... {
    clocks = <&ccu UART_CLK>;
    clock-names = "baudclk";
  };
```

```
        +-------------+
        | clk_core    |
        +------+------+
               |
    +----------+----------+
    v          v          v
  GATE       MUX        PLL
```

## 实用技巧

1. **clock-names 与驱动一致**：**`devm_clk_get(dev, "core")`** 必须对应 **DTS `clock-names`**。
2. **共享 PLL**：多设备共 **PLL** 时，**set_rate** 可能相互影响，需 **mutex** 由 **CCF** 内部处理。
3. **trace**：**clk_enable/clk_disable** 事件帮助定位 **谁** 在频繁开关。
4. **与 DVFS 交界**：**CPU root clock** 常由 **cpufreq** 独占；外设勿争抢同一 **PLL** 节点除非文档允许。

完成 **Regulator + Clock + Runtime PM** 三角后，可进入 **系统级 suspend** 与 **Android** 策略章节，理解 **全局** 与 **局部** 省电如何叠加。
