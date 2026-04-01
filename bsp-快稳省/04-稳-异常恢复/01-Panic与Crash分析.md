# Kernel Panic 与系统崩溃分析

BSP 与系统软件团队在交付与维护过程中，不可避免会遇到内核 Panic、死机重启以及用户态 Native/Java 崩溃。本文从 Panic 日志结构解读（call trace、寄存器 dump、backtrace）、last_kmsg 与 pstore/ramdump 获取、addr2line/objdump/gdb 符号定位、常见 Panic 类型归纳、Android tombstone/dropbox/ANR 分析、crash 工具链与 T32、高通 minidump/ramdump 流程、以及 MTK AEE 与 SYS_REBOOT 等线索梳理一条可操作的**分析路径**，并穿插命令与排障要点，纳入「快稳省」知识库「稳—异常恢复」章节。

## 一、Panic 日志解读：Call Trace、寄存器 Dump 与 Backtrace

典型 ARM64 Panic 日志片段包含：`Unable to handle kernel paging request`、`Internal error: Oops`、`Call trace:`、`PC is at`、`LR is at`、以及各通用寄存器 `x0`～`x30`、`sp`、`pc`。**PC/LR** 指向故障指令或返回地址；**Call trace** 列出内核栈上的回溯帧，是定位首犯函数的最直接线索。

**阅读顺序建议**：

1. 从 **Oops 类型**判断：空指针、对齐错误、权限错误（用户态访问内核映射）等。
2. 查看 **fault address** 与 **ESR_EL1**（或对应架构字段），对照页表与模块映射。
3. 沿 **Call trace** 自下而上（从调用者到被调用者，具体格式因内核打印风格略有差异）找到第一个非通用内核路径中的驱动或子系统函数。
4. 若存在 **tainted** 标记（如专有模块加载），优先怀疑第三方 ko。

**排障**：若 call trace 被优化掉或显示 `?`，需确认是否开启了 `CONFIG_FRAME_POINTER` 或使用 ORC unwinder；否则回溯可能不完整。

---

## 二、Last_kmsg、Pstore 与 Ramdump 获取

### 2.1 last_kmsg（Android 常见）

重启后若文件系统仍可用：

```bash
adb shell cat /proc/last_kmsg > last_kmsg.txt
# 部分设备路径为 /sys/fs/pstore/console-ramoops-0
```

若无此节点，检查是否启用 `ramoops` 与 `pstore` 并预留物理内存区域。

### 2.2 Pstore / Ramoops

```bash
adb shell ls -l /sys/fs/pstore/
adb pull /sys/fs/pstore/ ./pstore_backup/
```

`dmesg-ramoops-*` 保存上次 panic 前的环形缓冲。配置需在内核与设备树中指定 `memory-region` 与 `record-size`。

### 2.3 Ramdump / Minidump

高通等平台在严重 fault 时可触发 minidump，由 BootROM/EDL 或专用工具抓取；需厂商文档与授权工具配合。现场应记录：触发方式、镜像版本、是否可稳定复现。

**排障**：若 pstore 为空，常见原因包括：未预留 ramoops 内存、被覆盖、或硬复位过早导致未 flush。

---

## 三、Addr2line、Objdump 与 GDB 符号定位

前提：与现场内核完全匹配的 **`vmlinux`（未剥离）** 或带调试信息的模块。

```bash
# 将 PC 虚拟地址转换为源码行（需减去正确 load offset，模块需加基址）
aarch64-linux-gnu-addr2line -e vmlinux -f -C 0xffffff800808xxxx

# 反汇编附近指令
aarch64-linux-gnu-objdump -d vmlinux | less

# GDB 加载 vmlinux
aarch64-linux-gnu-gdb vmlinux
(gdb) list *0xffffff800808xxxx
```

**模块地址**：从 `/proc/modules` 或 `sys/module/<name>/sections/.text` 取得加载基址，再加偏移。**排障**：若行号对不上，多为 **符号与运行内核不一致**（最常见错误）。

---

## 四、常见 Panic 类型与思路

### 4.1 NULL Pointer Dereference

日志含 `Unable to handle kernel NULL pointer dereference`。重点检查：未判空的指针、probe 失败仍使用 `platform_get_drvdata`、ioctl 路径上的用户指针校验。

