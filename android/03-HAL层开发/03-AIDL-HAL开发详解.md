# AIDL HAL 开发详解：趋势、后端与迁移

Google 推动 **AIDL 用于 HAL**，目标是 **统一 IPC 描述语言**、降低 **HIDL 专用工具链** 成本，并与 **Java/Kotlin/NDK** 侧 AIDL 体验一致。**Stable AIDL** 保证跨版本 ABI 稳定；后端可选 **Cpp / NDK / Rust**，便于在不同语言中实现或调用 HAL。

---

## 为何从 HIDL 走向 AIDL HAL

- **一套工具链**：系统服务与 HAL 均可用 **aidl** 编译器生成代码。  
- **语言生态**：NDK 后端让 Native 客户端更自然；Rust 后端服务新兴安全关键场景。  
- **维护成本**：减少并行维护 HIDL 与 AIDL 两套生成器与运行时。

Treble 约束仍在：**接口稳定性、VINTF 声明、sepolicy** 与 HIDL 时代同等重要。

---

## .aidl 接口定义

```aidl
// IExampleLed.aidl
package android.hardware.example;

@VintfStability
interface IExampleLed {
    boolean setState(boolean on);
    int getBrightness();
}
```

**@VintfStability** 标记供 **Vendor Interface** 使用的稳定 AIDL，参与 **冻结的 API 面**；普通 AIDL 用于进程内或同镜像演进，规则更松。

---

## Stable AIDL vs Legacy AIDL

| 维度 | Stable（VintfStability） | Legacy |
|------|---------------------------|--------|
| 兼容性 | 跨 OTA 需严格版本管理 | 多随应用/system 同步更新 |
| 用途 | HAL、部分系统 API | 应用私有 IPC、内部服务 |

HAL 必须使用 **稳定 AIDL** 并配合 **版本化 package**（如 `android.hardware.light` 下的版本目录策略随指南演进）。

---

## 后端选型：CPP / NDK / Rust

- **Cpp backend**：与历史 HIDL C++ 风格接近，适合已有 Native HAL 团队。  
- **NDK backend**：头文件与 API 更贴近 **Android NDK** 习惯，JNI 桥接方便。  
- **Rust backend**：内存安全 + 并发安全，适合新写关键服务（需构建链支持）。

构建系统通过 **`aidl_interface`** 模块声明 **生成目标语言** 与 **导入依赖**。

---

## 服务实现与注册（概念流程）

1. 在 `Android.bp` 定义 **`aidl_interface`**，打开 **ndk/c/cpp/rust** 生成。  
2. 实现生成的 **`BnExampleLed`**（或 NDK/Rust 等价物）。  
3. 在 **`default` 服务进程** 中 **addService** 到 **ServiceManager**（具体 HAL 注册 API 随版本使用 **`AServiceManager_addService`** 等）。  
4. **init.rc** 启动 `android.hardware.example-service`；**manifest** 声明 HAL；**sepolicy** 放行 **binder 调用与硬件访问**。

伪代码（C++ NDK 风格示意）：

```cpp
// 服务端 main（示意）
std::shared_ptr<MyLed> led = ndk::SharedRefBase::make<MyLed>();
const std::string instance = std::string() + IExampleLed::descriptor + "/default";
ABinderProcess_setThreadPoolMaxThreadCount(4);
ABinderProcess_startThreadPool();
binder_status_t ret = AServiceManager_addService(led->asBinder().get(), instance.c_str());
```

---

## 与 HIDL 的对比

| 项目 | HIDL | AIDL HAL |
|------|------|----------|
| 定义文件 | .hal | .aidl |
| IPC | HwBinder | Binder（统一） |
| 工具 | hidl-gen | aidl |
| 线程池 | RpcThreadpool | ABinderProcess_* 等 |

---

## 迁移策略建议

1. **新子系统**：直接 AIDL + Stable。  
2. **旧 HIDL**：按模块逐步 **并行实现 AIDL 版本**，Framework 侧 **适配层** 切换，保留回退开关一轮 OTA。  
3. **VINTF**：为新接口 **增加 manifest 条目**，matrix **声明依赖**，避免仅改代码未改声明导致 **启动失败**。  
4. **测试**：沿用 **VTS** 思路编写 AIDL HAL 用例，并做 **CTS/VTS** 全量回归。

---

## ASCII：调用关系

