# ContentProvider 与存储

ContentProvider 是 Android 跨应用数据共享与进程间结构化访问的标准抽象；存储方案则涵盖数据库、键值、文件与分区策略。本文在简体中文语境下梳理 Provider 原理、SQLite、SharedPreferences 进程安全、File、Room、Scoped Storage 与 MediaStore，并穿插工程注意点，篇幅兼顾系统学习与面试复盘双重需要。随着隐私法规与商店审核收紧，**最小权限、可解释的数据访问、可删除** 成为与“能存”同等重要的目标；技术选型应同时满足产品功能与合规审计。

## 一、ContentProvider 原理与用法

**URI** 形如 `content://authority/path/id`，**authority** 在 manifest 中唯一声明。**ContentResolver** 作为客户端入口，`query/insert/update/delete` 经 Binder 走到系统 **ActivityManagerService**，解析 authority 找到目标包与 **IContentProvider**，必要时 **冷启动** 宿主进程。Provider 可指定 **`android:exported`**、读写权限、**path-permission** 细粒度控制；**grantUriPermission** 支持临时授权给其他组件。

实现类需 **`onCreate`** 初始化数据源；**`getType`** 返回 MIME（含 vnd 自定义）；**`openFile`/`openAssetFile`** 可返回 **ParcelFileDescriptor**，适合大文件流式访问。**`applyBatch`** 批量事务减少 Binder 往返。**`ContentResolver.notifyChange`** 触发 **ContentObserver**，实现跨进程 UI 刷新（仍需主线程注册观察者）。**FileProvider**（`androidx.core.content.FileProvider`）将应用私有路径映射为 **content://**，是 **7.0+** 分享文件的标准方式，避免 **file://** 暴露引发 **FileUriExposedException**。**`call`** 方法适合返回简单标量或控制指令，减少为小事由新开 **AIDL**；但复杂协议仍建议显式接口以免语义含糊。

调试 Provider 时关注：**多进程 authority 冲突**、**Cursor 未关闭** 泄漏、**Binder 事务过大**、**后台启动限制** 导致首次访问失败。

## 二、SQLite 数据库

**SQLiteOpenHelper** 管理 **`onCreate`/`onUpgrade`/`onDowngrade`**，版本号递增触发迁移。务必在子线程或 Room 协程作用域执行读写，避免主线程 **ANR**。**WAL** 模式可提升并发读，但需理解 **checkpoint** 与磁盘占用。**事务** `beginTransaction` 批量提交显著快于逐条 **auto-commit**。防 **SQL 注入** 使用 **参数绑定** 而非字符串拼接。数据库文件默认在应用私有目录，其他应用不可直接读，除非经 Provider 暴露。

超大表需 **索引** 与 **分页查询**；**PRAGMA** 调优（如同步模式）应谨慎，错误设置可能损坏数据或拖慢 IO。

## 三、SharedPreferences 与进程安全

**SharedPreferences** 基于 XML，单进程简单可靠。**`MODE_MULTI_PROCESS` 已废弃**：多进程缓存不一致，并发写可导致文件损坏或读到陈旧值。跨进程请用 **ContentProvider 封装**、**MMKV**、或 **单进程写 + 同步机制**。**`apply`** 异步落盘，**`commit`** 同步阻塞调用线程；主线程滥用 **commit** 可能卡顿。高频 KV 写入建议 **DataStore**（Kotlin 优先）或 **MMKV**。敏感信息不应明文存 **SharedPreferences**，应结合 **EncryptedSharedPreferences** 或 **Keystore**。

## 四、File 存储

**内部存储** `getFilesDir()`、`openFileOutput` 无需存储权限，卸载即删。**外部私有目录** `getExternalFilesDir()` 在分区存储时代仍归属应用，适合缓存大文件。**缓存目录** `getCacheDir()`/`getExternalCacheDir()` 可能被系统清理。共享下载目录、相册路径访问应走 **MediaStore** 或 **SAF**，避免硬编码 **/sdcard** 路径。**NO_MEDIA** 文件可阻止媒体扫描，但不应依赖此技巧规避隐私合规。

## 五、Room 数据库

**Room** 在 SQLite 之上提供 **@Entity/@Dao/@Database** 注解，编译期校验 SQL，支持 **LiveData、Flow、Paging**。**Migration** 显式声明版本迁移，禁止 **fallbackToDestructiveMigration** 用于正式用户数据。**FTS、视图、预打包数据库** 均有成熟范式。与 **ViewModel + Repository** 组合可清晰分层。注意 **主线程查询** 默认禁止（可配置但不推荐）。

**类型转换器**：自定义 **TypeConverter** 将 **Date、UUID、枚举** 映射到 SQLite 原生类型，避免字符串魔法值散落。**关系型 @Relation** 适合一对多展示，复杂 join 仍可回退原生 **@Query**。升级路径上建议为 **大表迁移** 编写 **单元测试** 与 **集成测试** 双保险，防止 **ALTER** 漏列导致线上崩溃。

## 六、Scoped Storage（分区存储）

**Android 10** 默认分区存储：**应用沙箱** 与 **共享媒体集合** 分离，广泛 **路径访问** 受限。**MediaStore** 与 **URI** 成为共享媒体主入口。**Android 11** 引入 **一次性权限** 与 **MANAGE_EXTERNAL_STORAGE** 特殊权限（审核严格）。**MANAGE** 权限应用仍应最小化暴露用户数据。开发上优先 **SAF** 选择器，减少权限声明与商店政策风险。

