# AOSP 源码结构与编译系统

AOSP（Android Open Source Project）是由 **数百个 Git 仓库** 组成的可构建软件栈，日常通过 **Google 提供的 repo 工具** 与 **manifest XML** 批量同步。系统工程师要在海量目录中快速定位 **Framework、Native、HAL、内核与设备板级** 代码，并熟练使用 **Soong（Android.bp）→ Ninja** 的编译链路，才能把修改落实为 **可刷写的 boot/system/vendor 镜像**。本文在「目录语义—构建语法—常用命令—产物形态」四个维度展开，并附 **ASCII 依赖关系图** 与 **命令示例**，便于对照真机构建环境。

---

## 一、源码获取：repo 与 manifest

**repo** 本质是 Python 封装的 **多仓库 git 同步器**；**manifest** 列出路径、远程、分支与 **revision**。初始化工作区后，`repo sync` 按清单拉取或更新子项目。国内镜像可替换 `googlesource` 地址以加速，但需注意 **manifest 版本与分支** 与目标设备 BSP 是否一致，否则会出现 **device/kernel 缺失** 或 **版本不匹配**。

```bash
mkdir ~/aosp && cd ~/aosp
repo init -u https://android.googlesource.com/platform/manifest -b android-14.0.0_r1
repo sync -c -j$(nproc) --no-tags --optimized-fetch --prune
```

**manifest 片段化**：`default.xml` 常 `include` 其它 xml，决定是否默认包含 **kernel、vendor、device**。仅研究 Framework 时可自建 **local_manifest** 去掉无关项目；完整机型编译则必须拉齐 **BoardConfig** 所引用的 **内核与厂商树**。

---

## 二、顶层目录结构（详解 + ASCII）

```
aosp/
├── build/              Soong、产品模板、envsetup
├── frameworks/         API、services、av、native 框架
├── hardware/           HAL 接口（interfaces）与参考实现
├── system/             init、vold、sepolicy、core 库
├── device/             具体机型与板级
├── vendor/             厂商闭源或示例（真机常独立 git）
├── kernel/             预置或外部内核入口
├── packages/           Settings、Launcher 等应用
├── art/                运行时
├── bionic/             libc、linker
├── external/           第三方依赖
└── out/                编译输出（勿手改源树混用）
```

- **build/soong**：解析 `Android.bp`，生成 **Ninja** 文件；旧式 **Android.mk** 仍可能经 **kati** 过渡。  
- **frameworks/base**：`core/res`、`services/java`、`Android.bp` 模块密集，是 **system_server** 的主体来源。  
- **hardware/interfaces**：Treble 的 **接口真相来源**；实现分散在 **vendor/device**。  
- **system/sepolicy/public|private**：公共与私有策略；设备在 **BOARD_SEPOLICY_DIRS** 追加 **vendor 规则**。

---

## 三、Soong、Blueprint、Android.bp 与 Ninja

**Android.bp** 为声明式语法，描述 `cc_binary`、`java_library`、`hidl_interface`、`aidl_interface` 等模块。Soong 负责 **依赖解析、变体（arch、product）与生成 build.ninja**。**Ninja** 专注增量编译，适合超大规模 C++/Java 混合工程。

```bp
cc_binary {
    name: "demo_daemon",
    srcs: ["main.cpp"],
    shared_libs: ["liblog", "libbase"],
    vendor: true,
}
```

`vendor: true` 表示装入 **vendor 分区**，符合 Treble 对 **厂商组件位置** 的约束（具体属性以当前分支文档为准）。与 **Android.mk** 相比，bp **禁止任意 shell 逻辑**，可重复性更好，但也要求把条件逻辑上移到 **Soong 插件** 或 **产品变量**。

---

## 四、常用编译命令与环境

```bash
cd ~/aosp
source build/envsetup.sh
lunch aosp_arm64-eng          # 或产品名-userdebug
make -j$(nproc)               # 整机构建
m demo_daemon                 # 单模块（需在对应目录或依赖解析允许）
mmm packages/apps/Settings    # 指定路径模块
```

**lunch** 组合 **产品（product）** 与 **变体（eng/userdebug/user）**：`user` 关闭 root 调试接口；**userdebug** 兼顾日常开发与接近量产行为。**OUT_DIR** 可改到独立磁盘，减轻 SSD 磨损与备份成本。

---

## 五、镜像产物与分区语义

产物位于 **`out/target/product/<device>/`**：