### 4.2 List / Slab Corruption

出现 `list_add corruption`、`Bad slab` 等，多与 use-after-free、双重删除或并发无锁错误有关。研发镜像可启用 KASAN、slub_debug；量产侧靠 pstore 与代码审查。

### 4.3 Deadlock（含 Lockdep 报告）

Lockdep 打印 `possible circular locking dependency`。按锁链修改顺序；若已 panic，结合 `sysrq` dump 各线程 `blocked on`。

### 4.4 Stack Overflow

`stack depth limit` 或异常回溯中出现重复帧。检查内核栈大小 `CONFIG_THREAD_SIZE`、大型局部数组、过深的递归。

---

## 五、Android Tombstone、Dropbox 与 ANR

### 5.1 Tombstone

路径通常在 `/data/tombstones/tombstone_XX`，含信号、寄存器、全线程 backtrace、memory map。拉取：

```bash
adb pull /data/tombstones/ ./tombstones/
```

Native crash 同步关注 `logcat -b crash`。

### 5.2 Dropbox

`adb shell dumpsys dropbox --print` 或解析 `/data/system/dropbox` 下条目，可得到 system_server、Java crash、ANR 等结构化摘要。

### 5.3 ANR

traces 位于 `/data/anr/traces.txt`（路径随版本变化），或通过 bugreport 中的 `VM TRACES AT LAST ANR`。结合 `CPU usage`、`iowait`、锁等待判断是 IO、binder 还是死锁。分析时应同时打开「主线程栈」与「CPU 饱和线程」，避免只盯应用代码忽略 `binder` 或 `Jit thread pool` 等系统线程造成的误判。对 Input ANR，检查触摸分发链路与窗口焦点；对 Broadcast ANR，检查 `onReceive` 是否执行重活。可配合 `cmd activity` 或 `dumpsys activity` 查看顶层 Activity 与进程 adj。

**排障**：SELinux 拒绝可能导致 tombstone 不完整；需 `dmesg` 中 `avc: denied` 一并查看。

---

## 六、Crash Utility 与 T32

**crash**（基于 gdb 内核扩展）在分析 vmcore 时效率高：

```bash
crash vmlinux vmcore
crash> bt
crash> ps
crash> kmem -f
crash> mod -S /path/to/module-debug
```

需与 vmcore 架构匹配的工具链。常用扩展命令包括查看 per-cpu 变量、指定任务的 `task` 切换后 `bt`、以及 `mount`/`files` 辅助判断打开文件状态。若 vmcore 来自多 CPU，注意在 crash 中选择正确上下文再反汇编。**排障**：crash 启动报 ELF 与 vmcore 不匹配时，优先核对 `uname -r` 与构建号。

**Crash 实用子命令备忘**：`sys` 查看 panic 时间与机器信息；`log` 过滤内核 printk 缓冲；`foreach bt` 批量打印所有任务栈（输出量大，建议重定向）；`irq` 查看中断状态；`net` 粗看网络设备与套接字摘要。对 **DMA 与 IOMMU** 相关问题，可结合 `kmem -s` 与具体驱动结构体导出（需熟悉内核版本偏移）。若模块未加载符号，`mod -S` 路径需包含与现场一致的 `*.ko` 调试文件。

**T32（Trace32）** 为 JTAG/调试器方案，可在无法启动 OS 时检查寄存器、内存与断点，多用于芯片厂与深度硬件联合分析；BSP 工程师通常配合 FAE 使用。典型流程包括：连接目标、加载符号与镜像、在 early boot 或异常向量处下断、导出内存范围供离线比对。使用 T32 时应记录脚本与寄存器快照版本，便于后续复盘。对安全启动与加密镜像环境，需提前确认是否允许调试口访问。

**T32 与 crash 分工**：T32 适合「系统不再响应、无完整 vmcore」或 BootROM/TrustZone 边界问题；crash 适合「已有 vmcore、需在 C 源码级看结构体与全局变量」。现场应先尽量保留 **minidump/vmcore**，再决定是否上 JTAG，避免反复复位丢失现场。

---

## 七、高通 Minidump / Ramdump 分析流程（概要）

