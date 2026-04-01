# HIDL 开发详解：语法、实现与 VTS

**HIDL（HAL Interface Definition Language）** 用 **`.hal` 文件** 描述 HAL 接口，经 **hidl-gen** 生成 C++（或 Java）桩代码，服务端继承 **BnHw***、客户端使用 **BpHw***，通过 **HwBinder** 通信。尽管业界正向 **AIDL HAL** 迁移，存量设备与部分子系统仍大量依赖 HIDL，掌握其对阅读 AOSP 与维护旧栈必不可少。本文覆盖 **语法要点、代码生成、线程池、回调、VTS、init/VINTF/sepolicy 衔接、版本策略与排错**，并附 **命令与 ASCII 示意图**。

---

## 一、`.hal` 文件结构

```hal
package android.hardware.light@2.0;

interface ILight {
    setLight(LightType type, LightState state) generates (Status status);
};
```

- **package**：**主版本 @2.0** 体现在路径与命名；演进通常 **新开主版本目录**。  
- **types**：`enum`、`struct`、`union` 等同包或 **import**。  
- **interface**：方法可用 **`generates`** 描述返回；旧版风格可能不同，以 **当前树模板** 为准。

---

## 二、hidl-gen 与 Android.bp

`Android.bp` 中声明 **`hidl_interface`** 后，Soong 调用 **hidl-gen** 生成：

- C++ **`BnHw*` / `BpHw*`** 与 **`ILight` 纯虚接口**  
- 可选 **Java** 生成（子系统需要时）

```bp
hidl_interface {
    name: "android.hardware.light@2.0",
    root: "android.hardware",
    vndk: { enabled: true },
    srcs: ["ILight.hal"],
    interfaces: ["android.hidl.base@1.0"],
}
```

---

## 三、服务端实现与注册（C++ 示意）

```cpp
Return<Status> Light::setLight(Type type, const LightState& state) {
    // ioctl / sysfs / 厂商库
    return Status::SUCCESS;
}

::android::hardware::configureRpcThreadpool(4, false);
auto svc = new Light();
svc->registerAsService();
```

**线程池** 未配置或过小会导致 **回调排队、超时**；过大则 **浪费内存**。需结合 **HAL 负载** 调参。

---

## 四、客户端调用

通过生成的 **`ILight::getService()`** 取 **`sp<ILight>`**，再调用接口。**多实例** 设备使用 **实例名字符串** 区分。客户端应对 **`Return<T>` 做 `isOk()` 检查**，避免 **静默错误**。

---

## 五、回调、异步与 oneway

**callback interface** 与 **oneway** 方法用于 **事件上报**。注意 **同线程重入** 与 **持锁回调** 引发的 **死锁**；对 **进程死亡** 注册 **linkToDeath** 或等价机制，及时 **释放代理**。

---

## 六、HAL 测试：VTS

**Vendor Test Suite** 校验 **接口语义、版本、权限**。示例：

```bash
vts-tradefed run commandAndExit vts -m VtsHalLightV2_0Target
```

失败常见根因：**语义与注释不符**、**sepolicy avc**、**并发数据竞争**、**硬件 probe 未完成**。

---

## 七、init.rc、manifest 与 sepolicy

- **`vendor/etc/init/android.hardware.light@2.0-service.rc`**：`service` 行、`class hal`、`seclabel`。  
- **`manifest.xml`**：声明 **HAL 名与版本**。  
- **sepolicy**：`hal_light_default` **访问设备节点、hwbinder、hwservicemanager** 等。

三者缺一可出现 **服务不启动、客户端拿不到、拿到即 avc**。

---

## 八、版本演进与 Passthrough（遗留）

**小版本** 演进需 **向后兼容**；**大版本** 可 **断兼容** 但需 **matrix 与多版本并存策略**。**Passthrough** 便于移植 **Legacy .so**，但 **弱化隔离**，新项目应避免。

---

## 九、ASCII：hidl-gen 产物链

```
ILight.hal
    |
    v
hidl_interface (Soong)
    |
    +--> C++ 头文件 / BnBp 基类
    +--> Java（可选）
    |
    v
Light.cpp 实现并 registerAsService
```

---

## 十、调试命令

```bash
adb shell lshal | grep android.hardware
adb shell ps -A | grep hw/android
adb logcat -b all -d | grep -i hidl | tail -n 50
```

