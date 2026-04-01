# CPU 性能优化全攻略

本章面向 Android BSP 与内核工程师，系统整理 **CPU 架构基础（big.LITTLE / DynamIQ、A55/A78/X3 典型配置）**、**CPUFreq governor（performance、ondemand、interactive、schedutil）对比与选型**、**CPU affinity 与 isolcpus 绑核及 RT 隔离**、**DVFS sysfs、OPP table、boost 机制**、**Thermal throttling 对性能的影响与缓解思路**，以及 **perf、simpleperf、systrace、Perfetto CPU 轨道** 的使用要点，并汇总 **关键 sysfs 路径与命令**，便于现场快速定位「频率上不去、选核不对、还是锁竞争」三类问题。

## CPU 架构基础：big.LITTLE、DynamIQ 与典型配置

**big.LITTLE**：高性能核（big）与高能效核（LITTLE）成组，由调度器与硬件扩展协同，在峰值性能与续航之间迁移任务。历史上常见 **HMP**；现代 Android 多配合 **EAS（Energy Aware Scheduling）** 与 **WALT** 类负载跟踪。

**DynamIQ**（Armv8.2+）：单簇内可混搭不同核型，共享 L3 与更灵活的电源域，是当前手机 SoC 的主流拓扑。

**典型配置 ASCII**（命名因厂商而异，仅示意）：

```
+------------------------------------------------------------------+
|                     SoC (DynamIQ, 示意)                            |
|  +-------------+  +-------------+  +---------------------------+  |
|  | Cortex-X3   |  | Cortex-A78  |  | Cortex-A55 x4             |  |
|  | (超大核)     |  | (大核 x3)   |  | (小核，能效)               |  |
|  +-------------+  +-------------+  +---------------------------+  |
|              共享 L3 / 互连 / 内存控制器 (LPDDR)                     |
+------------------------------------------------------------------+
```

BSP 侧必须核对 **设备树 CPU topology**、`#cooling-cells`、`capacity-dmips-mhz`、**energy model** 是否与芯片手册一致。建模偏差会导致 EAS **错误选核**：重任务趴在小核上造成卡顿，或轻任务常驻大核造成耗电。

## CPUFreq governor：对比与选择

| Governor | 行为概要 | 适用场景 |
|----------|-----------|----------|
| performance | 锁最高可用频（受 thermal 限制） | 基准测试、验证卡顿是否由 DVFS 引起 |
| powersave | 倾向最低频 | 极端省电、非交互场景 |
| ondemand | 负载超阈上调 | 传统内核；Android 新机较少默认 |
| interactive | 用户态提示 + 阈值 | 老方案；部分 IoT/旧平台仍见 |
| schedutil | 与调度器利用率联动 | **主流 Android 推荐/默认** |

**schedutil** 相对 **interactive** 更少依赖用户态守护进程，升频/降频与 **实际 runnable 时间** 更一致，有利于降低「误判负载」带来的抖动。

**调试切换示例**（需 root；注意 **policy** 可能多组）：

```bash
adb root
adb shell cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors

# 对某一 CPU 所属 policy 设置（示例）
adb shell su -c 'echo performance > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor'
```

部分平台路径为 `/sys/devices/system/cpu/cpufreq/policy0/scaling_governor`，需对 **每个 policy** 分别设置。

## CPU affinity 与 isolcpus

### 绑核策略

- **关键 UI、相机 pipeline、低延迟音频** 可绑定到大核，减少小核长跑带来的尾延迟。
- **后台下载、日志压缩** 可绑定到小核或限制 cpuset，节省功耗。

**Native 示例**：

```c
#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>

void bind_self_to_cpu(int cpu)
{
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(cpu, &cpuset);
    pthread_setaffinity_np(pthread_self(), sizeof(cpuset), &cpuset);
}
```

**Android/Java**（API 因版本而异，需查当前 SDK）：

```java
// 示意：将某线程 affinity 限制到指定 CPU 集合（需系统权限或 JNI）
// Process.setThreadAffinityMask(tid, mask);
```

