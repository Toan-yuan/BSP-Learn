# HAL 架构与 Treble：从 Legacy 到 Binder 化

**HAL（Hardware Abstraction Layer）** 把特定硬件能力封装为 **稳定、可测试的接口**，使 Android Framework 不必直接依赖厂商驱动实现。**Treble** 在工程上把 **OS（system）** 与 **Vendor（HAL/驱动）** 分离，配合 **VNDK、VINTF、GSI** 形成可升级的契约体系。本节梳理 HAL 演进、类型与 manifest/matrix 的作用。

---

## HAL 的作用与演进

早期 **Legacy HAL** 多为 **C 头文件 + 共享库**，Framework 通过 **dlopen** 或静态链接加载，耦合紧、升级难。Treble 后主推 **Binder 化 HAL**（HIDL，现逐步过渡到 **AIDL HAL**），HAL 运行在独立进程，通过 **IPC** 暴露接口；另有 **Same-process HAL** 在部分性能极端场景保留。

```
Legacy:     Framework ----dlopen----> vendor.so
Binderized: Framework --Binder/HIDL--> hwbinder HAL process --> Driver
```

演进动机：**安全隔离**（SELinux 域细分）、**接口版本化**、**GSI 可换 system** 而保留 vendor。

---

## Treble 架构动机与设计

```
+-------------------+       VINTF        +-------------------+
|  System Image     |   manifest/matrix  |  Vendor Image     |
|  (Framework+API)  | <------------------> |  HAL + Kernel     |
+-------------------+                     +-------------------+
```

- **接口契约**：Framework 期望的 HAL 版本写在 **compatibility matrix**；设备实际提供的写在 **manifest**。启动时 **VINTF 检查** 可拒绝不兼容组合。  
- **VNDK**：限制 vendor 可链接的 system 库集合，避免 **私有 API 依赖**。  
- **GSI**：用通用 system 镜像 + 原厂 vendor 验证 Treble 合规。

---

## HAL 类型

| 类型 | 说明 |
|------|------|
| **Binderized** | 独立进程，通过 HwBinder/AIDL Binder 调用 |
| **Passthrough** | 兼容层：同一进程内调用 legacy 实现（逐步淘汰） |
| **Same-process** | 与调用者在同一进程，需严格签名与策略控制 |

Treble 合规设备上，新开发应优先 **Binderized + AIDL**（Google 方向）。

---

## HAL 接口目录：hardware/interfaces/

AOSP 在 **`hardware/interfaces/`** 下按子系统分目录，例如 `camera`、`audio`、`light`，内含 **`.hal` 或 `.aidl`** 与 **Android.bp**。厂商实现通常在 **`vendor/<oem>/`** 或 **`device/`** 树，通过 **PRODUCT_PACKAGES** 编入 **vendor.img**。

---

## VINTF manifest 与 compatibility matrix

**Manifest**（设备侧）声明：

- HAL 名称、版本、实例名（如 `default`）  
- 内核版本、Sepolicy 版本等事实  

**Matrix**（Framework 侧）声明：

- 所需的 HAL 主版本区间  
- 内核配置要求等  

不匹配时，`lshal` 正常但 **服务连接失败**，或开机日志出现 **VINTF** 相关错误。发布前应用 **VTS** 与 **CTS** 覆盖接口契约。

---

## 与 SELinux、init 的关系

每个 HAL 可执行文件在 **`vendor/etc/init/*.rc`** 中 `service` 启动，并赋予 **`u:r:hal_xxx_default:s0`** 一类域。策略缺失会导致 **Binder 调用拒绝** 或 **设备节点打开失败**。

---

## 实践检查清单

1. `adb shell lshal` 查看已注册 HAL 实例。  
2. 核对 **`/vendor/etc/vintf/manifest.xml`** 与 **`/system/etc/vintf/compatibility_matrix*.xml`**（路径随版本可能调整）。  
3. 新增 HAL 必须 **升版本号** 并更新 matrix，避免 OTA 后 **服务找不到**。

下一篇 **《HIDL开发详解》** 从 `.hal` 语法到 `hidl-gen` 与 VTS 测试展开；再下一篇对比 **AIDL HAL** 与迁移策略。

---

## 八、Passthrough 模式的遗留与风险

