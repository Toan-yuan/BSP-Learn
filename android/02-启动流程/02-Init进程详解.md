# Init 进程详解：init.rc、属性、ueventd 与 SELinux

在 Android 中，**init 进程（PID 1）** 是用户态世界的 **第一个进程**，承担 **解析启动脚本、维护全局属性、拉起系统与厂商服务、加载 SELinux 策略** 等职责。动态分区与 **GKI/vendor_boot** 普及后，init 还参与 **first stage / second stage** 切换与 **逻辑分区映射**。现场大量 **开机卡住、服务反复重启、属性写失败** 都与 init 配置和策略密切相关。本文从 **源码入口、rc 语法、属性服务、ueventd、两阶段 init、vendor init** 展开，并给出 **可操作的调试思路与 ASCII 流程图**。

---

## 一、init 在系统中的位置

```
Kernel 启动
     |
     v
  /init (PID 1)
     |
     +-- 挂载 / 读写分区、准备 /dev /proc /sys
     +-- LoadBootScripts(init.*.rc)
     +-- StartPropertyService
     +-- 事件循环：处理属性变更、子进程信号、服务重启
```

主要源码位于 **`system/core/init/`**：`main.cpp` 串联 **SelinuxSetup**、**SecondStageMain**、**RunInitScripts** 等（具体函数名随版本演进）。init 既是 **服务监督者**（类似简化版 systemd），又是 **全局键值属性总线** 的 **唯一写入口（受权限约束）**。

---

## 二、init.rc 语法精要

### service 块

定义二进制路径、参数、权限、重启策略与 **SELinux 标签**：

```rc
service vendor.foo /vendor/bin/hw/vendor.foo@1.0-service
    interface vendor.hardware.foo@1.0::IFoo default
    class hal
    user system
    group system
    seclabel u:r:hal_foo_default:s0
```

**class**：`core`、`main`、`late_start` 等，`class_start late_start` 可批量启动。**critical** 服务失败可能导致 **boot failure**（视实现）。**oneshot** 表示 **不自动重启**。**disabled** 需由 **on trigger** 或 **start** 显式启用。

### on 与 trigger

```rc
on boot
    chmod 0666 /dev/foo
    start myservice

on property:sys.boot_completed=1
    start post_boot
```

**early-init、init、post-fs-data** 等 **内置 trigger** 划分启动阶段；**import** 引入 **分文件**，便于 **system/vendor** 分离维护。

### 常用 command

`mkdir`、`symlink`、`write`、`chown`、`chmod`、`setprop`、`exec_start`、`restart` 等。错误行可能导致 **整段解析失败**，需用 **`init` 调试版本** 或 **serial log** 查看早期报错。

---

## 三、属性系统（property_service）

属性为 **全局字符串键值**，由 init 集中管理：

| 前缀 | 典型语义 |
|------|----------|
| ro. | 只读，构建或早期启动写入 |
| persist. | 可持久化 |
| sys. | 运行时状态 |
| vendor. / ro.vendor. | 厂商域属性 |

```bash
adb shell getprop ro.build.fingerprint
adb shell setprop debug.force_window 1
```

**property_contexts** 与 **sepolicy** 决定 **哪些域可写哪些键**；调试时若 `setprop` 失败，优先 **avc denied** 与 **ctl.start** 权限。属性变更可触发 **on property:**，形成 **轻量事件驱动**，但不宜替代 **正规 Binder 服务** 做高频大数据通信。

---

## 四、ueventd 与设备节点

**ueventd** 根据 **`/system/etc/ueventd.rc`**、**`/vendor/ueventd.rc`** 等，在收到内核 **uevent** 时 **创建设备节点、权限与属主**。驱动 **probe 成功** 但 **用户态打不开** 时，需核对 **ueventd 规则** 是否与 **实际 sysfs 路径** 一致，并检查 **sepolicy** 是否允许 **hal 域** 读写该 **字符设备**。

---

## 五、first_stage_init 与 second_stage_init

支持 **动态分区** 的设备常在 **ramdisk** 中先跑 **first stage**：完成 **dm-linear / verity** 映射、挂载 **system/vendor** 等，再 **exec** 到 **second stage** 继续完整 **`init.rc`**。日志中若出现 **挂载点不存在、metadata 分区异常**，多与 **fstab、logical partition、slot** 配置相关。**搞错阶段** 会导致 **找不到 rc 文件或属性服务未起**。

---