1. **触发**：Kernel panic、watchdog、或用户态通过 QDSS 等配置触发（依项目而定）。
2. **收集**：使用 QPST/QFIL/厂商指定脚本进入下载模式或使用 SDI 抓取 dump；注意版本与密钥权限。
3. **解析**：用高通提供的 **Ramdump Parser** 或内部平台将 ELF/分段文件导入，查看各 CPU 寄存器、DDR 镜像、关键结构体。
4. **关联**：将解析出的 PC/LR 与对应版本的带符号 ELF/`vmlinux` 做 addr2line；核对是否处于中断上下文、持锁状态。

**排障**：若 minidump 不完整，检查存储介质、USB 链路、以及是否被 early watchdog 打断。

**与 modem 侧联合**：当怀疑 CP 崩溃引发 AP 侧复位时，需同时索取 modem 侧日志与 `qxdmlog` 等工具输出，避免仅在 AP `last_kmsg` 中看到间接症状。子系统版本号（如 modem firmware build）必须与整机镜像发布说明一致，否则解析脚本可能按错误偏移解析结构体。

---

## 七（附）、日志时间戳与多源对齐

分析时务必统一时区与单调时钟：`logcat` 时间、`uptime`、`dmesg` 的 `printk` 时间戳在部分设备上基准不同。建议自动化在抓取开头写入 `date`、`cat /proc/uptime`，并在 PC 侧记录拉取时刻。对分布式系统（车机多域控）还需对齐各域 NTP 状态，否则很难把「谁先死」理清。将关键事件打到同一 timeline（如 perfetto）可显著降低沟通成本。

---

## 八、MTK AEE 与 SYS_REBOOT 分析

联发科平台常通过 **AEE（Android Exception Engine）** 收集异常信息，日志与 db 可能在 `/data/aee_exp`、`/data/vendor/aee` 或 `mobilelog` 打包中。关键字如 `AEE`、`KE`（kernel exception）、`NE`（native exception）。

`SYS_REBOOT` 相关 log 需结合 `last_kmsg`、`pstore` 与 `reboot reason` 属性（如 `sys.boot.reason`、`persist.sys.boot.reason`）判断是用户重启、recovery、watchdog 还是 kernel panic。

```bash
adb shell getprop sys.boot.reason
adb shell getprop ro.boot.bootreason
```

**排障**：AEE db 体积大，自动化中可只拉取摘要与对应 tombstone；注意用户隐私与存储空间。

---

## 九、综合分析清单（Checklist）

1. 记录**准确软件版本**与是否 root/userdebug。
2. 抓取 **last_kmsg / pstore / bugreport**。
3. Native：**tombstone** + `logcat`；Java：**dropbox**；ANR：**traces** + `cpuinfo`。
4. 用**匹配符号**做 addr2line；模块与 vmlinux 分开算基址。
5. 平台特有：**minidump**、**AEE db**、**reboot reason** 三方互证。

---

## 十、常见问题速查

| 现象 | 可能原因 | 动作 |
|------|----------|------|
| 有重启无 last_kmsg | pstore 未配或过早断电 | 检查 ramoops、延长 hold reset |
| addr2line 行号荒谬 | 用了错误 vmlinux | 核对编译哈希与 modules.order |
| tombstone 栈断裂 | `-fomit-frame-pointer` | 用 ORC/FP 重编或用 unwind 库 |
| 仅 userdebug 复现 | 断言或额外检查 | 对比 defconfig 与 sanitize 选项 |

---

## 十一、Kdump、Vmcore 与现场保存策略

在具备存储与启动时间的设备上，可配置 kexec 加 kdump：第一内核异常时切换到捕获内核，将 vmcore 写入磁盘或网络。嵌入式/Android 常因分区与尺寸限制改用 ramoops、pstore 与厂商 minidump。设计保存策略时，应约定**优先级**：先保证 ring buffer 与 call trace，其次关键进程内存片段，最后全量 DDR。自动化抓取脚本需处理 adb 断连、只读文件系统等边界，并带退避重试。与法务或隐私合规团队协作时，vmcore 可能含用户数据，需脱敏或限制采集范围。

---

## 十二、eBPF、Perf 与轻量观测（预防性）

