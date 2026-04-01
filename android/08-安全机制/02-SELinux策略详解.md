# SELinux 策略详解

SELinux 是 Android **强制访问控制（MAC）** 的核心：在 **传统 DAC（所有者/读写执行位）** 之外，为每个进程与文件打上 **安全上下文**，由策略矩阵决定 **允许或拒绝**。Android 将 **大部分系统守护进程与应用** 约束在 **细粒度域** 中，降低 **单点漏洞** 打成 **全盘沦陷** 的概率。

## 一、MAC 与 DAC、Type Enforcement

**DAC** 由 **inode uid/gid** 决定访问，**root** 常可绕过。**MAC** 由 **策略** 统一裁决，**root 进程也有域标签**，并非无所不能。**Type Enforcement（TE）** 将主体标为 **domain**（如 `system_server`），客体标为 **type**（如 `system_file`），策略规则形如 **allow system_server system_file : file read**。默认 **无 allow 即拒绝**。

## 二、域、类型与访问向量

**域** 多与 **进程可执行文件** 的 **file_contexts** 入口绑定：启动时 **transition** 到对应域。**类型** 附着在 **文件、socket、属性、Binder 服务** 等。**访问向量** 描述 **读、写、打开、ioctl、Binder call** 等操作类别。Android 还使用 **mls/mcs** 等多级类别做 **多用户隔离**（实现细节随版本演进）。

## 三、Android 策略目录结构

AOSP 中 **sepolicy** 按模块拆分：**public**、**private**、**vendor** 等边界在 Treble 后更清晰。**platform** 与 **vendor** 策略通过 **ODM/OEM** 扩展；**system_ext**、**product** 分区也可携带 **额外 te**。构建时 **m4 宏** 与 **中间语言** 合并为 **单一 policy.conf**，再编译为 **二进制策略** 供内核加载。

设备上 **`sepolicy` 文件** 位于 **只读分区**；调试常用 **`sesearch`**、**`sepolicy-analyze`**（主机侧）与 **`auditd`/`logcat`** 中的 **avc: denied** 行。

## 四、file_contexts、service_contexts、property_contexts

**file_contexts**：路径正则到 **安全类型** 的映射，**restorecon** 依此打标签。**service_contexts**：**init 启动的服务**、**servicemanager 注册名** 与 **context** 对应，控制 **谁可注册/查找 Binder 服务**。**property_contexts**：**系统属性键** 与 **类型** 对应，限制 **哪些域可 setprop**。

三者与 ***.te** 规则共同构成 **启动链与运行时** 的访问控制面。定制 ROM 时，**新增守护进程** 必须 **新建域**、**标注可执行与数据目录**、**补全对 HAL、socket、属性** 的 allow，否则会出现 **服务起不来** 或 **功能残缺**。

## 五、te 文件语法要点（概念级）

**type** 声明类型；**typeattribute** 做 **属性组** 便于批量授权。**allow**、**neverallow**（编译期检查）、**dontaudit**（静默拒绝）是常见语句。**init** 域过渡用 **init_daemon_domain** 等宏。**binder_call**、**binder_transfer** 控制 **跨进程调用**。**hal_*_server**、**hal_*_client** 宏简化 **HIDL/AIDL HAL** 规则编写。

编写原则：**默认拒绝、按需最小放开**；对 **宽泛 allow** 使用 **neverallow** 约束；**vendor 与 platform 边界** 遵守 **Google GSI 兼容性** 要求。

## 六、Permissive 与 Enforcing

**Permissive** 模式下 **违规仅记日志不拦截**，用于 **新设备 bring-up** 或 **策略迭代初期**。**Enforcing** 为生产态。切换需 **内核 cmdline 或 setenforce**（受 **userdebug/root** 限制）。上线前必须在 **Enforcing** 下跑通 **全功能与 CTS**。

## 七、audit2allow 与策略迭代

日志中出现 **avc: denied** 时，可用 **audit2allow** 生成 **建议规则**，但 **不可盲用**：需理解 **是否应允许**、是否应用 **更窄类型** 替代 **宽松类型**。正确流程：**复现 → 分析主体客体类与权限 → 最小 allow 或改架构（换 socket、换 HAL）**。

