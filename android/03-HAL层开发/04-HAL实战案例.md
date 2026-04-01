# HAL 实战案例：自定义 LED HAL（端到端）

本节以 **简化版 LED HAL** 为例，串联 **接口定义 → Native 实现 → VINTF manifest → SELinux → 编译集成 → 设备验证**。真实项目需按子系统规范拆分版本号与命名；此处强调 **工程步骤与排错顺序**，Sensor HAL 流程类似但涉及 **批量数据与回调**，复杂度高一级。

---

## 目标架构（ASCII）

```
+------------------+    Binder/AIDL     +-------------------+
|  Test CLI /      | -----------------> | ledservice        |
|  Framework 客户端 |                   | (vendor/bin/hw)   |
+------------------+                   +---------+---------+
                                                 |
                                                 v
                                        /sys/class/leds/...
```

硬件抽象为 **sysfs 节点**；真机可替换为 **ioctl + 内核驱动**。

---

## 步骤一：定义 Stable AIDL

路径示例：`hardware/interfaces/example/aidl/android/hardware/example/IExampleLed.aidl`

```aidl
package android.hardware.example;

@VintfStability
interface IExampleLed {
    boolean setOn(boolean on);
}
```

在同目录 **`Android.bp`** 中声明 **`aidl_interface`**，启用 **ndk 或 cpp** 后端，并设置 **`vendor_available`** 等属性以符合 Treble 分区规则（具体属性名以当前 AOSP 模板为准）。

---

## 步骤二：实现服务端

- 生成类 **`BnExampleLed`** 或 NDK **`IExampleLed`** 实现。  
- `setOn` 内打开 **`/sys/class/leds/*/brightness`** 写 `0`/`255`（权限与路径按板级调整）。  
- `main` 中 **`AServiceManager_addService`** 注册实例名 **`android.hardware.example.IExampleLed/default`**（与接口描述符规则一致）。

---

## 步骤三：init.rc

`vendor/etc/init/android.hardware.example-led.rc`：

```rc
service vendor.example-led /vendor/bin/hw/android.hardware.example-led-service
    class hal
    user system
    group system
    interface android.hardware.example.IExampleLed default
    seclabel u:r:hal_example_led:s0
```

`class hal` 与 **interface** 行随版本可能使用 **`class early_hal`** 等，请拷贝 **同平台已有 HAL** 的 rc 为模板。

---

## 步骤四：VINTF manifest

在 **`/vendor/etc/vintf/manifest.xml`** 增加片段：

```xml
<hal format="aidl">
    <name>android.hardware.example</name>
    <version>1</version>
    <fqname>IExampleLed/default</fqname>
</hal>
```

同时在 **device** 侧 **compatibility_matrix** 或 **framework** 侧矩阵中声明 **依赖**（若仅为厂商私有扩展，可走 **vendor interface 扩展规范**，避免破坏 GSI 通用矩阵，具体以组织规范为准）。

---

## 步骤五：SELinux（sepolicy）

新增域 **`hal_example_led.te`**（示意）：

```te
type hal_example_led, domain;
type hal_example_led_exec, exec_type, vendor_file_type, file_type;

init_daemon_domain(hal_example_led)

allow hal_example_led sysfs_leds:file rw_file_perms;
allow hal_example_led hwservicemanager:binder { call transfer };
allow hal_example_led system_server:binder { call transfer };
# 按实际客户端补充 domain
```

并给 **`/vendor/bin/hw/android.hardware.example-led-service`** 打 **`file_contexts`**：

```
/vendor/bin/hw/android.hardware.example-led-service   u:object_r:hal_example_led_exec:s0
```

编译后若 **`avc: denied`**，用 **`audit2allow`** 仅作草稿，务必 **人工审计** 最小权限。

---

## 步骤六：编译与集成

```bash
source build/envsetup.sh
lunch <product>-userdebug
mmm hardware/interfaces/example/aidl -j$(nproc)
mmm vendor/<your_company>/.../ledservice -j$(nproc)
make vendorimage -j$(nproc)
fastboot flash vendor vendor.img && fastboot reboot
```

单编后也可用 **`adb push`** 二进制与 rc（**仅调试**），量产必须以 **镜像** 为准并校验 **AVB**。

---

## 步骤七：测试验证

```bash
adb shell lshal | grep -i example
adb shell cmd -l   # 若有测试命令封装
# 或使用自写 vts/local 测试二进制链接 NDK 后端调用 setOn
adb shell getprop init.svc.vendor.example-led
```

预期：**服务 running**、**无 avc**、**LED 物理状态变化**。若 **Binder 获取失败**，查 **manifest 与实例名**；若 **写 sysfs 失败**，查 **sepolicy 与文件路径**。

---

