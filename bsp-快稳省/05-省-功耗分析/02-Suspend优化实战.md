# 系统 Suspend 深度优化实战

Suspend（挂起到内存）是整机「省」的核心路径之一。本文从 Linux 内核电源管理流程、延迟统计、设备回调耗时、常见阻塞到 SoC 侧 RPM/SPM 协作，帮助 BSP 与驱动工程师建立可落地的排查清单与优化闭环。优化目标通常同时包含 **suspend 漏电流**、**resume 时延** 与 **睡成功率**，三者缺一不可。

## 一、Suspend 流程详解

典型 **suspend to RAM（echo mem）** 在内核中的阶段可概括为（不同版本命名略有差异，但顺序一致）：

1. **freeze**：冻结用户进程，减少并发修改设备状态；失败会中止整次 suspend。  
2. **prepare**：设备驱动准备阶段，可做轻量检查；可返回错误中止。  
3. **suspend**：常规 suspend 回调，关时钟、保存寄存器、通知固件等。  
4. **suspend_noirq**：本地 IRQ 已关闭后的阶段，**不可睡眠**，要求极短。  
5. **入睡**：CPU 执行平台相关 **wfi + 最后一步**，DRAM 进入 self-refresh，PMIC 切状态。  
6. **resume_noirq**：与 suspend_noirq 对称，最早恢复关键路径。  
7. **resume**：恢复各设备。  
8. **complete**：通知完成。  
9. **thaw**：解冻进程。

**定位思路**：若 log 显示长时间停在某一驱动 `suspend`，优先查该设备 `struct dev_pm_ops` 的 `.suspend`；若在 `suspend_noirq` 后无法醒来，查 **last resume dev** 与 **early IRQ**。理解顺序有助于区分「软件回调慢」与「硬件未真正掉电」。

```text
用户空间 echo mem
  → pm_suspend()
    → dpm_suspend_start(PMSG_SUSPEND)  // prepare + suspend
    → suspend_enter()
      → dpm_suspend_late()            // suspend_late
      → dpm_suspend_noirq()           // suspend_noirq
      → 平台汇编/PMIC 入睡
```

## 二、Suspend 延迟分析

### 2.1 `/sys/kernel/debug/suspend_stats`

```bash
adb root
adb shell cat /sys/kernel/debug/suspend_stats
```

关注 **success**、**failed_suspend**、**failed_resume**、**last_failed_dev**、**last_failed_errno**。失败时结合 `dmesg` 中 `PM: Some devices failed to suspend` 后的设备名逐层下钻。

### 2.2 initcall_debug（启动与驱动 probe）

```text
# cmdline 示例
initcall_debug log_buf_len=16M ignore_loglevel
```

对 **resume 后某驱动 probe 慢**、**模块加载顺序** 有参考价值；纯 suspend 路径更直接依赖下面 `pm_print_times`。

### 2.3 pm_print_times（核心）

内核需 `CONFIG_PM_SLEEP_DEBUG`，cmdline：

```text
pm_print_times=1
```

`suspend` / `resume` 各设备回调耗时打印在 `dmesg`，快速找出 **毫秒级拖尾** 驱动。建议自动化抓取每次休眠前后的 `dmesg`，按耗时排序做回归 Top 列表。

```bash
adb shell dmesg | grep -i "PM:.*suspend"
```

### 2.4 trace 辅助（可选）

在 eng 构建上可短时启用 **ftrace** `power:` 事件或 **trace_event**，观察 `device_pm_callback_start/end`，与 `pm_print_times` 互证。

## 三、Device suspend 耗时排查：pm_print_times 与 dev_pm_opp

- **dev_pm_opp**：与 DVFS、电压轨、时钟树相关。若 suspend 前需切到最低 OPP 或关闭某轨，**set_rate / regulator_set_voltage** 失败若被忽略，可能导致超时、失败或漏电异常。  
- **检查点**：OPP 表与 PMIC 能力、board limit 是否一致；`dev_pm_opp_set_rate` 返回值是否全路径检查；suspend 路径是否与 runtime PM 竞态（设备仍 busy）。