---

## 十一、与 AIDL HAL 迁移的接口对照

迁移时保持 **方法语义与错误码** 一致；先在 **Framework 侧 facade** 做 **双栈灰度**，再移除 HIDL。**VINTF** 需同时更新 **manifest**，避免 **OTA 后服务缺失**。

---

## 十二、工程清单（Checklist）

- [ ] `.hal` 与 **Android.bp** 模块名一致  
- [ ] **init.rc** `interface` 与 **实例名** 正确  
- [ ] **manifest/matrix** 版本匹配  
- [ ] **sepolicy** 最小权限审计通过  
- [ ] **VTS** 子集与 **冒烟开机** 通过  

---

## 十三、接口设计与幂等性

HAL 方法应尽量 **幂等**：重复调用 **setState** 不应产生 **未定义副作用**。对 **异步回调** 明确 **线程模型**，文档中写清 **可重入性** 与 **超时建议**，可显著降低 **Framework 侧 bug 率**。

---

## 十四、错误码与上层映射

将 **硬件错误** 映射为 **有限枚举**，避免 **把 errno 直接泄漏** 给 Java。**诊断日志** 可详细，**跨边界返回值** 应 **稳定且可测试**。

---

## 十五、与 libhwbinder、libhidlbase 的链接

确保 **Android.bp** 中 **`shared_libs`** 列出 **正确版本的 `libhidlbase`、`libhwbinder`**；混用版本会导致 **神秘崩溃**。升级 AOSP 大版本时 **优先 clean 相关模块**。

---

## 十六、Java 后端使用场景

当 **Framework 需直接调用 HIDL** 而 **避免手写 JNI** 时，Java 生成路径有价值；但 **高频路径** 仍建议 **Native**。具体以 **AOSP 该子系统官方实现** 为准。

---

## 十七、实战排错故事线（文字）

**现象：Lights HAL 随机断连。** 查 **hwservicemanager** 日志 → **服务进程崩溃** → **tombstone** 指向 **驱动 ioctl** → **内核日志 timeout** → 最终修复 **电源管理 ioctl 在 suspend 路径不可调用**。该故事体现 **跨层关联**。

---

## 十八、与 AIDL 迁移的测试对齐

**同一业务** 在 HIDL 与 AIDL 并存期，应维护 **相同 VTS 场景** 的 **双份用例** 或 **参数化测试**，避免 **单侧绿、单侧红**。

---

## 十九、HIDL 与「直接 ioctl」的边界

HAL 实现中 **直接 ioctl** 简洁，但 **难以 mock 测试**；建议 **薄封装驱动调用**，在 **单元测试** 注入 **假后端**。量产路径仍 **走真实驱动**，避免 **双路径行为漂移**。

---

## 二十、结构体对齐与 ABI

`.hal` 中 **struct** 布局影响 **跨版本 ABI**；不要随意 **重排字段**。跨语言（Java/C++）交互时 **注意大小端与对齐**（通常由工具链处理，但 **自定义内存布局** 要小心）。

---

## 二十一、日志中的敏感信息

**IMEI、序列号、密钥** 不应出现在 **默认级别日志**。HIDL 路径常接近 **硬件标识**；**日志评审** 应纳入 **Checklist**。

---

## 二十二、功耗：轮询与中断

**HIDL 服务** 若 **高频轮询 sysfs** 会 **耗电**；优先 **中断或 uevent** 驱动的事件模型。对 **传感器类** 尤其关键。

---

## 二十三、与厂商 CI 的离线测试

**无硬件 CI** 可用 **仿真与录制回放**；至少保证 **接口层编译与静态检查**。**有硬件 nightly** 跑 **VTS 子集** 可尽早发现 **驱动回归**。

---

## 二十四、文档模板建议

每个 HIDL 包维护 **一页 README**：**职责、线程模型、错误码表、已知限制、示例客户端命令**。新人 **上手时间** 可减半。

---

## 二十五、与 Kotlin/Java Framework 的协同

若 Framework 侧用 **Java 调用 HIDL**，注意 **线程切换与异常映射**；**阻塞调用** 勿在 **主线程**。此类问题 **表现为 ANR**，根因在 **跨语言 IPC**。

---

## 二十六、结语