## 小结

本案例覆盖 **AIDL 定义、服务实现、init、VINTF、sepolicy、编译刷机、验证** 全链路。迁移到 **Sensor** 时，把单向 `setOn` 扩展为 **异步流 + callback**，并注意 **线程池** 与 **Buffer** 生命周期。与知识库其他文档联动：**启动流程** 解释服务何时被拉起；**进程与通信** 解释 **Binder 与域隔离**；**Treble** 文档解释 **matrix/manifest** 原则。

---

## 扩展：Sensor HAL 差异要点

**Sensor HAL** 需处理 **批量事件、唤醒锁、直接通道（direct channel）** 与 **动态传感器列表**；接口方法数量远多于 LED。实现上常结合 **内核 IIO 或厂商 SDK**；测试需 **VTS + 实机标定**。可把 LED 案例的 **manifest/init/sepolicy 模板** 平移，再替换 **接口定义与实现体**。

---

## 扩展：权限与 `system_server` 客户端

若仅 **厂商 App** 访问自定义 HAL，应通过 **HIDL/AIDL 权限 gate** 或 **OEM 专用服务** 包装，避免 **任意三方应用** 获得 **硬件控制面**。**system_server** 直接调用时，需在 **sepolicy** 中 **明确 allow**，并评估 **binder 调用频率** 对 **开机耗时的影响**。

---

## 扩展：单元测试与 Mock

在宿主或 **Cuttlefish** 上可使用 **虚拟 sysfs** 或 **fake 驱动**；HAL 层可抽象 **LedBackend 接口** 注入 **Mock**，便于 **CI** 验证 **状态机** 而无需真灯。注意 **Binder 集成测试** 仍需 **真机或模拟器** 跑一轮。

---

## 扩展：OTA 后回滚验证

自定义 HAL 若写入 **persist 分区配置**，OTA 回滚时要确认 **旧版本服务仍可读配置** 或 **迁移逻辑**；否则 **双槽启动** 可能 **一侧正常一侧异常**。与 **OTA 章节** 的 **虚拟分区** 说明一并阅读。

---

## 扩展：ASCII 排错决策树

```
服务未运行? --> 查 init.rc / class_start
      |
      v
运行但客户端拿不到? --> 查 manifest 实例名 / ServiceManager
      |
      v
拿到但调用失败? --> 查 logcat + binder 事务
      |
      v
权限问题? --> 查 avc + sepolicy
      |
      v
硬件无响应? --> 查 sysfs 路径与内核驱动
```

---

## 扩展：交付清单（Checklist）

- [ ] AIDL 冻结标记与版本目录正确  
- [ ] Android.bp 模块进 **vendorimage**  
- [ ] init.rc **seclabel** 与 **file_contexts** 一致  
- [ ] manifest 与 **设备 matrix** 对齐  
- [ ] VTS/本地集成测试通过  
- [ ] 发布说明含 **API 变更与回滚策略**

以上 **Sensor 对照、权限、Mock 测试、OTA、决策树、Checklist** 将 **最小 LED 案例** 推广到 **可量产流程**；实际项目请替换 **占位路径与公司名**，并以 **平台基线文档** 为准校正 **Android.bp 属性名**。

---

## 量产补充：签名与 priv-app

若通过 **系统应用** 控制 LED，需 **platform 签名** 或 **priv-app 权限**，并更新 **`privapp-permissions` XML**。**NeverAllow** 规则可能禁止 **普通应用** 持有 **危险权限**。

---

## 日志等级与冗余

HAL 中 **`ALOGV` 默认不输出**；量产开启过多 **`ALOGD`** 可能影响 **I/O**。建议 **关键路径 `ALOGI`**、**错误 `ALOGE` 带错误码**。

---

## 资源泄漏检查

**fd、线程、锁** 在 **HAL 进程长驻** 场景下 **泄漏会累积**。使用 **LLVM 清理工具** 与 **长时间压力测试**（开关灯循环）验证。

---

## 与内核驱动的 ioctl 契约

若 sysfs 改为 **ioctl**，需在 **文档中冻结命令码与结构体版本**；内核 **升级** 时同步 **HAL**。可在 **VTS** 中加入 **非法参数用例**。

---

## 多 LED / 多色场景

扩展接口为 **`setPattern`/`setRgb`** 时，注意 **向后兼容**：旧客户端仍调用 **`setOn`**。可用 **默认实现映射** 到 **新模式**。

---

## 交付物模板（文字）

- 设计说明一页：**状态机、线程模型、错误码**  
- 测试报告：**VTS + 手工场景**  
- 发布说明：**分区影响、回滚步骤、已知问题**  

---

## ASCII：从研发到量产