**Passthrough** 将 **Binder 代理** 与 **旧式 .so 实现** 绑在同一进程，利于 **快速移植 Legacy HAL**，但 **削弱进程隔离**、**模糊 SELinux 边界**，长期应淘汰。新立项应直接 **Binder 化 + AIDL**。阅读老代码时若看到 **`defaultPassthroughServiceImplementation`**，要意识到 **性能与安全 profile 与纯 Binder 服务不同**。

---

## 九、VNDK 与符号可见性（工程视角）

**VNDK** 提供 **版本化 .so 快照**，限制 vendor 进程 **可链接的 system 库集合**，避免 **Framework 私有符号被滥用** 导致 **升级崩溃**。若 HAL 或 vendor 守护进程链接了 **非 VNDK 白名单** 库，可能在 **新 OS 版本** 上 **直接无法启动**。构建期 **prebuilt 检查** 与 **动态链接器日志** 是常见抓手。

---

## 十、GSI + Vendor 联合验证流程（文字步骤）

1. 解锁或切换到可刷写模式（合规前提下）。  
2. 刷入 **匹配架构的 GSI system**。  
3. 保留或刷入 **兼容的 vendor/boot**。  
4. 首次开机观察 **VINTF 报错**、**HAL 崩溃**。  
5. 记录 **manifest/matrix** 差异，回到源码修 **版本声明或实现**。  

该流程是 **Treble 合规** 的核心实践之一，比单纯 **CTS 本地通过** 更接近 **跨版本升级** 真实压力。

---

## 十一、HAL 与内核驱动的职责切分

HAL 应封装 **硬件寄存器细节** 与 **并发策略**，向上提供 **稳定语义**；内核驱动负责 **中断、DMA、电源域** 等。**不要把复杂业务逻辑堆在 HAL 而驱动极薄**，否则 **测试困难**；也不要 **在 HAL 直接 mmap 任意物理地址**，以免 **安全审计失败**。

---

## 十二、ASCII：Treble 验证闭环

```
修改 HAL/manifest
      |
      v
  编译 vendor.img
      |
      v
  刷机 + lshal + logcat
      |
      v
  GSI 交叉验证（可选）
      |
      v
  VTS 子集 + 发布评审
```

---

## 十三、与 Camera/Display 知识库的映射

**Camera Provider / Device HAL**、**Composer HAL** 均属于 **Binder 化 HAL** 典型代表；图形栈还涉及 **Gralloc、Allocator** 等接口。阅读本库 **图形显示** 扩展章节时，可把 **HAL 接口文件路径** 与本文 **VINTF、sepolicy** 对照，形成 **「接口—进程—策略」** 三联单。

以上 **Passthrough、VNDK、GSI 验证、职责切分、闭环图** 延伸了 Treble 的 **落地方法**；具体语法与代码生成见 **HIDL/AIDL** 两篇与 **实战案例**。

---

## 十四、供应商软件栈分层（SOC 视角）

**SoC 厂商 BSP** 常提供 **HAL 参考实现、内核驱动、相机算法库、调制解调器固件**。Treble 要求 **与 OS 边界清晰**：**可随 system 更新的部分** 应尽量 **不依赖私有符号**；**必须随硬件走的部分** 放入 **vendor** 并 **manifest 声明**。集成时避免 **把大量业务逻辑塞进 HAL** 导致 **测试困难**，也避免 **把硬件细节泄漏到 Framework**。

---

## 十五、兼容性矩阵的「硬失败 vs 软降级」

**矩阵不匹配** 有时 **阻止开机**（硬失败），有时仅 **记录日志并禁用特性**（软降级），取决于 **子系统实现**。发布前应 **明确策略**：对 **安全相关 HAL** 倾向 **硬失败**；对 **可选传感器** 可 **软降级**。

---

## 十六、GSI 刷机常见坑

**架构不匹配（arm64 vs arm）**、**vendor 过旧**、**boot 与 system 主版本不一致**、**vbmeta 未同步** 均会导致 **无法启动或反复重启**。刷机脚本应 **校验指纹与槽位**。

---

## 十七、HIDL 与 AIDL 共存的团队流程

迁移期建议 **接口评审会** 同步 **HIDL owner 与 Framework owner**，维护 **接口对照表** 与 **弃用时间表**。**CI** 增加 **manifest 解析测试**，防止 **漏改 XML**。

---

## 十八、与 CTS/VTS 门禁的关系