### isolcpus 与 RT 线程隔离

内核 cmdline 使用 `isolcpus=4,5,6,7` 可将对应 CPU 从**通用 CFS 迁移域**中隔离，仅显式 affinity 的任务使用，常用于 **音频、相机实时线程**，降低背景任务抢占抖动。

```
        通用域                         隔离域
CPU: [ 0 ][ 1 ][ 2 ][ 3 ]     [ 4 ][ 5 ][ 6 ][ 7 ]
      ^^^^^^^^^^^^^^^^^^       ^^^^^^^^^^^^^^^^^^
      默认可被调度器迁移        仅显式绑核使用
```

**风险**：隔离核若未充分使用会降低整体吞吐；需与 **sched boost、uclamp** 等策略联调，避免与厂商调频守护冲突。

## DVFS 调节：sysfs 接口、OPP table、boost 机制

### 常用 sysfs

```bash
# 当前频率
adb shell cat /sys/devices/system/cpu/cpu7/cpufreq/scaling_cur_freq

# 硬件标称最高/最低频
adb shell cat /sys/devices/system/cpu/cpu7/cpufreq/cpuinfo_max_freq
adb shell cat /sys/devices/system/cpu/cpu7/cpufreq/cpuinfo_min_freq

# 当前策略允许的用户可调上下限（可能受 thermal 收紧）
adb shell cat /sys/devices/system/cpu/cpu7/cpufreq/scaling_max_freq
adb shell cat /sys/devices/system/cpu/cpu7/cpufreq/scaling_min_freq
```

### OPP table

OPP（Operating Performance Points）由设备树或固件描述；表过于保守则 **峰值性能不足**，过于激进则易触发 **thermal throttling**。BSP 发布前应在 **温升曲线** 与 **性能 KPI** 间取平衡。

### boost 机制

触摸、滑动、相机打开等场景常触发 **短时 boost**（内核或厂商节点）。性能问题排查时可对比 **boost 开/关** 下帧时间与 P99 延迟，区分「调度/锁」与「频率策略」问题。

```bash
adb shell ls /sys/devices/system/cpu/
# 查找 *boost* / *sched* 相关节点（平台相关）
```

## Thermal throttling：影响与缓解

超温后常见措施：**降 CPU/GPU 频**、**关大核**、**限充电电流**。用户感知为掉帧、相机降规格、游戏降画质。

**缓解思路**（需硬件、结构、软件协同）：

1. 降低算法持续占用（算法与 BSP 共同责任）。
2. 提高散热能力或在安全规范内优化温控曲线。
3. 软件 **分档降载**：先限制后台与非关键线程，再动 UI 相关频点。

**查看 thermal zone（示例）**：

```bash
adb shell cat /sys/class/thermal/thermal_zone*/type
adb shell cat /sys/class/thermal/thermal_zone*/temp
```

## 性能分析工具：perf、simpleperf、systrace、Perfetto

### perf

```bash
adb shell perf record -g -p <pid> --duration 10 -o /data/local/tmp/perf.data
adb pull /data/local/tmp/perf.data .
perf report -i perf.data
```

### simpleperf（NDK）

```bash
python simpleperf record.py -p com.example.app
python simpleperf report.py
```

### Perfetto / systrace（CPU 轨道）

抓取 **sched_switch、cpu_frequency、Runnable 时长**，判断任务是否长期 Runnable 却未上核、或频率与负载不匹配。

```bash
adb shell perfetto -c - --txt -o /data/misc/perfetto-traces/cpu.perfetto-trace <<EOF
buffers: { size_kb: 63488 fill_policy: DISCARD }
data_sources: {
  config {
    name: "linux.ftrace"
    ftrace_config {
      ftrace_events: "sched/sched_switch"
      ftrace_events: "power/cpu_frequency"
      ftrace_events: "power/cpu_idle"
    }
  }
}
duration_ms: 10000
EOF
```

在 **Perfetto UI** 中重点查看：线程是否在小核长跑、大核是否被 thermal 限频、**锁竞争**是否导致 Runnable 堆积。

