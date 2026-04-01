# Crash 分析与调试

## 一、Java Crash

**未捕获异常**  
当主线程或工作线程抛出未被捕获的 `RuntimeException` 等时，ART 会终止进程并在 logcat 中输出 **FATAL EXCEPTION**，包含异常类型、消息与 Java 栈。分析重点是栈顶业务代码与 Caused by 链，区分是 NPE、越界还是第三方库问题。

**应用无响应（ANR）**  
主线程在超时窗口内未完成输入回调、广播处理或无法处理输入事件时，系统弹出 ANR 对话框并生成 **traces.txt**（路径随版本在 `/data/anr` 或通过 bugreport 打包）。logcat 中可见 **ANR in** 与原因（Input dispatching、BroadcastTimeout 等）。需对比主线程栈是否阻塞在锁、I/O 或 JNI。

**Tombstone（与 Java 关联场景）**  
纯 Java 崩溃一般不写 Native tombstone；但若 ART 内部或 JNI 触发致命错误，可能同时出现 Native 回溯。此时需 Java 栈与 Native 栈对照阅读。

Java 侧调试工具包括 Android Studio Debugger、附加 JDWP、以及针对特定版本的 **heap dump** 与 **StrictMode** 预防性检测。

## 二、Native Crash

**Signal**  
非法内存访问、abort、除零等会触发信号（如 SIGSEGV、SIGABRT）。`debuggerd` 或新机制会生成 **tombstone**，包含寄存器、所有线程 Native 栈、内存映射、Build fingerprint 等。

**Tombstone 阅读**  
关注 **fault addr**、**Cause**、主线程 **backtrace**。若仅有 PC 偏移，需配合带符号的 `.so` 或带行号的 **debug 符号** 进行还原。

**Minidump**  
部分产品或 Chromium 系组件使用 minidump 格式上报，需用配套工具链解析，与 AOSP tombstone 流程不同但目的一致：可还原调用栈与模块列表。

**addr2line / llvm-symbolizer**  
将 PC 地址转换为源文件与行号，需与崩溃二进制完全匹配的未剥离符号或单独的 debug 包。架构（arm64-v8a 等）必须与工具链一致。

**ndk-stack**  
可直接喂入 tombstone 片段与符号目录，批量解析栈帧，适合快速初筛。

**objdump**  
查看段信息、反汇编热点函数，用于怀疑指令损坏或链接问题时深度核对。

## 三、Kernel Crash

**Kernel Panic**  
致命内核错误可能导致重启或卡死。现场依赖 **last kmsg**、**pstore**、串口日志或厂商 ramdump 工具。用户态 logcat 往往来不及记录最后一刻。

**Ramdump**  
将内存镜像导出到 PC 由厂商工具解析，用于驱动与底层稳定性团队。应用开发者通常只需确认是否触发 watchdog 或 OOM killer 等间接迹象。

分析内核问题需对应内核版本源码与 **vmlinux** 符号，与 Android Framework 问题排查路径不同。

## 四、ANR 分析要点

1. 从 **traces.txt** 找到问题进程的 **main** 线程栈。  
2. 检查是否等待锁：搜索 `waiting to lock`、持有者与获取顺序。  
3. 检查 **Input** 相关：是否主线程被耗时计算或跨进程 binder 阻塞。  
4. 结合 **am_anr** 等事件日志与 **CPU usage**，区分 CPU 饥饿 vs I/O 阻塞。  
5. 广播 ANR：看 `onReceive` 是否做重活，是否应改用 `goAsync` 或后台线程。

反复 ANR 应建立主线程耗时监控与卡顿堆栈采样（如 Systrace/Perfetto），在崩溃前发现问题。

## 五、GDB / LLDB 调试 Native 进程

**适用场景**  
开发 `userdebug`/`eng` 设备或自研镜像上，对 C/C++ 服务、HAL、JNI 库进行断点、单步、查看变量。

**一般步骤**  
确保符号与二进制匹配；以适当权限 attach 到目标 PID（或启动时由调试器拉起）；设置 **solib-search-path** 以便加载 `.so` 符号。LLDB 在 NDK 与 Clang 生态下使用渐广；GDB 在部分旧平台与嵌入式仍常见。

**限制**  
发布版 `user` 构建常剥离符号并启用优化，attach 体验差；SELinux 可能拒绝 ptrace，需临时策略或工程机。生产环境多用离线 tombstone + 符号还原，而非现场 GDB。

---

*Crash 分析的核心是「符号一致 + 时间线一致」：用对工具链版本，并把 logcat、traces、tombstone 放在同一复现场景下阅读。*