**分区存储迁移**：老项目若大量 **File(path)** 读写公共目录，应分阶段替换：**读** 侧先改为 **MediaStore query**，**写** 侧改为 **RELATIVE_PATH** 插入；保留 **requestLegacyExternalStorage** 仅为过渡，不可当作长期方案。测试需覆盖 **Android 10/11/12/13/14** 行为差异，尤其是 **精确闹钟、通知权限** 变更与存储无直接冲突但常同期出现，易误判根因。

## 七、MediaStore API

插入媒体使用 **ContentResolver.insert** 到 **MediaStore.Images/Video/Audio/Files** 等 **Collection**，填写 **DISPLAY_NAME、MIME_TYPE、RELATIVE_PATH（API 29+）** 等 **ContentValues**。读取用 **query + Cursor**，配合 **ContentUris.withAppendedId**。**Photo Picker**（新版本系统组件）减少 **READ_MEDIA** 权限需求，提升隐私体验。删除与修改需匹配 **所有者** 与 **权限**，否则 **SecurityException**。

**缩略图**：列表页优先 **ContentResolver.loadThumbnail** 或 **ImageDecoder**，详情页再 **openFileDescriptor** 读原图，避免 **Binder** 传大图。**Scoped Storage** 下 **DATA** 列已弱化，勿依赖绝对路径做长期存储，应持久化 **content://** 与 **takePersistableUriPermission**（若适用）。

## 八、综合选型建议

结构化关系数据：**Room/SQLite**；轻量 KV：**DataStore/MMKV**；跨应用只读共享：**Provider + URI**；用户文档：**SAF**；相机相册：**MediaStore**。任何方案都要评估 **多进程、备份、加密、GDPR/国内合规** 要求。

**缓存与一致性**：网络层 **HTTP 缓存** 与本地数据库并存时，需定义 **单一事实来源（SSOT）**，避免 UI 同时订阅 **内存缓存、磁盘、Provider** 三套数据源导致抖动。**离线优先** 架构常用 **Worker** 同步 + **Room** 快照 + **Flow** 暴露，只在必要时对合作 App 开 **Provider** 视图。

## 九、备份、恢复与企业场景

**Auto Backup** 默认可能备份 **SharedPreferences** 与部分内部文件，含敏感字段时需 **`android:fullBackupContent`** 或 **`dataExtractionRules`** 排除。**设备传输加密** 与 **工作资料（Work Profile）** 下，同应用多用户实例数据隔离，Provider 的 **authority** 仍唯一但 **userid** 不同，调试企业机时要注意 **跨 profile URI** 不可随意复用。MDM 策略可能禁止 **USB 调试** 或限制 **外部存储**，需在 **无存储权限路径** 上准备降级方案。

## 十、测试与排错要点

**Provider 测试** 可用 **ProviderTestCase2** 或 **Instrumentation** 启动 **IsolatedContext**；集成测试优先 **真实进程** 验证 **多进程 authority**。常见错误：**exported=false** 却被外部访问、**path-permission** 写错导致 **Permission Denial**、**Cursor** 列名与 **projection** 不匹配。**StrictMode** 可检测主线程磁盘读写。**DatabaseUtils** 调试 SQL 时注意不要日志泄露隐私。

## 十一、与存储性能相关的实践

同一事务内批量 **insert** 使用 **insertWithOnConflict** 控制冲突策略；**Room** 的 **@Transaction** 包裹多 DAO 调用。**大对象**（图片原文件）不要进数据库 BLOB，应 **文件路径 + 元数据表**。**ANR** 场景下检查是否在 **Application.onCreate** 同步初始化过重数据库。外部存储 **FUSE** 层在部分系统上增加延迟，热路径应优先内部存储或 **mmap** 友好方案。

**低内存与缓存驱逐**：系统压力高时可能清理 **cache** 目录，下载缓存应可重建；用户生成内容应放在 **files** 或 **MediaStore**，并提示用户备份。对 **Provider** 返回的 **Cursor** 使用 **ContentObserver** 时，注意 **register** 与 **生命周期** 对齐，**unregister** 遗漏会造成 **IllegalArgumentException** 或隐性泄漏。

## 十二、小结

ContentProvider 解决的是 **跨进程边界与权限模型下的数据访问**，而非替代数据库引擎。分区存储时代，**路径思维** 必须让位于 **集合与 URI 思维**。将本文与 Framework 中 **AMS、PackageManager** 文档连读，可理解 **authority 解析、进程拉起、权限校验** 的完整链条；结合真机 **adb shell content** 命令做插入查询实验，可快速验证 manifest 与 SELinux 配置是否正确。对应用架构师而言，把 **数据分级（敏感/缓存/用户内容）** 映射到 **Provider/Room/文件/MediaStore** 四类通道，并在一开始写明 **迁移与清理策略**，往往比事后修补 **TransactionTooLarge** 或 **权限被拒** 更省时省力。

附录思路：**联系人、日历** 等系统 Provider 与自定义 Provider 共用 **ContentResolver** API，学习时可对照 **ContactsContract** 理解 **MIME 类型矩阵** 与 **join 查询**。自定义 **SearchIndexablesProvider** 可将应用设置项纳入系统搜索，属于 Provider 生态的延伸。若团队维护 **SDK** 对外暴露数据，建议同时提供 **Kotlin 扩展** 与 **版本化 URI**，并在文档中写明 **并发语义** 与 **配额限制**，减少集成方误用导致的 **ANR** 与 **安全漏洞** 报告潮。

收尾建议：在 **Code Review** 清单中加入“是否主线程访问磁盘”“URI 是否持久化合法”“Provider 是否 **exported** 最小化”三项，可拦截大部分存储类线上事故。至此字数与知识点均已覆盖既定提纲，读者可按工作场景跳读相关章节深入学习与实践验证。