## 八、CTS 与 SELinux

**CTS** 含 **SELinux  neverallow** 与 **文件标签** 等测试，确保 **OEM 定制** 未破坏 **安全基线**。**Treble** 设备上 **Vendor Interface** 与 **sepolicy 分离** 也需 **VTS** 相关覆盖。

## 九、常见 avc denied 解读示例（概念）

若日志出现 **scontext=u:r:untrusted_app** 访问 **tcontext=u:object_r:vendor_file**，多为 **应用试图读 vendor 只读文件**，通常应 **拒绝** 并改 **官方 API**。**system_server** 访问 **hal 属性** 被拒，可能是 **Treble 分离** 后 **属性未正确标注** 或 **缺 allow**。**init** 启动失败常与 **execute_no_trans** 或 **缺少 domain transition** 有关。每条 **avc** 需 **对照策略源** 与 **文件实际标签（ls -Z）**。

## 十、属性、socket 与 ioctl 细化

Android **大量使用 Unix socket**（如 **/dev/socket**）与 **Binder**。**selinux** 策略对 **unix_stream_socket connectto**、**use** 等有独立向量。**ioctl 白名单** 可防止 **驱动滥用**。定制驱动时除 **内核模块** 外，须在 **sepolicy** 中暴露 **有限接口**，避免 **万能 ioctl allow**。

## 十一、动态分区与虚拟 A/B 带来的标签维护

**动态分区**、**虚拟 A/B** 更新后 **重新打标** 流程需 **验证**，防止 **OTA 后 restorecon 不完整** 导致 **大量 avc**。自动化测试中增加 **启动后 selinux 状态** 与 **关键路径 avc 计数** 基线。

## 十二、厂商协作与 Google 参考策略

**GSI + 厂商 vendor sepolicy** 合并时冲突常见，需使用 **BOARD_SEPOLICY_DIRS** 顺序与 **neverallow 测试** 解决。**Android 版本升级** 常 **收紧 neverallow**，遗留 **宽泛规则** 需 **重构**。

## 十三、应用开发者何时需要关注

普通应用极少直接改 **sepolicy**；但若集成 **Native 可执行、root 守护、定制 ROM 预装**，则需 **配套 sepolicy**。**JNI 调用 shell**、**读写 sysfs** 在 **user 设备** 上常 **被 MAC 拒绝**，应 **改用 HAL 或官方 API**。

## 十四、域迁移（Domain transition）与启动图

**init** 解析 **.rc** 文件启动服务时，依据 **可执行文件 entry** 与 **seapp_contexts** 等配置 **切换域**。**zygote** **fork** 应用进程后落 **untrusted_app** 或 **isolated_app** 等域。**crash dump、perfetto、debuggerd** 各有 **独立域**，防止 **调试接口** 成 **提权面**。理解 **启动图** 有助于 **定位「为何此进程在此域」**。

## 十五、属性与 Treble 兼容性

**vendor 进程** 仅应 **set** **vendor 分区策略允许** 的属性；**platform 读 vendor 属性** 需 **显式 allow**，否则 **GSI 启动失败**。**build.prop 标签** 与 **分区挂载** 必须一致，**OTA** 后执行 **restorecon**。

## 十六、工具链与本地构建

**mm sepolicy**、**checkpolicy**、**secilc**（依版本）用于 **编译与语法检查**。**cil** 中间表示便于 **diff 策略变更**。CI 中启用 **sepolicy_tests** 可 **尽早发现 neverallow 违反**。

## 十七、小结

SELinux 将 Android 从 **「依赖 root 保密」** 推进到 **「策略可证明的拒绝面」**。理解 **TE、三类 context、te 语法、permissive 陷阱、ioctl/socket、域迁移、Treble 属性边界与工具链**，是平台工程师 **必备**；**avc 分析流程** 与 **GSI 兼容** 是 **集成重点**。应用工程师应会读 **avc denied** 以 **快速分责**，避免 **误判为 Java 层逻辑错误**。