```bash
# 示例：查看某设备 linked OPP（视驱动是否导出）
# 以具体平台 sysfs 为准
ls /sys/devices/.../opp_table/
```

**实践**：对 Top 耗时驱动，拆分为「关 DMA → 停 IRQ → 关 clock → 降压」子步骤，用局部日志打点计量。

## 四、阻止 suspend 的常见原因与解决

### 4.1 wakeup_count mismatch

用户空间使用 `/sys/power/wakeup_count` 做 **读-改-写** 与内核同步；若窗口内有新唤醒事件，写入会失败，`echo mem` 可能拒绝进入 suspend。

**处理**：保证读写原子；排查是否有组件在极短间隔内反复 `pm_wakeup_event()`；调试阶段可简化上层逻辑验证。

```bash
cat /sys/power/wakeup_count
# 在确认无唤醒后
echo <count> > /sys/power/wakeup_count
echo mem > /sys/power/state
```

### 4.2 device refuse suspend

驱动返回 `-EBUSY` 或实现不当（持锁过久、未等待 DMA 完成）。

**排查**：`dmesg` 设备名；最小 rootfs + `init=/bin/sh` 验证是否为特定模块；`lsmod` 逐个卸载（实验室）。  
**修复**：缩短持锁时间；在 `suspend` 前通过 **runtime suspend** 先行 idle；使用 `wait_event_timeout` 避免死等。

### 4.3 中断风暴 / GPIO 误触发

未屏蔽的边沿、浮空 GPIO、charger insert 抖动导致 **刚睡即醒**。

```bash
adb shell cat /proc/interrupts
# suspend 前后各保存一份 diff
```

### 4.4 用户空间 inhibitor

部分桌面/移动框架持有 **suspend blocker**（实现因系统而异）。需结合 `dumpsys power` 或厂商电源服务日志。

## 五、Deep sleep 与 Light sleep 切换策略

- **Deep（mem_sleep=deep）**：静态漏电低，唤醒路径长，适合长待机。  
- **Light / s2idle**：退出快，「浅睡」感强，适合对唤醒延迟敏感或外设兼容性差的阶段。

**策略**：产品层可定义 **默认 mem_sleep**；调试时对比：

```bash
cat /sys/power/mem_sleep
echo s2idle > /sys/power/mem_sleep   # 或 deep
```

部分平台在 **cpuidle** 层通过 **idle state** 表在运行态选择 shallow/deep，与 suspend 路径协同，避免「能 run-idle 深睡但 suspend 失败」的错位优化。

## 六、GPIO / Interrupt 唤醒源配置

- **Device Tree**：`wakeup-source` 属性、IRQ flags；`IRQF_NO_SUSPEND` 慎用，易导致无法睡或 resume 顺序问题。  
- **排查**：误配为唤醒源的 GPIO、charger interrupt、耳机检测。  
- **验证**：`cat /sys/kernel/debug/gpio`（若可用）、示波器抓唤醒瞬间；确认 **debounce** 与 **pull** 配置。

```dts
/* 示例：某按键唤醒 */
gpio-keys {
    compatible = "gpio-keys";
    wakeup-source;
    /* ... */
};
```

## 七、高通 RPM / RPMh 低功耗模式

以下为 BSP 常见关注点（具体寄存器与资源名以 **QTI 文档、平台 BSP** 为准）：

- **XO shutdown**：降低晶振相关功耗，需满足唤醒源与时序约束，否则影响 modem/GPS 快速起钟。  
- **VDD min**：电压最低点与 retention、LDO bypass 模式匹配；不当会导致不稳定或无法进最深状态。  
- **AOSS sleep**：应用处理器子系统需与 RPMh **资源投票** 一致，避免应用侧已 idle 但子系统仍高投票导致浅睡。

**实践**：抓取 **RPMh log / GLINK / Minidump**（工具链因项目而异），对比优化前后 **last level sleep**、**cx collapse** 等统计；核对 **display、modem、WLAN** 投票是否在使用结束后及时释放。