## 关键 sysfs 路径与命令速查

```text
/sys/devices/system/cpu/online
/sys/devices/system/cpu/possible
/sys/devices/system/cpu/present
/sys/devices/system/cpu/cpu*/cpufreq/*
/sys/devices/system/cpu/cpufreq/policy*/
/sys/class/thermal/
/proc/pressure/cpu   (PSI, 若启用)
```

**列出所有 policy 当前 governor**：

```bash
adb shell "for d in /sys/devices/system/cpu/cpufreq/policy*; do echo -n \"$d: \"; cat $d/scaling_governor 2>/dev/null; done"
```

## 小结

CPU 调优应 **先观测再改策略**：用 **Perfetto/simpleperf** 区分 **频率、选核、锁** 三类根因；再决定是否调整 governor、OPP、affinity、isolcpus 或 thermal 参数。避免长期全局 `performance` 掩盖调度缺陷并显著拉高功耗与壳温。

## CPU idle 状态与唤醒延迟

现代 SoC 使用 **多档 idle**（如 `WFI`、`retention`、`power collapse`）。过深 idle 节省功耗，但 **唤醒延迟** 增大可能导致 **音频 underrun**、**触摸尾延迟**。调试时可对比：

```bash
adb shell cat /sys/devices/system/cpu/cpu0/cpuidle/state*/name
adb shell cat /sys/devices/system/cpu/cpu0/cpuidle/state*/latency
```

BSP 与功耗组联调时，常在 **待机续航** 与 **交互响应** 之间收紧或放宽 **idle 禁止窗口**（平台相关）。

## EAS、WALT 与 utilization 信号（概念）

**EAS** 依赖 **CPU capacity** 与 **energy model**；**WALT**（若启用）改变 **负载累计方式**，影响 **选核与提频**。若出现「重任务趴小核」，优先核对：

- DT 中 **cpu capacity** 是否与微架构一致；
- **sched_features** 或厂商等价开关是否被误改；
- **thermal** 是否已限制大核在线。

下列 ASCII 描述调度决策的信息流（简化）：

```
任务 runnable 时间统计 --> 负载估计 --> EAS 选核 + CPUFreq 目标频
                ^                    |
                +---- thermal cdev ---+
```

## uclamp 与任务优先级提示（内核支持时）

**uclamp.min / uclamp.max** 可向调度器提示任务的 **最低/最高性能需求**，用于相机、游戏等场景。需内核与用户态协同；滥用会导致 **功耗失控**，须配合 **场景识别** 与 **自动回收**。

```bash
# 查看是否支持（示例路径，因内核而异）
adb shell cat /sys/fs/cgroup/cpu.uclamp.min 2>/dev/null
```

## perf 事件采样扩展

除默认周期采样外，可针对 **cache miss**、**分支预测** 选事件（具体事件名依赖 PMU）：

```bash
adb shell perf list
adb shell perf stat -e cycles,instructions,cache-misses sleep 5
```

对 **短突发卡顿**，可缩短采样窗口并提高频率，注意 **开销** 本身会扭曲实时性。

## systrace 遗留场景与 Perfetto 迁移

老项目仍见 **systrace HTML**。新工程应迁移到 **Perfetto**：同一 trace 可同时看 **ftrace + atrace + log**，利于把 **Java 锁** 与 **内核调度** 对齐。抓取时确保 **buffer 足够**，避免长场景被 **DISCARD** 截断。

## 现场速查：三类根因判别表

| 现象 | 优先怀疑 | 验证动作 |
|------|-----------|----------|
| 帧率稳但偶尔大卡 | 锁竞争、GC | Perfetto 锁轨、simpleperf |
| 持续卡顿、频率低 | thermal、OPP | thermal_zone、scaling_max_freq |
| 轻负载却大核常开 | governor、错误 boost | 对比 schedutil 与 performance |

## 平台差异说明（高通/MTK/展锐等）

各厂商 **调频守护、电源 HAL、perfglue** 实现不同，**同名 sysfs** 可能不存在或语义不同。文档化时应写清 **SoC + 内核版本 + 分支名**，避免跨项目照搬命令。