```
原型验证 -> 安全评审 -> sepolicy 最小化 -> VTS -> 小批量试产 -> 全量 OTA
```

---

## 再扩展：与 Linux LED 子系统的对应

**`/sys/class/leds`** 由 **内核 LED 类** 导出；若 **驱动未注册 LED 类设备**，HAL **写 sysfs 会失败**。Bring-up 阶段先 **`ls /sys/class/leds`** 再写 **HAL**，顺序不可反。

---

## 再扩展：与内核配置的 Kconfig

某些平台 **LED 作为 GPIO** 或 **PWM**；需在 **内核 defconfig** 打开 **对应驱动**。仅 **用户态 HAL** 无法 **凭空创建设备**。

---

## 再扩展：与 Factory 测试模式

**工厂模式** 可能 **高频闪烁 LED**；需 **限制占空比** 避免 **硬件寿命问题**。**老化测试** 与 **用户体验测试** 要 **区分策略**。

---

## 再扩展：与客户定制需求

客户常要求 **呼吸灯、事件灯效**；接口上可扩展 **pattern 参数**，但 **向后兼容** 旧 **`setOn`**。文档中写明 **时序与优先级**（如来电优先于通知）。

---

## 再扩展：结语

本案例 **刻意保持短小**，但 **工程步骤完整**。读者可 **替换 LED 为振动马达、背光、GPIO 灯带**，复用 **同一套路**：**接口、实现、init、manifest、sepolicy、验证**。

---

## 最后一页：自我检查

合入前自问：**若明天 OTA 到百万台，最坏情况是什么？** 若答不出 **回滚与数据影响**，请 **继续完善** 再发布。

---

## 附：与通用 Linux LED trigger 的关系

内核支持 **heartbeat、timer、netdev** 等 **trigger**；HAL 可实现 **策略选择** 或 **暴露接口给 Framework** 切换 trigger。**不要与 sysfs 手写冲突**（同一 LED **多写者** 需 **仲裁**）。

---

## 附：与 PWM 背光 HAL 的类比

**背光调节** 也常经 **HAL**；错误处理要考虑 **渐变、闪烁、护眼模式**。LED 案例中的 **幂等与线程模型** 同样适用。

---

## 附：与内核调试接口

**调试阶段** 可 **临时开放 debugfs**；**量产必须关闭** 或 **严格权限**。HAL **不得依赖 debugfs 作为唯一通道**。

---

## 附：与客户演示脚本

准备 **一分钟 demo**：**adb shell** 调用测试命令 **开关灯**，同时 **展示 logcat 干净无 avc**。**可演示性** 帮助 **争取资源**。

---

## 附：与后续 Camera HAL 的跳跃

从 LED 到 **Camera** 是 **数量级复杂度跳跃**；请 **不要低估 Buffer、同步与 3A**。建议 **先完整跟读一个开源参考实现** 再动手。

---

## 附：全文字收束

**硬件不骗人，日志不骗人，契约不骗人；骗人的往往是跳过验证的「侥幸心理」。** 用 **流程** 打败 **侥幸**。

---

## 附：与电源管理策略

**休眠路径** 下 **LED 可能需关闭** 以 **省电**；HAL 应 **监听电源状态** 或与 **策略服务** 协作。**硬编码常亮** 可能 **无法过认证**。

---

## 附：与无障碍

**闪烁 LED** 可能触发 **光敏用户** 问题；若产品面向 **广泛人群**，需提供 **关闭选项** 或 **降低频率**。

---

## 附：与电磁兼容（EMC）

**GPIO 翻转过快** 可能 **引入辐射问题**；硬件团队可能要求 **限制边沿速率**。**软件需配合**。

---

## 附：与售后诊断

**售后模式** 可 **用 LED 组合闪码** 表示 **故障类型**；需在 **用户手册** 配图说明。**HAL 与文档** 同步更新。

---

## 附：与自动化产测

**产测工站** 通过 **隐藏接口或 UART** 驱动 LED **全检**；注意 **量产关闭调试口** 与 **权限收敛**。

---

## 附：与版本号命名

**包名与 HAL 名** 一经发布 **慎重修改**；**内部代号** 不要写进 **用户可见日志**。

---

## 附：与最终交付

交付包包含：**镜像、刷机说明、回滚说明、已知问题列表、接口版本表**。缺一项 **都不算完整交付**。

---

## 附：与用户体验文案

若 **设置界面** 暴露 **灯光控制**，文案需 **简明**，并说明 **权限与耗电影响**。**产品经理** 与 **系统工程师** 需 **对齐文案与真实行为**。

---

## 附：与后续迭代

**第一版 HAL** 只求 **正确与可测**；**第二版** 再考虑 **性能与扩展**。**过早优化** 会 **拖慢接口冻结**。
