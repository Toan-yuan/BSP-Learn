# Launcher 定制

## 一、Launcher3 架构概览

**Launcher3**（及 **Quickstep** 变体）是 AOSP 默认桌面，负责主屏、应用列表、小部件与最近任务入口。其核心概念包括：

**Workspace**  
多页主屏网格，承载快捷方式、文件夹与 **Widget**。拖拽、对齐、**SpringLoaded** 文件夹等交互由 **CellLayout**、**Workspace** 控制器完成。

**AllApps（抽屉）**  
纵向或横向应用列表，常与 **AlphabeticalAppsList**、**RecyclerView** 实现配合，支持搜索与预测行（**Prediction Row**，视分支而定）。

**Widget**  
通过 **AppWidgetHost** 与系统 **AppWidgetService** 绑定；需在 **AndroidManifest** 声明 **receiver** 与 **widget 配置 Activity** 的应用侧配合。

**Folder**  
多个图标聚合，内部仍基于 **CellLayout**；打开动画与 **Preview** 由 **FolderIcon** 管理。

**Hotseat**  
底部固定栏，放置常用应用与「所有应用」按钮；与 **Workspace** 拖拽互通。

**SearchBar / QSB**  
搜索框对接 **GlobalSearch** 或厂商搜索 SDK；全屏手势时代常与 **Quickstep** 的 **Overview** 手势共享底部区域。

定制前先确认产品基于 **Launcher3** 还是 **Launcher3QuickStep**，二者与 **SystemUI Recents** 耦合度不同。

## 二、桌面布局定制（default_workspace.xml）

**default_workspace.xml**（及按屏幕配置变体）定义出厂默认图标、**hotseat** 占位与 **folder** 内容。解析在 **LauncherProvider** 或迁移逻辑中完成，OTA 升级可能触发 **grid migration**。

修改时注意：**屏幕密度与网格行列**（`numRows`/`numColumns`）、**横竖屏不同 XML**、以及 **多用户/工作资料** 的默认分离。错误配置会导致图标重叠或数据库升级失败。

部分厂商改用云端布局或 **SetupWizard** 后写数据库，与纯 XML 方案并存，需统一策略。

## 三、应用图标与 Widget 管理

图标形状与 **Adaptive Icon** 由 **IconShape**、**主题** 与 **IconCache** 决定。强制主题化需注意 **Bitmap** 缓存失效与 **Shortcut** 一致性。

**Widget 列表** 过滤可通过 **PackageManager** 查询与黑名单；禁用预装小部件要谨慎处理 **恢复出厂** 与 **CTS** 可见性要求。

## 四、壁纸管理（WallpaperManagerService）

Launcher 通过 **WallpaperManager** 设置与预览壁纸；**WallpaperColors** 影响 **StatusBar/NavigationBar** 对比度与 **Night Mode**。定制 **WallpaperPicker** 时需处理 **权限**（`SET_WALLPAPER`）与 **多显示器** 场景。

**Live Wallpaper** 与 **静态壁纸** 切换路径不同，测试应覆盖 **内存压力** 与 **旋转**。

## 五、最近任务（Recents / Overview）

**Quickstep** 将 **Recents** 与 **SystemUI** 的 **Overview** 手势深度集成：**TouchInteractionService**、**RecentsView**、**TaskStackChangeListener** 协同。定制任务卡片样式、锁定任务或 **Split Screen** 入口时，需同步修改 **SystemUI** 侧 **Overview** 相关代码，否则手势与动画不一致。

**ActivityManager** 提供的 **RunningTask** 信息受权限与隐私限制；勿依赖隐藏 API 做核心逻辑。

## 六、性能与产品化

Launcher 是用户最高频进程之一：**冷启动**、**滑动帧率**、**数据库加载** 必须优化。使用 **Systrace** 检查 **inflate** 与 **binder** 阻塞；图标与缩略图加载用 **Loader** 与 **LRU**。

上架产品需处理 **默认启动器** 选择器、**工作资料** 徽章与 **深链**。与 **GTS** 相关的默认应用策略在定制默认 Launcher 时尤需核对。

---

*Launcher 定制的核心是「网格数据模型 + 与 SystemUI 的手势契约」；动布局前先弄清 default_workspace 与数据库迁移链路。*