```
+----------------+       Binder        +------------------+
| cameraserver   |  IExampleLed AIDL    | example-service  |
| (system)       | -------------------> | (vendor)         |
+----------------+                      +------------------+
                                                 |
                                                 v
                                          Kernel / sysfs
```

下一篇 **《HAL实战案例》** 给出从接口到 sepolicy 的端到端最小示例；HIDL 细节可参考同目录 **《HIDL开发详解》**。

---

## 冻结接口与向后兼容策略

**Stable AIDL** 一旦发布，**删除方法、改方法签名** 需走 **新版本接口文件** 与 **并存期**。内部可使用 **`@nullable`、集合类型** 等增强表达力，但须注意 **生成代码在 NDK/Java 的差异**。建议在团队内维护 **「HAL 变更评审清单」**：manifest、matrix、VTS、客户端适配四列打勾。

---

## NDK 后端头文件与生命周期

NDK 生成的 **`SpAIBinder`**、**`std::shared_ptr`** 风格与 **Cpp 后端** 不同；**引用计数** 与 **跨线程传递** 规则务必阅读 **官方 AIDL NDK 文档**。错误混用 **全局静态 Binder 对象** 可能导致 **关机挂起** 或 **内存泄漏**。

---

## Rust 后端适用场景

**Rust** 适合 **并发密集、错误类型丰富** 的新服务；构建时间与 **工具链版本** 需纳入 CI。与 **CXX 互操作** 时注意 **FFI 边界测试**。

---

## 与系统组件共用 AIDL 的边界

避免将 **仅 HAL 使用的接口** 与 **应用可见 AIDL** 混在同一包路径；**权限与可见性** 由 **ServiceManager + sepolicy** 决定，但 **包名与模块可见性** 仍影响 **误用风险**。

---

## 迁移中的双栈运行（短期）

可同时 **保留 HIDL 与 AIDL 实现**，Framework 侧 **facade** 根据 **属性开关** 选择路径，用于 **灰度**。注意 **双份进程与内存开销**，并在 **单一 OTA** 后移除旧栈以降低 **攻击面**。

---

## 调试 AIDL HAL 的 log 切入点

在 **`default` 服务 main**、**每个 Binder 调用入口** 打 **统一 tag**；客户端记录 **instance 名与重试次数**。**Binder 驱动日志** 在极端阻塞时辅助分析。

---

## ASCII：Stable AIDL 构建管道

```
 .aidl + @VintfStability
          |
          v
    aidl_interface (Android.bp)
          |
    +-----+-----+-----+
    v     v     v     v
   CPP   NDK  Java  Rust（可选）
```

---

## 小结段（扩展）

**AIDL HAL** 把 **接口描述、代码生成、运行时** 拉回 Android **主叙事**；迁移成功的关键是 **矩阵与测试先行**，而非仅 **编译通过**。完成本文与 **实战案例** 后，建议读者在 AOSP 树内 **对比同一子系统的 HIDL 与 AIDL 目录差异**，记录 **三条最显著变化**，巩固记忆。

---

## 冻结接口的文档化与 CHANGELOG

每个 **Stable AIDL** 建议在仓库内维护 **变更日志**：记录 **方法增删、行为变更、默认返回值**。跨 **两个大版本 OTA** 时，文档是 **兼容性问题定位** 的第一手资料。

---

## Parcelable 体积与共享内存

避免在 **单次调用** 中传递 **超大数组**；必要时使用 **图形/多媒体子系统** 成熟的 **buffer 句柄模式**。Parcel **过大** 会增加 **Binder 事务延迟与失败率**。

---

## service_contexts 与 sepolicy 成对评审

新增服务名要在 **`service_contexts`** 声明 **类型**，并在 **`.te`** 中限制 **find/add**。遗漏会导致 **getService 失败** 或 **过度宽松**。

---

## APEX 与 vendor 的依赖纪律

**Mainline APEX** 更新 **系统模块** 时，不得 **隐式依赖 vendor 私有符号**；跨边界交互应 **仅通过稳定 HAL/AIDL**。

---

## Rust FFI 与 panic 边界

Rust 服务若在 **回调中 panic**，可能 **拖垮进程**；需 **catch_unwind** 或 **隔离线程**。与 **C++ 客户端** 交互时明确 **对象所有权**。

---

## 灰度开关与恢复出厂

