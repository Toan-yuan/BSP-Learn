# SystemUI 定制

## 一、SystemUI 架构总览

**SystemUI** 是 Android 中负责「系统级界面」的核心应用包，通常包名为 `com.android.systemui`，运行在 **system_server** 之外的独立进程中，通过 **Binder** 与 **StatusBarManager**、**NotificationManager**、**Keyguard** 等系统服务协作。

主要子域包括：

**StatusBar**  
顶部状态栏：信号、电量、时钟、图标策略、刘海/挖孔避让等。与 **NotificationIconArea**、**CollapsedStatusBarFragment** 等组件深度耦合。

**NavigationBar**  
三键或手势导航条，处理 **Back/Home/Recents** 或手势管道，与 **WindowManager** 的 **Insets** 与 **DisplayPolicy** 联动。

**NotificationPanel / Shade**  
下拉通知抽屉与快速设置容器，负责通知列表、堆叠、分组与动画。与 **NotificationEntry**、**Row** 视图及 **Media** 卡片等模块交互。

**QuickSettings**  
快捷开关磁贴（**QS Tile**），通过 **TileService** 扩展；系统磁贴与第三方磁贴统一由 **QSTileHost** 管理。

**Keyguard**  
锁屏界面与 **Bouncer**（图案/密码输入），与 **PowerManager**、**TrustManager**、生物识别回调协同，安全敏感路径多受 **SELinux** 与权限约束。

理解上述边界后，可避免把本属 **Settings** 或 **Launcher** 的逻辑错误塞进 SystemUI，减少合并冲突与升级成本。

## 二、组件级修改思路

**状态栏图标**  
常通过修改 **SystemUICustomization**、资源 **drawable**、**config_statusBarIcons** 或监听 **DemoMode** 做展示层定制。需注意 **IconManager** 与 **DarkIconDispatcher** 对深浅色主题的影响。

**下拉面板**  
调整 **notification_panel** 布局 XML、**PanelView** 行为曲线、**QsHeader** 高度等。大版本升级时 Google 常重构 **Shade** 包路径，建议以 **Overlay** 或尽量小范围 fork 降低维护面。

**快捷开关**  
新增系统磁贴需注册 **TileService** 与 **AndroidManifest** 声明，并在 **QSFactory** 或厂商扩展点注册；注意 **USER_SETUP_COMPLETE** 与用户开关记忆持久化。

修改前应用 **Systrace/Perfetto** 确认不会引入主线程卡顿；锁屏与状态栏路径对帧率敏感。

## 三、SystemUI Plugin 机制

AOSP 提供 **Plugin** 框架（如 **com.android.systemui.plugins**），允许在开发版或特定构建中动态加载接口实现，用于快速迭代 **QS**、**Volume** 等 UI 原型。量产机常关闭或限制插件加载，依赖 **RRO/SRO** 与源码补丁更常见。

使用 Plugin 时需签名与 **权限** 匹配，且清楚其 **非 SDK** 稳定性；升级大版本要逐项对照接口变更。

## 四、Custom View 集成

在既有 **Fragment** 或 **CollapsibleElement** 中嵌入自定义 **View** 时，应遵循 SystemUI 的 **Insets**、**Rtl** 与 **配置变更**（折叠屏、多用户）约定。避免在 **onDraw** 中做重计算；状态同步尽量通过 **ViewModel** 式托管或官方推荐的数据流，减少与 **StatusBarStateController** 状态机打架。

## 五、Overlay 资源替换（RRO / SRO）

**RRO（Runtime Resource Overlay）**  
独立 APK 仅含资源，通过 **`targetPackage`** 覆盖 SystemUI 的 **颜色、尺寸、字符串、布局** 等，无需重编 SystemUI。适合主题与轻度 OEM 差异。

**SRO（Static RRO）**  
构建时合并，启动更早生效，常用于出厂默认主题。

Overlay 无法修改 Java 逻辑；需要改代码时仍要 **vendor/priv-app** 或产品分支补丁。**overlayable** 标记（`overlayable.xml`）在 Android 10+ 约束可覆盖资源范围，定制前应检查目标 API 是否限制覆盖关键属性。

## 六、测试与兼容

重点覆盖：**分屏/画中画**、**锁屏通知**、**_heads-up_**、**Do Not Disturb**、**多用户**、**托管设备**。提交前跑 **Monkey** 与关键 **CTS** 子集（与 SystemUI 相关的界面测试），避免破坏 **Assist** 或 **Screenshot** 等系统契约。

---

*SystemUI 定制是「视觉差异化」与「可升级性」的博弈：优先 Overlay 与扩展点，谨慎大改核心状态机。*