| 产物 | 说明 |
|------|------|
| boot.img | Kernel + ramdisk（含 first stage 等） |
| system.img / system 目录 | GSI 对应的系统侧主体 |
| vendor.img | HAL、专有库、vendor init |
| dtbo.img | 设备树覆盖 |
| vbmeta.img | AVB 校验元数据 |
| super 相关 | 动态分区容器与 logical 切片 |

刷写前确认 **fastboot getvar all** 中 **分区表与槽位（A/B）**；动态分区设备常用 **fastbootd** 与 **LPFlash** 思路。**禁用 AVB** 仅用于实验环境，量产须维护 **密钥与 vbmeta 链**。

---

## 六、构建依赖图（ASCII）

```
Android.bp / Android.mk
        |
        v
     Soong / Kati
        |
        v
      Ninja
        |
        +--> C/C++ 编译、链接
        +--> Java/Kotlin dex、ART 配置
        +--> 镜像打包、签名、fec（视产品）
```

---

## 七、实践与排错建议

同步失败多为 **网络、磁盘空间、子模块冲突**；可 `repo sync` 重试或 `repo forall -c git reset --hard`。编译失败时优先看 **Soong 报错模块名**，再 **`m <module> -j1`** 单线程重现。**磁盘 inode 用尽** 会导致诡异链接错误，需清理 **`out/`** 或扩大文件系统。与 **HAL/启动** 文档联动：改 **sepolicy** 后需 **整编或单编 sepolicy 包** 并 **刷机验证**，避免仅推二进制导致 **策略与镜像不一致**。

掌握 **repo/manifest、目录职责、Android.bp、lunch/m/mm/mmm、镜像与 AVB 关系** 后，即可在 **启动流程** 与 **HAL 开发** 文档指导下做可验证的系统改动。

---

## 八、ccache、distcc 与构建加速（可选）

大规模迭代可启用 **ccache** 缓存 C/C++ 编译结果，显著缩短 **clean 后重编** 时间；分布式编译（如 **distcc**）在合规内网偶见使用，但需处理 **工具链版本一致** 与 **头文件路径**。Java 侧 **Jack 已淘汰**，现代栈以 **Soong + R8/D8** 为主，关注 **JAVA_HOME** 与 **内存** 配置即可。若 **dex2oat** 在 `make` 阶段耗时过长，可结合 **产品变量** 关闭部分优化做日常调试（勿用于量产）。

---

## 九、典型编译错误与定位顺序

1. **Soong 蓝图语法错误**：根据 `Android.bp` 行号修正 **模块类型、属性名**。  
2. **依赖未找到**：检查 **`shared_libs`、`static_libs`、`defaults`** 是否在 **同一分区可用**（vendor 不可随意链接 private）。  
3. **Java API 不匹配**：**API 级别** 与 **@hide** 符号是否在 **module sdk** 允许范围内。  
4. **链接器 undefined symbol**：多为 **VNDK/LLNDK** 与 **unbundled** 规则触发，应改用 **公开稳定 API** 或调整 **`vendor: true`** 与 **`sdk_version`**。  
5. **磁盘满**：`out/` 与 **ccache 目录** 同时检查 **inode**。

---

## 十、BoardConfig 与产品继承（概念）

**device/<vendor>/<product>/BoardConfig.mk**（或 Soong 等价配置）决定 **内核预置、分区大小、sepolicy 目录、HAL 包列表** 等。**`device.mk` / `product.mk`** 通过 **`inherit-product`** 链叠加特性。修改 **`PRODUCT_PACKAGES`** 时，注意 **system/vendor/product** 分区归属，错误放置会导致 **Treble 扫描失败** 或 **运行时找不到 .so**。

---

## 十一、ASCII：从修改到刷机验证

```
编辑源码 / Android.bp
        |
        v
   mmm 或 make <target>
        |
        v
  out/.../ 产物检查
        |
        v
 fastboot flash / OTA 包
        |
        v
 logcat / dmesg / VTS 子集
```

---

## 十二、与启动、HAL 文档的交叉索引

- 改 **init.rc** 或 **fstab** 属于 **device/vendor** 树，编译进 **ramdisk 或 vendor**。  
- 改 **HAL** 常需 **`mmm` + `vendorimage`** 并更新 **manifest**。  
- 改 **Framework 服务** 多需 **`systemimage`** 与 **API lint** 检查。将 **构建命令** 与 **分区语义** 对照记忆，可显著减少 **「编出来了但刷错分区」** 的低级失误。