## 大小核调度与「长尾帧」关系

游戏、相机预览、输入法动画等 **短时高负载** 若起始阶段落在中低核，可能出现 **首几帧极慢** 随后恢复的现象。Perfetto 上表现为线程 **长时间 Runnable** 却 **未迁移到大核**。处理思路包括：**提高该线程优先级**、**合理的 uclamp**、或应用层 **显式 affinity**（慎用，避免全局化）。

## 频率曲线与「跟手度」主观体验

**schedutil** 的 **ramp-up/down** 参数、厂商 **touch boost** 脉冲宽度，会显著影响 **滑动跟手度**。主观测试应结合 **120 Hz** 等高刷场景；客观指标可看 **touch latency**、**SF vsync 间隔**。BSP 与 UX 团队应约定 **同一套场景视频** 作为回归素材。

## 调试开关：手动 offline 对比

部分 userdebug 支持 **手动 offline 小核** 做对比：

```bash
adb shell cat /sys/devices/system/cpu/cpu7/online
# 写入 0 可 offline（若平台允许，量产勿依赖）
```

用于验证问题是否由 **小核在线策略** 或 **簇切换** 引起。

## 能耗与性能联合看板

单独优化 CPU 峰值可能导致 **续航劣化**。建议在调 governor/OPP 时同步记录 **mAh、壳温、PCMark** 或内部 **续航脚本**。下列 ASCII 表示三角约束：

```
        性能
         /\
        /  \
       /    \
      /______\
   功耗        温控
```

## 一次性导出 cpufreq 视图

```bash
adb shell "for p in /sys/devices/system/cpu/cpufreq/policy*; do echo ==== $p ====; cat $p/scaling_cur_freq; cat $p/scaling_governor; cat $p/scaling_max_freq; done"
```

便于贴进问题单，减少多轮追问。

## 硬中断与软中断对 CPU 轨道的干扰

高 **IRQ** 或 **NET_RX** 软中断占用某一 CPU 时，即便 **CPUFreq** 频率不低，应用线程仍可能 **长时间得不到运行**。在 Perfetto 中同时打开 **irq**、**softirq** 相关事件（若内核支持），并与 **sched_switch** 对照，可识别 **网络洪泛、错误驱动中断风暴** 等根因。

## 大小核迁移的「乒乓」现象

错误 **迁移阈值** 或 **util 估计噪声** 会导致任务在大小核间 **频繁迁移**，增加 **cache miss** 与 **调度开销**。表现为 **微卡顿密集**。处理上可结合 **厂商调度参数**、**降低迁移灵敏度**（需功耗评估）、或应用侧 **减少短时 burst 线程数量**。

## 游戏与相机场景的 CPU 预算

部分产品为 **游戏模式、专业相机模式** 定义 **CPU/GPU 预算**，与 **温控曲线** 联动。BSP 需提供 **可观测接口**（如当前 policy、thermal level）给算法团队，否则调参只能 **盲试**。

## 调参记录模板（建议字段）

| 字段 | 示例 |
|------|------|
| SoC / 内核 | SM8650 / 6.1 |
| governor | schedutil |
| 场景 | 微信滑动 1 分钟 |
| 指标 | 帧时间 P99、功耗 mAh |
| 结论 | 提升 touch boost 50ms 改善 P99，壳温 +1℃ |

坚持记录可避免 **半年后无人知道某节点为何如此**。

## 与 GPU、NPU 的协同说明

重负载 **GPU、NPU** 会拉高 **内存带宽与壳温**，间接触发 **CPU 限频**。因此 **纯 CPU trace 正常** 仍可能卡顿，需结合 **GPU 频率、DDR 频点、thermal** 联合判断，详见内存与 IO 专题。

## 任务放置（task placement）与前台组

Android 框架与厂商扩展常对 **top-app** cgroup 施加 **更高 min 频率或 prefer idle 限制**。若某应用未被正确识别为前台，可能得不到 **boost**。排查时应抓取 **`/dev/cpuset`** 与 **`/sys/fs/cgroup`** 相关视图（路径随版本与厂商变化），核对 **进程是否落在 top-app**。