## 六、SELinux 与 vendor init

init 早期加载 **sepolicy** 并切换 **enforcing**。**permissive** 仅用于开发诊断。厂商在 **`/vendor/etc/init/*.rc`** 定义 **HAL 与厂商守护进程**；必须与 **`BOARD_SEPOLICY_DIRS`** 中 **域定义** 同步，否则出现 **服务能起但一访问硬件就被拒绝**。**init 自身** 也受 **u:r:init:s0** 等规则约束，**越权 setprop** 会被拒绝。

---

## 七、调试建议

```bash
adb shell getprop | grep init
adb shell logcat -b events -d | grep init
adb shell dmesg | grep -i "init\|selinux"
```

**服务重启风暴** 时查看 **crash 原因**（segfault、权限）与 **依赖是否未就绪**（分区、HAL）。修改 **.rc** 后务必 **整体验证开机时序**，避免 **仅单测 adb 热改** 掩盖 **冷启动竞态**。

---

## 八、小结

init 是 **启动编排与属性中枢**；**rc 语法、trigger、属性、ueventd、SELinux** 五者缺一不可。后续 **《Zygote与SystemServer》** 承接 **Java 世界拉起**；**HAL 文档** 说明 **vendor init 与 manifest** 如何配对。建议读者在真机上 **对照 `init.rc` 与 `ps -A`** 画一张 **服务依赖草图**，加深记忆。

---

## 九、init 调试与解析失败排查

**语法错误** 会导致 **整文件跳过** 或 **服务未注册**；Android 较新版本支持 **init 调试日志级别**，可在 **cmdline** 或 **build variant** 中打开更详细输出。对比 **AOSP 同版本参考 rc**，用 **diff** 定位 **OEM 增量**。若 **import 顺序** 错误，可能出现 **属性未定义就读取**、**服务在依赖未就绪时启动**。

---

## 十、ctl.start / ctl.stop 与属性触发

通过 **`setprop ctl.start <service>`** 可手动拉起服务（受 **SELinux** 约束）。用于 **现场验证 rc 是否写对**；注意 **不要在生产脚本滥用**，以免 **绕过 class 管理** 造成 **时序问题**。**ctl.restart** 同理。失败时 **logcat init tag** 与 **dmesg** 同步查看。

---

## 十一、典型故障模式（案例化描述）

**案例 1：服务无限重启。** 查看 **退出码** 与 **tombstone**；若是 **权限** 问题，修 **sepolicy**；若是 **依赖 HAL 未注册**，修 **class_start 顺序或 manifest**。**案例 2：setprop 成功但行为不变。** 可能 **触发器未匹配** 或 **另一属性覆盖**；用 **`getprop -T`**（若支持）或 **log** 跟踪。**案例 3：first stage 挂载失败。** 检查 **fstab、metadata 加密、slot** 与 **内核驱动 probe**。

---

## 十二、vendor init 与 system init 的合并语义

最终运行时 **init 解析的是合并后的逻辑顺序**：**system 与 vendor** 的 rc 通过 **import** 交织。**OEM 应尽量避免覆盖 system 关键 trigger**，而是 **追加服务与属性**；若必须调整顺序，需 **全量开机回归** 与 **CTS 冒烟**。

---

## 十三、ASCII：属性驱动的简单状态机

```
   early-init --> init --> late-init --> boot --> boot_completed=1
        |           |            |          |              |
    mkdir/chmod   mount      class_start   start SF    启动后台任务
```

---

## 十四、与 Zygote 的交接点

**init 启动 zygote 服务** 后，**socket 权限与 seclabel** 必须允许 **system_server 与 zygote 通信**。若 **zygote 启动失败**，上层 **Java 服务全无**；此时应回看 **init 日志** 与 **zygote 可执行文件上下文**，而非直接怀疑 Framework。

以上 **调试技巧、ctl 属性、故障模式、vendor 合并与状态机** 是对 **init 详解** 的工程向补充；建议在 **userdebug** 设备上 **刻意制造一次服务崩溃**，观察 **init 重启策略与日志格式**，形成肌肉记忆。

---

## 十五、tmpfs、挂载选项与安全性

**`/dev`、`/mnt`、`/apex` 等** 在启动早期使用 **tmpfs 或绑定挂载**；错误 **挂载选项** 可能导致 **执行权限过宽** 或 **不可写**。安全审计会检查 **world-writable 目录**；init 脚本中 **`chmod 777`** 应 **极力避免**。