**特性属性** 默认值要考虑 **恢复出厂** 与 **无 persist 分区设备**；避免 **开关丢失导致 HAL 永远走旧路径**。

---

## dumpsys dump 接口

实现 **dump** 输出 **内部状态**（若平台支持），可显著缩短 **现场排障** 时间。

---

## ASCII：迁移时间线

```
T0 双实现并存
T1 默认切 AIDL + 监控
T2 移除 HIDL 与旧 manifest
```

---

## 补充：AIDL 与「面向未来」的模块边界

**Stable AIDL** 鼓励 **显式版本目录** 与 **清晰所有权**。把 **实验性 API** 放在 **独立包** 中，避免 **污染主接口**；成熟后再 **晋升** 到 **正式 HAL 包**。

---

## 补充：与 Kotlin 协程（概念）

Framework 若用 **协程** 调用 **Binder**，需注意 **取消与超时** 传播；**HAL 侧** 仍运行在 **Binder 线程池**，**不要假设协程上下文** 自动跨越。

---

## 补充：国际化与日志

**服务端日志** 若面向 **全球现场**，建议 **错误码稳定 + 英文技术描述**；用户可见字符串 **走上层 UI**，不要在 **HAL 硬编码中文提示**（除调试开关）。

---

## 补充：安全审计常见问题

**未校验客户端身份**、**过度开放 getService**、**在 HAL 执行 shell** 均属 **高风险**。审计时 **逐项否决**。

---

## 补充：结语

AIDL HAL 是 **统一工具链的方向**；迁移是 **过程** 而非 **事件**。保持 **小步快跑、可观测、可回滚**，比 **一次性大改** 更安全。

---

## 再附：速记三问

**一问：manifest 改了吗？二问：matrix 对齐了吗？三问：VTS 绿了吗？** 三问皆 **是** 才可 **合入主线**。

---

## 再附：与 Gradle 应用 AIDL 的对比

应用层 **AIDL** 与 **HAL Stable AIDL** 工具链 **相似但约束不同**；**切勿** 把 **应用教程** 直接套到 **VINTF 接口** 上。**@VintfStability** 与 **权限模型** 是 **核心差异**。

---

## 再附：与 Rust 异步运行时

若 **Rust HAL** 使用 **async runtime**，需明确 **Binder 线程与 executor 的映射**；**死锁** 常发生在 **block_on 误用**。

---

## 再附：团队代码风格

**统一 clang-format 与命名** 可降低 **合并冲突**。**接口文件** 尤其需要 **严格风格**，便于 **diff 审查**。

---

## 再附：与学术研究的接口

若论文 **提出新 HAL 能力**，工程落地仍需 **矩阵、VTS、隐私评估**；**研究原型** 不等于 **可发布代码**。

---

## 再附：收束陈述

**AIDL HAL 的本质仍是契约工程**：**把「能跑」提升为「可证明正确」**，平台才 **可演进**。

---

## 最后一问

**若下一版 Android 删除你依赖的隐藏 API，你的 HAL 客户端还能编译吗？** 若 **否**，请 **立刻重构**。

---

## 再附：与 Kotlin data class 映射

**Parcelable 生成** 与 **data class** 字段 **重命名** 会导致 **不兼容**；**@Deprecated** 迁移路径要写清。

---

## 再附：与 ProGuard/R8（应用侧对比）

应用混淆 **不适用于** HAL 服务端 **系统签名组件**；但 **测试 APK** 可能混淆，注意 **反射调用 AIDL** 的配置。**HAL 本体** 仍 **禁止依赖应用混淆规则**。

---

## 再附：与多进程服务

**同一 AIDL 接口** 多进程实现 **极少见**；若出现，需 **明确实例名与 manifest**。**路由错误** 会导致 **随机连错服务**。

---

## 再附：与云端配置

**云端开关** 改变 **HAL 行为** 要谨慎：**离线场景、合规、回滚**。最好 **默认安全、本地可解释**。

---

## 再附：与文档驱动开发

**先写接口说明一页**，评审通过再写代码，可 **减少返工**。**口头对齐** 在 **大团队** 中 **不可靠**。

---

## 再附：收束二

**Stable AIDL 是合同**；**合同需要版本号、签字（评审）与存档（manifest）**。记住这三要素。

---

## 再附：与下一代工程师

把你踩过的 **坑** 写成 **半页「反模式」** 传给后来者；**技术传承** 是 **团队资产**。