HIDL 是 **Android 8–13 时代的重要基础设施**；掌握它是为了 **读懂存量与过渡代码**。当你能 **从 .hal 一路追到 tombstone 再回到驱动**，说明 **链路已打通**。

---

## 二十七、现场口述：如何向领导解释 HIDL 延期

**话术示例**：「我们在 **接口冻结** 后发现 **驱动时序与 HIDL 假设不符**，需要 **补 VTS 用例并调整回调线程**；若强行合入，**OTA 后可能相机无法打开**。」**把风险具象到用户场景** 比 **只讲技术名词** 更有效。

---

## 二十八、与 CMake 外部工程的协作

部分团队用 **CMake 预编译库** 集成进 **AOSP**；需注意 **ABI、STL、符号隐藏** 与 **VNDK** 规则。**混链** 问题常表现为 ** mysterious crash at load time**。

---

## 二十九、头文件污染

**在 .hal 实现中 include 过多私有头** 会 **拖慢编译** 并 **引入意外符号依赖**。**前向声明** 与 **PIMPL** 手法仍适用。

---

## 三十、与供应商 SL A

合同上明确 **HAL 缺陷分级与修复时限**；**P1 开机必现** 与 **P3 边缘场景** 应 **不同响应**。技术文档 **附件** 链接 **接口版本**。

---

## 三十一、从读书到讲课

尝试 **给同事讲二十分钟 HIDL**；准备 **三张幻灯：语法、生命周期、排错**。能讲清楚说明 **真懂**。

---

## 三十二、与 Android 14+ 趋势的备注

**大版本** 持续 **推进 AIDL**；HIDL **存量仍大**。学习策略是 **二者都懂，优先新接口**。

---

## 三十三、与 C++ 异常风格

项目若禁用 **异常**，HIDL 生成代码仍通过 **`Return` 表达错误**；团队规范要 **统一**：**不要在实现里混用 throw 与 Return**，以免 **边界行为不一致**。

---

## 三十四、与内存序

**HAL 与多线程驱动回调** 共享数据时，需 **原子或锁**；**数据竞争** 在 **VTS 偶现失败** 中最难查。建议使用 **ThreadSanitizer**（若平台支持）做 **压力测试**。

---

## 三十五、与静态分析

**clang-tidy、coverity** 可提前发现 **空指针与泄漏**；纳入 **CI** 后 **HIDL 服务崩溃率** 通常下降。**不要迷信工具**，但 **不要零工具**。

---

## 三十六、与代码评审清单（CR）

评审者核对：**接口是否幂等、错误码是否完备、日志是否脱敏、线程池是否合理、manifest 是否同步、VTS 是否更新**。逐项 **打勾** 再 **Approve**。

---

## 三十七、与新人培养

指定 **HIDL buddy**；第一周 **阅读生成代码**，第二周 **改一个日志**，第三周 **修一个 VTS 失败用例**。**小步成功** 建立信心。

---

## 三十八、与遗留代码的「棕色地带」

**无人维护的老 HAL** 是 **风险源**；应 **标记 owner** 或 **计划迁移**。**棕色地带** 越大，**事故概率** 越高。

---

## 三十九、与国际化团队协作

**接口注释** 建议 **英文为主** 便于 **跨国评审**；**内部设计文档** 可用 **中文**。**术语表** 双语维护最佳。

---

## 四十、终极自检

合入前 **闭眼回忆**：**服务名、实例名、manifest 节点、sepolicy 域、VTS 模块名** 五个字符串 **能否默写**？不能则 **暂缓合入**。

---

## 四十一、补遗：与 hwservicemanager 重启

若 **hwservicemanager** 重启，**已缓存的 HAL 代理** 可能 **失效**；客户端需 **重连逻辑**。**硬假设服务永不重启** 在 **现场压力场景** 下 **不成立**。

---

## 四十二、补遗：与低内存

**HAL 进程** 也可能被 **LMK** 影响（虽较少见）；**关键 HAL** 应 **配置合适 oom_adj** 与 **资源上限**（按平台指南）。

---

## 小结

HIDL 开发闭环为：**写 .hal → Android.bp + hidl-gen → 实现 Bn 接口 → init.rc + manifest + sepolicy → VTS 验证**。下一篇 **《AIDL-HAL开发详解》** 说明 **Stable AIDL** 与后端选型；实战见 **《HAL实战案例》**。