---

## 十六、APEX 与 init 的衔接（概念）

**APEX 模块** 在启动过程中 **挂载为 loop 设备** 并 **bind-mount 到 /apex 名称空间**；相关 **init trigger** 与 **失败回滚** 路径较复杂。若 **某 APEX 激活失败**，可能影响 **Mainline 组件版本**，需查看 **apexd 日志**。

---

## 十七、厂商 rc 命名规范建议

建议 **`vendor.<subsystem>.<purpose>.rc`** 统一命名，避免 **同名覆盖** 与 **import 顺序难查**。在 **Git 评审** 中要求 **注明依赖服务与 trigger**，减少 **隐式顺序依赖**。

---

## 十八、从 init 视角理解 watchdog

部分 **硬件 watchdog** 由 **内核或 PMIC** 维护；用户态 **init** 也可能参与 **喂狗**（视平台）。**用户态服务死锁** 若未触发 **内核 panic**，可能表现为 **软重启** 或 **HWM reset**；需 **对照原理图与 BSP 文档**。

---

## 十九、init 与日志旋转

**init 自身日志** 早期在 **kernel printk** 与 **logd** 尚未就绪时 **依赖串口**；后期 **logcat** 可观察 **服务重启**。理解 **日志时间线缺口** 可避免 **误判「没有日志」**。

---

## 二十、从 rc 到「可测试性」

为关键服务添加 **`restart` 计数属性** 或 **调试属性**（仅 userdebug）可提升 **可测试性**；量产需 **关闭** 或 **保护**。测试脚本可用 **`setprop ctl.restart`** 做 **混沌演练**。

---

## 二十一、与 systemd 的思维对照（仅类比）

传统 Linux **systemd** 与 Android **init** 都管 **服务与依赖**，但 **init 更轻量**、**与属性系统强绑定**、**与 Treble 分区脚本深度耦合**。不要 **照搬 unit 文件概念** 硬套。

---

## 二十二、课堂问答

**问：为何不把 init 换成成熟守护进程管理器？** 答：**历史、体积、启动速度、Android 专用特性（属性、selinux、first stage）** 已形成生态。**问：init 会阻塞吗？** 答：**单线程事件循环**；长命令应 **避免** 或 **异步化**。

---

## 二十三、背诵卡片

**service/on/import/trigger、ro/sys/persist、ueventd、sepolicy、first stage、vendor rc** —— **每张卡片能讲两分钟** 即合格。

---

## 二十四、init 与「只读分区」升级

**system 分区只读** 时，**持久化配置** 多在 **data 或 vendor**；init 脚本若 **写只读路径** 会失败。OTA 前后 **分区布局变化**（动态分区）可能导致 **旧 rc 假设失效**，需 **版本门控**。

---

## 二十五、协作：BSP 与 Framework 的接口

**BSP 团队** 交付 **内核、驱动、vendor rc**；**Framework 团队** 关注 **system rc 与服务**。接口文档应写明 **谁先谁后、依赖哪些属性**。合并冲突时 **禁止静默删除对方 trigger**。

---

## 二十六、从问题到命令（速查）

**服务没起来**：`getprop init.svc.<name>`；**属性不生效**：`getprop` 与 **selinux**；**设备节点错**：`ls -l /dev` 对照 **ueventd**；**早期挂**：**串口 dmesg**。四条命令覆盖 **init 相关八成现场**。

---

## 二十七、init 与「厂商魔改」风险

**过度魔改 init** 会导致 **GSI 无法验证、OTA 合并地狱**。建议 **把差异化沉到 vendor、HAL、独立守护进程**，保持 **system 侧 rc 尽量贴近 AOSP**，从 **长期成本** 看更省。

---

## 二十八、备份与回滚脚本

量产前维护 **一键回滚 fastboot 脚本**（含 **槽位与 vbmeta**），可在 **严重启动故障** 时 **分钟级恢复**。脚本需 **版本化** 与 **双人复核**。

---

## 二十九、与内核 panic 的边界

**init 无法修复内核 panic**；若 **反复 panic**，应 **停止改 rc**，转 **内核与驱动**。区分 **用户态重启** 与 **硬件重启** 靠 **last_kmsg 与串口**。

---

## 三十、温习建议

每日下班前用 **两分钟** 回想：**今天改的 rc 属于哪个 trigger？是否影响 vendor 分区？** 坚持一周，**init 思维** 会明显清晰。