## 八、MTK SPM / SSPM 休眠管理

- **SPM（System Power Manager）**：协调 CPU、DRAM、总线、PLL 等多级 idle/suspend，处理 **wake event** 与 **scenario**。  
- **SSPM**：协处理器侧策略与监控，部分机型 **deep idle** 统计在此域。

**排查方向**：

- SPM 相关 **last wake reason**、**wake event count**（路径随平台与内核版本变化，以代码树 `Documentation` 与 `debugfs` 为准）。  
- 确认 **deepidle** 是否被某外设（USB、音频、sensor hub）屏蔽；对比关闭外设后的 idle 电流。  
- 与 **MCUPM/PMIC** 协作场景下，核对 **DVFS vote** 与 **vdd** 请求是否在熄屏路径释放。

## 九、综合调试检查清单

1. `suspend_stats` 是否持续失败，`last_failed_dev` 是否固定。  
2. `pm_print_times` 中 suspend/resume 各 **Top3 耗时** 驱动是否可优化。  
3. `wakeup_sources` 中 `prevent_sleep_time` 与 `active_since` 异常项。  
4. 关闭非必要外设（NFC、传感器、副屏）后 suspend 电流是否阶梯下降。  
5. 温度、PMIC 批次、DRAM vendor 是否在规格内；是否存在 **board rework** 导致的漏电。  
6. **firmware**：trustzone、hyp 版本是否与 kernel PM 补丁匹配。

## 十、小结

Suspend 优化是 **内核回调时序 + SoC 电源管理 + 外设 IRQ/DMA + 用户态策略** 的系统工程。建议为每个产品定义 **目标 suspend 电流**、**resume 时延上限** 与 **连续休眠成功率**，并用脚本自动记录 `dmesg` + `suspend_stats` + 电流曲线，保证版本迭代可回归。遇到「仅实验室复现」的问题，优先固化 **mem_sleep 模式、外设插拔状态、SIM 运营商** 三维环境，再下钻驱动。

## 十一、s2idle 与「假休眠」排查

部分产品默认 **s2idle**（浅睡），表现为 suspend 成功但底电流仍高。需与 **deep suspend** 对比，并确认是否因 **PCIe/USB/显示** 等子系统未进入最深硬件状态。

```bash
cat /sys/power/mem_sleep
# 对比测试
echo deep > /sys/power/mem_sleep && echo mem > /sys/power/state
```

若仅 deep 可达标而 s2idle 不行，应检查 **设备 D0/D3cold** 支持、**ACPI/DT** 描述是否与硬件一致，以及 **驱动是否实现 proper suspend_noirq**。

## 十二、DMA 与 IRQ 在 suspend 边界上的典型坑

- **DMA 未停**：suspend 时仍有传输，驱动返回 busy 或硬件 hang。  
- **threaded IRQ 与 workqueue**：resume 顺序若依赖某 work 未完成，会出现 **timeout**。  
- **shared IRQ**：共线设备一方未 mask 导致误唤醒。

**验证**：在驱动 `suspend` 入口打印 **DMA 状态寄存器**；用 **static key** 或 **dynamic_debug** 控制日志密度。

## 十三、高通平台补充：投票与资源名对齐

RPMh 侧常见思路是核对 **application processor** 对 **CX/MX/DDR/LLCC** 等资源的 **last vote** 是否与场景匹配。具体资源字符串与日志解析工具以 **项目 BSP** 为准。建议建立 **场景脚本 → 期望 vote 表** 的对照文档，避免口头约定导致回归遗漏。

## 十四、MTK 平台补充：SPM 日志与 deepidle 被禁原因

当 **deepidle** 统计中 **blocker** 非空时，记录 **blocker 模块名** 与 **对应驱动 owner**，在代码中搜索 **spm_*block** 或 **idle task** 相关条件。部分问题来自 **audio path 未释放** 或 **GPS 固件** 长时拉活，需跨模块联调。

## 十五、自动化回归脚本要点

