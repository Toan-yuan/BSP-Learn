# SystemServer 与系统服务

下文从 SystemServer 进程启动流程出发，梳理 **ActivityManagerService**、**PackageManagerService**、**WindowManagerService** 的职责边界与典型协作关系，并说明通过 **ServiceManager** 查找服务及在系统镜像中扩展自定义服务时的注意点。适合已熟悉应用层四大组件、希望建立 Framework 全局认识的读者阅读参考。

## 一、SystemServer 启动概览

Android 系统在 Zygote 孵化出 `system_server` 进程后，会进入 `SystemServer.main()`。该入口通过反射调用 `com.android.server.SystemServer` 的 `run()` 方法，完成环境初始化、启动引导服务（Bootstrap）、核心服务（Core）、其他服务（Other）等阶段。`SystemServer` 使用 `startBootstrapServices()` 启动如 `ActivityManagerService`、`PowerManagerService`、`LightsService` 等无依赖或低依赖服务；`startCoreServices()` 启动 `BatteryService`、`UsageStatsService` 等；`startOtherServices()` 批量注册 `WindowManagerService`、`InputManagerService`、`PackageManagerService` 等大量系统服务。

服务多以 `ServiceManager.addService()` 或 `publishBinderService()` 形式注册到 Binder 服务管理器，供其他进程通过名称查找。`system_server` 是单进程承载绝大多数 Framework 服务的容器，其启动顺序由依赖关系决定，错误顺序会导致后续服务初始化失败或死锁。启动过程中 `Watchdog` 会监控关键线程心跳，若 SystemServer 主循环或 `ActivityManager` 等长时间无响应，可能触发 `watchdog` 重启，这在分析开机卡死或死锁日志时极为常见。不同大版本里 `SystemServer` 代码结构会微调（例如将部分服务迁入独立进程或延迟启动），但“先引导、后核心、再其他”的分层思路保持一致。厂商定制常在 `startOtherServices()` 末尾插入 OEM 服务，并依赖 `SystemServiceManager` 统一回调 `onStart`/`onBootPhase`，以便在 `PHASE_SYSTEM_SERVICES_READY` 等阶段做联动的安全策略与性能调优。

## 二、ActivityManagerService（AMS）

AMS 是 Android 四大组件调度的中枢，负责 Activity、Service、BroadcastReceiver、ContentProvider 的启动、生命周期与进程管理。

**Activity 生命周期**：AMS 通过 `ActivityStackSupervisor` 与 `ActivityRecord`、`TaskRecord` 维护栈结构。启动 Activity 时经过 `startActivity()` → `startActivityUnchecked()` → `realStartActivityLocked()`，最终通过 Binder 通知目标应用进程的 `ApplicationThread` 执行 `scheduleLaunchActivity()`，在应用主线程触发 `handleLaunchActivity()` → `performLaunchActivity()` → `Instrumentation.callActivityOnCreate()` 等回调。暂停、恢复、销毁同样由 AMS 驱动，与 `ActivityThread` 协同完成状态迁移。单实例、任务亲和性、`launchMode` 与 `Intent` flag 的组合在 AMS 内部决定目标栈与复用策略；`ActivityOptions` 影响过渡动画与多显示器启动行为。

**任务栈与多窗口**：任务以 `Task` 为单位，可包含多个 Activity；Recent 列表与 `TaskDisplayArea` 关联。分屏、画中画等多窗口模式下，AMS 与 `WindowManagerService` 协作决定窗口可见性与焦点 Activity。`RootWindowContainer` 将任务与显示设备绑定，折叠屏旋转时涉及任务迁移与尺寸配置变更。

**进程管理**：`ProcessRecord` 描述进程属性、OOM adj、线程优先级等。低内存时由 `ActivityManagerService` 触发 `LowMemoryKiller` 或应用层 `onTrimMemory`。进程死亡后 AMS 负责重启 Service、恢复可见 Activity 等策略。应用进程通过 `ActivityThread` 与 AMS 保持 Binder 长连接。后台执行限制（后台启动 Activity、隐式广播、Job 调度）随版本收紧，AMS 与 `AppOps`、电池统计协同 enforcement。**广播调度**中 ordered broadcast 有超时监控，主线程未及时处理可触发 ANR 日志指向 BroadcastQueue。

## 三、PackageManagerService（PMS）

PMS 负责 APK 安装、卸载、解析与权限授予。安装流程涉及 `PackageManagerService` 扫描 `PackageParser` 解析 `AndroidManifest.xml`，提取组件、权限、共享库信息，生成 `PackageSetting` 持久化到 `packages.xml` 等。`PackageInstaller` 与 Session 机制支持流式安装、分包与回滚；`Staging` 与 APEX 模块在较新系统上与分区镜像升级联动。

**APK 解析**：解析 manifest、资源表、签名（含 v2/v3）、共享 UID。增量安装与分包（split APK）由 `PackageInstallerSession` 管理。`dexopt` 与 `ART` 编译在 `PackageManager` 调度下于空闲或首次使用时完成，影响安装时长与启动性能。

**权限管理**：普通权限与危险权限区分；运行时权限由 `PermissionManagerService` 与 PMS 协同，`grantRuntimePermission()` 更新 `PackageManager` 可见状态。特权应用与系统签名应用可走不同校验路径。权限拆分、角色（Role）与 `AppOps` 叠加，形成“声明—授予—运行时控制”多层模型。

**Intent 解析**：`PackageManager` 的 `queryIntentActivities()` 等通过 PMS 内部 `IntentResolver` 匹配 action、category、data scheme，结合用户可见性、隐式广播限制（Android 8+）过滤结果。`PackageVisibility` 收紧后，应用需显式声明要交互的包名或使用可发现 API。