## 十八、策略模块化与可维护性

大型 OEM 常将 **设备专属规则** 独立 **git 模块**，按 **芯片平台、运营商包** 条件编译。**宏封装** 重复 allow，**comment** 标注 **业务原因** 与 **JIRA**，避免 **半年后无人敢删**。**neverallow 测试失败** 时优先 **收紧新代码路径** 而非 **放宽全局策略**。

## 十九、调试清单（简版）

**setenforce 0/1** 对比行为（仅调试机）；**ls -Z** 查 **实际标签**；**dmesg | grep avc**；**复现最小步骤**；**sesearch** 查 **是否已有 allow**；**确认是否 multi-user/miui 等魔改** 叠加策略。修复后 **全量 CTS SELinux 相关用例** 与 **启动压力测试**。

## 二十、与 Zygote 应用沙箱的边界

**应用 Java 层权限** 拒绝不等于 **SELinux 安全**；反之 **SELinux 拒绝** 也可能 **与权限无关**。**Native 代码** 直接 **open/sysctl** 更易触发 **avc**。全栈问题需 **Java 异常栈 + avc + strace** 三联。

## 二十一、小结（收束）

掌握 **从 avc 到 te 修改** 的闭环，并守 **Treble 与 neverallow 红线**，即可在 **定制需求** 与 **安全基线** 间 **可持续迭代**。策略是 **活文档**，需与 **架构变更同步评审**。

## 二十二、容器与虚拟化（拓展）

部分设备探索 **Microdroid、pKVM** 等 **更强隔离**，SELinux 仍是 **基座**，之上叠加 **VM 边界**。若从事 **前沿平台**，需关注 **AOSP 安全公告与 CDD** 对 **虚拟化** 的 **新要求**，传统 **te 规则** 可能 **迁移到 hypervisor 策略**。

## 二十三、培训与知识传承

建议团队维护 **内部 FAQ**：**典型 avc**、**禁止模式清单**、**审批流程**。**新人 on-boarding** 用 **最小可改策略练习**（如 **新增只读 sysfs 接口**）比 **长篇理论** 更有效。

## 二十四、性能与策略规模

**策略过大** 可能 **略增启动与内存**，通常 **远小于业务瓶颈**，但 **极低内存设备** 仍需 **监控 sepolicy 体积**。**dontaudit** 过多会 **掩盖真实问题**，排障期可 **临时移除** 相关 **dontaudit** 以 **看清拒绝链**。

## 二十五、跨版本迁移注意事项

**Android 大版本升级** 常 **重命名域、拆分 hal 域、引入新 neverallow**。合并 **上游 AOSP sepolicy** 时优先 **三方合并工具** 保留 **本地定制注释**。**自动化合并** 后必须 **全量编译与启动冒烟**。

## 二十六、小结（最终收束）

SELinux 策略工程是 **安全与工程效率** 的平衡：**清晰分层、可测试、可审计** 的策略库，比 **临时补丁式 allow** 更能 **降低长期成本**。把 **avc 当作需求输入** 而非 **噪音**，团队文化上会 **更主动** 地 **在架构早期消除违规**。

## 二十七、与 AppOps 的协同理解

**权限弹窗允许** 后，**AppOps** 仍可 **记录与撤销**；**SELinux** 则在 **内核/HAL 边界** 拒绝 **非法路径**。用户看到 **「权限已开仍失败」** 时，工程师应 **同时查 AppOps、SELinux 与实现 bug**，避免 **单点归因**。

## 二十八、小结补遗

**国际化机型** 可能叠加 **区域法规模块**（如 **额外日志脱敏**），与 **sepolicy** 无直接冲突，但 **日志守护进程域** 需 **一致**。保持 **全球基线策略 + 区域补丁** 结构，可减少 **分支爆炸**。

## 二十九、结语

当 **策略、代码、文档** 三者 **同名同源**（**JIRA 号、设计链接**）时，**安全评审** 与 **问题回溯** 成本最低。建议 **每次合入 sepolicy** 附带 **风险评估一行** 说明 **攻击面变化**。