推荐 nightly 任务包含：**echo mem 循环 N 次** 统计成功率；每次记录 **dmesg 尾部**；失败样本自动保存 **suspend_stats** 与 **last_failed_dev**。可与 **电流表串口** 联动，在 resume 后读平均漏电作为门禁。脚本应区分 **eng/userdebug**，避免在量产用户设备上误触发。

## 十六、小结延伸：resume 体验与功耗的折中

某些团队为缩短 **亮屏唤醒首帧时间**，在 `resume` 中 **并行** 初始化多个设备，可能带来 **瞬时电流尖峰** 与 **电压跌落**。建议在优化 resume 时同时抓取 **电池端电压纹波** 与 **PMIC PGOOD** 日志，避免「快」损害「稳」。

## 十七、冻结阶段（freeze）失败与 cgroup 影响

`freeze` 阶段若某进程无法冻结，整次 suspend 会中止。常见原因包括 **内核线程**、**binder 阻塞**、**FUSE/网络文件系统** 上的用户进程。排查时可临时 **最小化后台应用**，或在 eng 构建上开启更详细的 **PM 日志**。对 **容器化/多用户** 场景，还需核对 **freezer cgroup** 是否被上层策略改动。

## 十八、secure firmware 与 TrustZone 交互延迟

部分平台在 suspend/resume 路径需与 **TZ/HYP** 通信完成 **内存加密、密钥保存**，若固件版本不匹配会出现 **数百毫秒级尾巴**。此类问题在 `pm_print_times` 中可能体现为 **平台特定驱动** 或 **scm call** 周边耗时。处理上需 **内核与固件同步升级**，单靠驱动层微调空间有限。

## 十九、多显示输出与 DP Alt Mode

外接 **Type-C DP**、**无线投屏** 协处理器在 suspend 时若未断开，可能长期维持 **aux channel** 或 **link training** 相关电源域。验收清单中应增加 **插拔扩展坞** 子项，并在用户文档中说明 **最佳休眠姿势**（断开高功耗配件）。

## 二十、团队分工与 RACI 建议

Suspend 问题常跨 **BSP、驱动、modem、Tee、应用**。建议在项目早期指定 **suspend owner**，负责维护 **suspend_stats 周报** 与 **Top 耗时驱动列表**；modem 团队输出 **弱网待机基线**；应用团队签署 **后台唤醒规范**。RACI 清晰后，可避免「电流高但无人认领」的僵局。

## 二十一、hibernation（disk）与混合休眠（简要）

部分桌面或工控设备使用 **休眠到磁盘**，路径与 **STR** 不同，涉及 **镜像写入/恢复** 与 **存储驱动**。若产品误开启 **hybrid sleep** 相关策略，可能表现为 **看似休眠实则持续写盘**，功耗与磨损皆劣化。嵌入式 Android 较少启用，但若移植通用发行版需显式 **关闭 hibernate 镜像** 并核对 **swap 配置**。

## 二十二、唤醒_latency 与用户体验的量化

除 **resume 内核耗时** 外，用户感知的是 **亮屏到可交互** 全链路。建议在实验室用高速相机或 **systrace tag** 度量 **按下电源键到第一帧显示** 的 **P95**。当为缩短该指标而跳过某些外设 `suspend` 时，应同步记录 **待机漏电代价**，用 **能量-延迟乘积** 一类指标辅助决策，避免单点极致优化拖累整机目标。

## 二十三、压力测试：千次休眠循环

量产前建议安排 **自动化休眠唤醒循环**（例如 overnight **一千次**），统计 **失败率** 与 **dmesg 异常关键字**（timeout、reset、watchdog）。间歇性硬件问题（DRAM margin、PMIC glitch）只在统计意义上暴露，单次手工测试易漏网。循环测试应 **关闭人工操作**，由脚本 **echo mem** 或 **按键模拟** 驱动，并在温箱 **高温角** 追加一组，以逼近用户夏季车内等恶劣场景。

---

*文档版本：BSP 快稳省知识库 · 省-功耗分析 · Suspend 优化实战*