---

## 十三、磁盘、inode 与 out 目录治理

AOSP **全量 out** 可达 **数百 GB**；CI 机器常挂载 **独立 SSD** 并周期性 **`rm -rf out`**。**inode 耗尽** 会表现为 **无法创建小文件**，需同时清理 **ccache** 与 **中间产物**。备份源码树时 **不要打包 out**，除非要做 **现场复现**。

---

## 十四、预编译二进制与许可证合规

**external/** 下大量第三方组件附带 **许可证文件**；产品发布需 **NOTICE 聚合** 与 **合规审查**。引入新的 **预编译 .so** 时，确认 **分区归属（system/vendor）** 与 **VNDK 规则**，避免 **链接非法或符号冲突**。

---

## 十五、Soong 插件与自定义模块（提示）

当 **Android.bp 表达力不足** 时，团队可能编写 **Soong 插件** 或用 **蓝图生成器** 生成 bp。此类改动 **影响所有开发者**，需 **代码评审与文档**，并在 **CI** 增加 **最小编译用例**。

---

## 十六、与厂商 BSP 的合并策略

厂商常以 **manifest xml** 追加 **device/kernel/vendor** 仓库；合并 **AOSP 上游安全补丁** 时，优先处理 **冲突文件**：`init.rc`、`sepolicy`、`BoardConfig`。**三方合并** 建议 **按模块负责人分域**，避免 **单人全树盲合** 引入 **开机回归**。

---

## 十七、本地开发机配置经验谈

**内存建议 32GB 及以上** 用于 **并行编译**；**SSD** 必备；**交换分区或页面文件** 可避免链接阶段 **OOM**。**Docker 内编译** 需注意 **大小写敏感文件系统** 与 **inode**。长期项目建议 **固定 JDK 与 Python 版本** 与 **CI 一致**。

---

## 十八、产物签名与密钥管理

**user** 构建使用 **发布密钥**；**userdebug** 使用 **测试密钥**。泄露 **平台密钥** 会导致 **伪造系统应用** 风险。**vendor 镜像** 若含 **闭源库**，仍需 **签名链一致** 以满足 **AVB**。

---

## 十九、从「能编过」到「能刷机」

编译成功只是 **一半**；还需 **fastboot 解锁策略、驱动安装、镜像分区表匹配**。**线刷包** 与 **卡刷包** 流程不同；**量产工具** 又有 **校验和与写号** 步骤。系统工程师应 **至少亲自完整刷机三次**：**干净刷、增量刷、回滚刷**。

---

## 二十、与 IDE 索引

大型工程可用 **clangd** 索引 **生成头文件路径** 加速跳转；**不要索引整个 out** 以免 **卡顿**。阅读 Java 可 **导入 frameworks 模块** 为 **实验项目** 辅助导航（非官方标准流程）。

---

## 二十一、小结式回顾

**repo 拉代码、lunch 选目标、Android.bp 描述模块、Ninja 增量编、镜像进 out、fastboot 刷分区、logcat 验证。** 七步 **背熟** 并能 **指出每步产物**，AOSP 入门即 **过关**。

---

## 二十二、持续集成（CI）要点

**CI** 应至少包含：**repo 同步、增量编译、单测（若有）、镜像尺寸与签名检查**。夜间可跑 **全量** 以发现 **隐性依赖**。**失败日志** 要 **归档 artifact**，便于 **与本地 out 对比**。**缓存 out 子集** 可加速，但 **策略变更后需失效缓存**。

---

## 二十三、新人 onboarding 检查表

第一周：**同步代码成功**；第二周：**单编一个模块并刷机可见**；第三周：**改一行 Java 日志并验证**；第四周：**读一个 HAL 接口文件**。完成四项再进入 **复杂 bug**，可降低 **挫败感**。

---

## 二十四、与开源合规

若向 **客户交付源码**，需附带 **许可证清单** 与 **构建说明**。AOSP 本身 **Apache 2** 为主，但 **external** 混杂多协议；**法务审核** 不可省略。

---

## 二十五、小结延伸与每日一练

当你能 **独立解释一次完整编译从 manifest 到 out 镜像的因果链**，并 **在同事卡住 Soong 报错时指出下一步**，说明 **AOSP 构建章节已内化为工作能力**。建议每日花 **数分钟** 随机查看 **一个 Android.bp** 模块，尝试 **口述其产物类型与分区归属**；坚持 **两周**，构建思维会 **显著巩固**。