## 四、WindowManagerService（WMS）

WMS 管理窗口的添加、层级、焦点与动画。每个窗口对应 `WindowState`，组织在 `WindowContainer` 树中，与 `DisplayContent`、`TaskDisplayArea` 对齐。`WindowToken` 将同一组件的多个窗口归组；`InsetsSource` 与 `InsetsController` 管理状态栏、导航栏、IME 插入区域，影响内容与可布局边界。

**窗口层次**：Z-order 决定叠放顺序；`SurfaceControl` 与 SurfaceFlinger 侧 Layer 对应。输入法、状态栏、应用窗口各有默认层级策略。转场与 `SurfaceAnimationRunner` 将动画与 Layer 属性变更绑定，减少闪烁。

**输入事件分发**：触摸事件由 `InputDispatcher` 根据当前焦点窗口与触摸目标链分发；WMS 参与窗口几何与可点击区域计算，与 `InputManagerService` 紧密配合。`PointerEventDispatcher` 与触摸滑动冲突由策略层仲裁。

## 五、服务查找与 ServiceManager

Native 层 `ServiceManager`（`servicemanager` 进程）维护服务名到 `IBinder` 的映射。Java 侧通过 `ServiceManager.getService()` 或 `ServiceManager.waitForService()` 获取 Binder 代理。`system_server` 在启动时向 `servicemanager` 注册；应用进程一般不能直接 `addService` 系统级名字，除非具备相应权限或走 `SystemServiceRegistry` 暴露的 API。`ServiceManager` 本身也受 SELinux 约束，非法注册会在 logcat 出现权限拒绝。

## 六、添加自定义系统服务（扩展思路）

官方设备厂商常在 `SystemServer.startOtherServices()` 末尾调用自有 `XXXService` 的 `systemReady()` 前注册：实现 `Binder` 服务类，在 `SystemServer` 中 `ServiceManager.addService("custom.xxx", new XXXService(context))`；或使用 `SystemServiceManager.startService()` 纳入生命周期管理。需注意 SELinux 策略为 `service_manager` 添加允许规则，否则 `addService` 失败。应用层自定义服务通常用前台 Service 或 AIDL 绑定，不进入 `servicemanager` 全局表，除非走 OEM 修改的 Framework。自定义服务应谨慎处理多线程与权限校验，避免成为提权面。

从安全视角看，SystemServer 持有极高权限：能安装包、杀进程、读写系统设置。因此 Google 与厂商持续收紧 `hidden API`、强化 SELinux `neverallow`、并对 `system_server` 内 JNI 与 native 调用做审计。应用开发者虽很少直接修改 SystemServer，但阅读其启动片段可帮助判断系统行为：例如某功能依赖的服务是否在 `PHASE_ACTIVITY_MANAGER_READY` 之后才注册，解释早期开机广播收不到的原因。

## 七、与其它服务的协同要点

`InputManagerService` 在 SystemServer 中与 WMS 同时期启动，触摸与按键经 native `InputReader` 解析后交给 `InputDispatcher`，再由 WMS 提供的目标窗口信息完成投递。`DisplayManagerService` 管理逻辑显示设备、亮度曲线与 `WifiDisplay` 等路径，变更分辨率或刷新率时 WMS 与 AMS 需同步调整 Activity 配置。`AlarmManager`、`JobScheduler` 与 `PowerManager` 决定唤醒与后台工作边界，间接影响应用能否在特定时刻启动组件。`UserManager` 与多用户场景下，PMS 与 AMS 按用户隔离包数据与任务栈，SystemServer 在 `USER_STARTING` 等阶段广播生命周期。理解这些横向依赖，有助于解释“为何某一服务未就绪会导致另一功能整体不可用”的连锁现象。

再以 **ContentProvider** 为例：其发布与解析同样经 AMS 与 PMS：`ContentProviderRecord` 在安装阶段登记，`ContentResolver` 跨进程访问时 AMS 负责拉起宿主进程并缓存 `IContentProvider` 连接。若 Provider 的 `multiprocess` 或 `android:process` 配置不当，可能出现多实例或启动死循环，排查时需结合 PMS 的包信息与 AMS 的进程记录。Service 的 `bindService` 与 `startService` 两条路径在 AMS 中有不同队列与超时策略，前台服务通知缺失会在高版本直接被系统停止，这些策略均在 SystemServer 内实现。

## 八、调试与小结

`dumpsys activity`、`dumpsys package`、`dumpsys window` 分别面向 AMS、PMS、WMS 状态排查；`dumpsys activity processes` 可查看 OOM adj 与进程列表。开机阶段 `event log` 与 `system_server` 主日志中的 `SystemServerTiming` 标签记录各服务启动耗时，是优化启动时间的入口。性能调优还可关注 `bootchart`、`perfetto` 中 `system_server` 线程栈与锁竞争。SystemServer 集中启动三大核心服务，构成应用与 HAL、内核之间的策略与调度层。理解其启动顺序、Watchdog、横向服务依赖与各服务职责，是分析卡顿、窗口异常、安装失败与组件启动问题的关键基础；对 OEM 与平台工程师而言，这也是阅读 AOSP 时最值得反复对照的入口类之一。建议结合具体版本标签阅读 `SystemServer.java`，避免将旧版博客中的类名与调用顺序生搬硬套到新版本。随着 **Mainline** 模块与 **APEX** 推送增多，部分能力从 monolithic 镜像迁出，但 SystemServer 仍是观察“系统策略中枢”的最佳窗口。掌握上述脉络后，可进一步单点深入 `ActivityTaskManager`、`PackageManagerService` 内部类或 `WindowManagerPolicy`，形成由面到点的阅读路径，便于对照真机现象、日志与源码快速下钻并验证假设。