## 锁频调试与量产回滚

研发中期常用 **脚本锁大核频率** 验证 **算法上限**。务必在 **提交前删除** 或 **属性门控**，避免 **user 镜像误带锁频脚本** 导致 **续航事故**。代码评审 checklist 建议单列 **「无调试锁频残留」**。

## CPU 占用「正常但卡顿」的再解释

有时 **CPU 利用率不高** 仍卡顿，原因可能是：**等待 GPU**、**等待 IO**、**futex 睡眠**、**Binder 另一端慢**。此时应看 **Perfetto 线程状态**（Running vs Runnable vs Sleep）而非仅 **CPU 利用率条**。

## 附录：现场访谈提纲（面向非内核同事）

当应用同事报告「卡」时，可依次问清：**是否仅充电时卡、是否仅某地区网络卡、是否仅后台下载时卡**。若答案为是，**优先排除电源与网络** 后再开 CPU trace。该习惯能减少 **大量无效内核侧投入**。

## 术语对照（便于文档检索）

**DVFS**：动态电压频率调节；**OPP**：内核可用频点表；**EAS**：能效感知调度；**PSI**：压力停滞信息。统一术语可降低 **跨部门沟通成本**，尤其在 **英文规格书 + 中文复盘** 混用团队中。

## 现场脚本示例：批量导出 CPU 拓扑与频点

下列 **adb shell** 片段可在问题单中一次性附上，便于远程同事复现环境（路径随内核与厂商分支略有差异）：

```bash
adb shell "echo '=== cpuinfo ==='; head -n 50 /proc/cpuinfo"
adb shell "echo '=== topology ==='; ls -la /sys/devices/system/cpu/cpu*/topology/"
adb shell "echo '=== cpufreq policies ==='; for p in /sys/devices/system/cpu/cpufreq/policy*; do
  echo --- $p ---
  cat $p/affected_cpus 2>/dev/null; cat $p/scaling_cur_freq 2>/dev/null
  cat $p/scaling_governor 2>/dev/null; cat $p/scaling_max_freq 2>/dev/null
done"
```

若设备使用 **per-CPU** 节点而非 `policy*`，将循环改为遍历 `cpu0..cpuN` 下的 `cpufreq` 子目录即可。

## 与内存带宽、GPU 联动的排查顺序

当出现 **「CPU 频率已满仍掉帧」** 时，建议按下列顺序排除，避免在错误子系统空转：

```
1) Perfetto：线程 Running 占比 vs Runnable（是否等锁/等 IO）
2) 简单 perf stat：IPC、cache-miss（是否 memory-bound）
3) devfreq / DDR 当前频点（是否带宽顶满）
4) GPU 频率与 thermal level（是否间接限 CPU）
```

ASCII 示意 **多子系统争用** 时的瓶颈传递：

```
        +--------+     +--------+
        |  CPU   |---->|  L3    |
        +--------+     +---+----+
                            |
        +--------+          v
        |  GPU   |-------->+  DDR  +<---- 相机/显示
        +--------+          +-------+
```

## 调频日志与厂商 debug 节点（通用原则）

部分平台在 **userdebug** 下提供 **sched 统计** 或 **频率决策** 的 debugfs/proc 节点，名称不统一。工程规范建议：**在项目 Wiki 固定一页「SoC X + 内核 Y 的可观测接口表」**，包含路径、读写权限、量产是否编译。避免工程师离职后 **只剩口头传说**。

## 小结：性能优化与「快稳省」口径对齐

CPU 侧优化必须同时满足：**峰值体验**（大核与 boost 可用）、**续航**（schedutil 与 idle 合理）、**温控安全**（throttle 曲线可解释）。交付给客户时，除帧率与启动数据外，建议附带 **同等场景下的壳温与 mAh**，证明未以单纯「烧机」换分数。

---

*文档归属：BSP「快稳省」知识库 · 性能调优专题 · CPU 篇。*