**Treble 合规** 不等价于 **功能完备**；**CTS/VTS** 是 **最低门禁**，OEM 仍应建立 **场景测试（相机、通话、充电、热插拔）**。**HAL 崩溃率** 与 **Binder 超时** 应纳入 **质量看板**。

---

## 十九、ASCII：OEM 交付视图

```
Google AOSP + 设备树
        +
芯片商 BSP（HAL/驱动）
        +
OEM 定制（UI/应用/策略）
        |
        v
   可 OTA 的 system/vendor/boot 组合
```

---

## 二十、合规与区域法规（简述）

部分区域对 **射频、相机、数据留存** 有 **强制要求**；HAL 层常承担 **硬件开关与状态查询**。设计接口时预留 **审计日志钩子**（在合规允许范围内）可降低 **认证返工**。

---

## 二十一、可观测性：指标与告警

建议对 **关键 HAL** 采集 **调用延迟、错误率、重启次数**；与 **云端或本地诊断** 对接时 **脱敏**。**Binder 超时次数** 是比 **单纯崩溃次数** 更早期的 **劣化信号**。

---

## 二十二、与硬件 FMEA 的衔接

**硬件失效模式**（传感器卡死、PMIC 异常）应在 **HAL 层映射为可恢复错误**，避免 **无限重试导致过热**。软件 **退避策略** 与 **硬件看门狗** 需 **联合设计**。

---

## 二十三、团队角色分工建议

**接口负责人** 维护 **.hal/.aidl 与矩阵**；**实现负责人** 维护 **驱动与性能**；**集成负责人** 维护 **init、sepolicy、VINTF**。三者 **周会同步** 可减少 **甩锅与返工**。

---

## 二十四、结语式提醒

Treble 不是 **文档概念**，而是 **发布纪律**：**每次改接口都要问：manifest 更新了吗？VTS 跑了吗？回滚路径清楚吗？** 养成习惯后，**量产与 OTA** 会显著省心。

---

## 二十五、与供应链协同

**芯片交期、驱动版本、HAL 接口冻结点** 往往 **不同步**；项目计划应 **预留接口缓冲期**。**过早冻结** 会 **阻碍硬件修正**；**过晚冻结** 会 **拖垮 Framework 集成**。用 **里程碑** 明确 **HAL v1 冻结日**。

---

## 二十六、技术债可视化

维护 **「Treble 技术债看板」**：列出 **仍在 Passthrough 的模块、未写 VTS 的模块、manifest 手工改动的模块**。每季度 **消减一项** 比 **口头承诺** 更有效。

---

## 二十七、跨团队沟通话术

对 **非 Android 背景** 干系人，可用 **「系统镜像可换、厂商镜像可换、中间合同不能破」** 解释 Treble；避免 **堆砌缩写**。

---

## 二十八、与安全的双向关系

Treble **拆分攻击面**：** compromised system** 更难直接 **改 vendor 驱动**；但 **错误 manifest** 也可能 **让设备进入弱安全组合**。**安全团队** 应参与 **矩阵评审**。

---

## 二十九、本书面材料收束

读完 **HAL 架构** 篇，你应能 **在白板上画出 system/vendor 边界并写出五个相关缩写的中文含义**；若不能，请 **再读一遍** 并 **对照真机 manifest**。

---

## 三十、与车载与物联网变体

**车机** 常增加 **多屏、音频区、安全域**；**物联网** 可能裁剪 **部分 HAL**。**Treble 原则不变**：**接口与实现分离、声明与矩阵匹配**。变体越多，越要 **自动化检查 manifest**。

---

## 三十一、与供应链安全

**恶意或漏洞驱动** 可能通过 **vendor 镜像** 进入；**安全启动链** 与 **漏洞响应流程** 需覆盖 **HAL 更新路径**。**SBOM** 思想同样适用于 **厂商二进制**。

---

## 三十二、与开源协同

向 **AOSP 贡献 HAL 接口** 需 **遵循 Google 评审流程**；内部 **私有扩展** 应 **命名空间隔离**，避免 **与未来官方接口冲突**。

---

## 三十三、与测试左移

在 **设计阶段** 就写 **VTS 用例草稿**；**实现阶段** 同步 **自动化**。**左移** 比 **发布前突击** 成本低一个数量级。

---

## 三十四、全篇收束语

**Treble 是一组工程习惯，而不是一张架构图。** 当你开始 **下意识问「这改动跨分区吗」**，本篇使命已完成大半。