在问题尚未演变为 panic 前，可用 `perf record -g`、`bcc`/`bpftrace` 脚本采样内核栈，观察异常热点与长尾延迟。对 binder、块设备、调度器延迟可编写固定 probe，作为版本对比基线。注意内核 ABI 与签名策略是否允许加载 eBPF 程序；user 版本可能完全禁用。此类数据可与长稳 KPI 关联，实现「未崩溃但已退化」的早期预警。

---

## 十三、跨平台线索：展锐与其他方案（简述）

除高通与 MTK 外，部分平台使用自有异常收集与重启原因寄存器。分析时应索取厂商手册，确认 dump 触发条件、文件格式与解析工具链。原则不变：**版本锁定符号**、**多源日志互证**（bootreason、last_kmsg、用户态 crash）。若厂商提供类似 AEE 的打包日志，优先使用官方解压与索引工具，避免手工损坏二进制块。

---

## 十四、协作与知识沉淀

建议建立「崩溃单」模板：环境、复现步骤、日志链接、符号版本、初步结论、责任人。对同一 PC 地址多次出现的栈，应沉淀为已知问题库，减少重复劳动。培训方面，新人可从 tombstone 阅读与 addr2line 实操入手，再进入 vmcore 与 crash 命令。定期回顾 top crash 与 top panic，驱动架构评审与测试补强。

---

## 十五、反汇编与内联函数定位技巧

当 addr2line 指向头文件或内联函数时，需用 `objdump -d` 对照 PC 附近指令，或 `gdb disassemble` 查看实际展开代码。Thumb/ARM 混合、BTI/PAC 等安全特性可能导致符号边界与预期不符，应以 ELF 中 `.symtab` 为准。对 JIT 或 eBPF 生成的代码，内核 panic 可能落在 trampoline 区域，此时应向上查找调用者帧。若模块被 strip，仅保留 `.symtab` 的 `*.ko.debug` 需与加载顺序一致地合并分析。

---

## 十六、Java Crash 与 Native 混合栈

部分崩溃表现为 `JNI ERROR` 或 `art` 抛异常后 native abort。应同时抓取 `logcat` 中 `AndroidRuntime` 与对应 tombstone，注意 `abort message` 是否指向 `Check failed`。对 `mediaserver`、`surfaceflinger` 等 native 核心进程，建议开启可承受的 debug 级别日志窗口复现，避免长期全局 verbose 撑爆存储。混合栈分析时，先确定最后一层 Java 调用是否传入非法指针或已释放对象，再下钻到 JNI 实现。

**Binder 与线程池耗尽**：当 tombstone 中出现 `binder` 相关阻塞或 `Transaction failed`，应抓取 `dumpsys binder`（视版本）与同一时间窗的 `logcat`，判断是否为服务端慢路径或死锁导致客户端连锁超时。此类问题有时表现为应用 ANR 而非直接 native crash，需要横向关联多条日志线。

---

## 十七、高通 Minidump 与 EDL 现场注意事项（补充）

抓取 minidump 前应尽量停止不必要的 USB 复用与整机复位，以免覆盖 BootROM 阶段状态。EDL/9008 类模式需在合规前提下使用授权线缆与工具；记录 **芯片安全状态**（是否允许 dump）与工具版本号。解析产物若缺少某 CPU 上下文，可能是捕获被提前终止，需与 **watchdog 超时**、**PMIC 下电时序** 对照。将 minidump 中的 PC/LR 与同一版本的 `vmlinux` 做 addr2line 时，注意是否启用了 **KASLR**：若启用，需使用带 ASLR 偏移的解析流程或厂商提供的 **relocated 符号** 工具，否则行号会整体错位。

---

**小结**：Panic 与 Crash 分析的核心是**现场日志完整性**、**符号一致性**与**平台专用制品**三者闭环。通用 Linux 技能（call trace、pstore、addr2line、crash）与 Android（tombstone、dropbox、ANR）及芯片方案（高通 ramdump、MTK AEE）叠加，才能将「偶现死机」逐步收敛为可修复的代码路径。建议团队维护符号服务器与版本索引，降低一线分析门槛；对高频问题建立「已知缺陷」标签，避免重复投入在低优先级噪声上，同时保留对新签名 panic 的敏感度。
