# CamX 与 Chi-CDK 详解

## 一、CamX 框架核心概念

**CamX** 将相机处理抽象为图结构。**Node** 是基本处理单元，每个 Node 对应一类硬件 IP 或软件算法（例如 Chi 自定义 Node），具有明确的输入/输出端口与缓冲区需求。**Pipeline** 由多个 Node 及它们之间的 **Link** 组成，描述一帧数据从采集到输出的完整路径。**Session** 表示一次逻辑上的「相机使用会话」，可绑定一个或多个 Pipeline（例如预览与拍照并行、或多摄同时开流）。

Node 间通过 **BufferProperties** 与 **Format** 约定对齐；CamX 在 **ProcessRequest** 路径上为每个 Request 分配 fence、提交 KMD，并在完成回调中向上层 HAL 回报 **Metadata** 与 **Buffer**。**ChiNodeWrapper** 等机制允许将 Chi 侧实现挂接到 CamX 图中，实现算法与框架的边界清晰化。

## 二、Chi-CDK 可定制化层

**Chi-CDK** 面向 OEM/ODM：在不动 CamX 核心的前提下，通过 **Usecase** 描述业务场景（如「后置主摄 4K 录像」「前后双摄同时预览」），通过 **Feature** 描述场景内可选能力（HDR、夜景、美颜等）。厂商可注册 **自定义 Node**，在 Pipeline 指定位置插入处理；也可通过 **Override** 替换默认 Node 行为或修改拓扑边。

**Override** 常见形式包括：覆盖默认 Pipeline 描述、替换某个标准 Node 为 Chi 实现、或在 XML 中增加/删除 Link。需注意与 CamX 版本、平台能力矩阵一致，否则会在 **ChiTargetBuffer** 或格式协商阶段失败。

## 三、XML 配置与拓扑

高通相机大量使用 **XML** 描述 **Topology**、**Node** 属性、**Link** 的源宿端口、**Buffer** 维度与 **Format**（如 UBWC、NV12、Raw10）。构建时由工具链生成二进制拓扑，运行时由 CamX/Chi 加载。修改 XML 后通常需整包编译相机相关镜像，并确认与 **usecase XML**、**chi override** 的合并规则。

**Pipeline 定义** 需明确：入口 Sensor Node 与 CSID/IFE 的衔接、中间是否经过 BPS/IPE、出口 HAL Stream 与 Gralloc 的格式匹配。多输出 Stream 时，同一 Pipeline 可能分叉到不同 Sink Node，或通过 **Chi** 分流复制 Buffer。

## 四、多 Camera 支持：Dual、Triple、Multi-SAT

**Dual/Triple Camera** 指两台或三台物理 Sensor 同时或切换参与同一 Usecase：例如广角+长焦融合变焦、主摄+景深辅助。CamX 通过多 **Pipeline** 或多 **SensorNode** 分支描述；Chi 负责 **SAT**（Smooth Auto Transition）等策略，在变焦倍率跨越阈值时切换主摄源或做两路融合。

**Multi-SAT** 扩展为多摄协同与无缝切换，对 **同步**（cam_sync）、**曝光对齐** 与 **Topology 切换延迟** 要求高。配置侧需在 XML 中声明各 Camera 的角色、共享的 **Sync Mode**，并在 Metadata 中正确上报 **Physical Camera** 信息以满足 Android 多摄 API。

## 五、实践建议

开发时建议：先理清平台默认 Topology，再用 Chi Override 最小增量修改；自定义 Node 保持端口与格式与上下游一致；多摄场景优先验证单摄 Pipeline 再叠加融合。版本升级时重点 diff XML 与 CamX Node 列表，避免遗漏新增的平台强制 Node。

## 六、Node 端口、格式协商与常见失败点

每个 **Node** 在拓扑中声明 **输入/输出端口**、**BufferRequirement** 与支持的 **Format** 列表。上下游 **Link** 建立时，CamX 会做 **格式降阶与分辨率对齐**；若 Chi Override 引入的自定义 Node 只支持 **NV12** 而上游仅输出 **PD10/UBWC**，协商会在 **PipelineCreate** 阶段失败。典型报错包含 **BufferNegotiationFailed**、**UnsupportedPixelFormat** 等关键字。解决办法包括：在自定义 Node 内增加 **格式转换**、调整 Link 顺序让 **IPE 先完成解压**、或在 XML 中插入官方 **FormatConvert Node**（若平台提供）。**Batch mode、HAL3 partial queue** 下，还需确认 **maxImages** 与 **pipeline depth** 匹配，否则会出现 **Request 卡住** 或 **buffer 永不归还**。

## 七、ChiContext、Extension Module 与生命周期

Chi 驱动代码通常以 **Extension Module** 注册到 CamX，在 **ChiEntry** 中创建 **ChiContext**，绑定 **VendorTag、UsecaseSelector、Feature2** 等组件。**Open/Close Session** 时要严格配对 **资源申请与释放**：自定义 Node 若缓存 **native buffer** 或 **GPU 纹理** 未在 **Destroy** 路径释放，会造成 **泄漏** 与 **二次打开相机失败**。多进程场景（如应用崩溃后快速重启）下，建议启用 **watchdog** 与 **CamX 自带 dump**，对比 **Session 句柄** 是否残留。

## 八、XML 合并规则、厂商目录与构建系统

实际工程中，**Topology XML** 往往分散在 **qcom/proprietary** 与 **OEM 覆盖目录**，构建时由 **Python/Perl** 脚本合并。修改了 **usecase** 或 **topology** 后，若未 **clean** 相机相关目标，可能出现「源码已改、手机仍跑旧二进制」的假象。应在 CI 中固定 **manifest 版本** 与 **相机子模块 tag**，并在变更说明里标注 **是否需全量编译 vendor**。对 **Chi Override** 文件，注意 **优先级** 与 **通配符** 规则：错误的通配可能让调试用的临时 Topology 误入量产包。

## 九、Dual/Triple 与 SAT 的工程清单

多摄工程除 XML 外，还要核对：**（1）** 各 Physical Sensor 的 **OTP、LSC、AWB 校准** 是否独立加载；**（2）** **Master-Slave 同步** 与 **帧起始对齐**；**（3）** **ZoomRatio Metadata** 是否在切换点连续；**（4）** **Thermal** 限频时 SAT 策略是否降级。建议在 Chi 层实现 **可配置的切换迟滞**，避免在 **照度边界** 上来回抖动。测试应用侧可编写 **自动化滑动变焦脚本**，长时间采集 **帧间隔与黑帧计数**。

## 十、调试手段与日志解读

**CamXVerboseLog、ChiNodeLog** 可按模块过滤；**systrace** 可观察 **ProcessRequest** 与 **DRQ（Deferred Request Queue）** 行为。遇到 **偶现** 问题，应打开 **fence trace** 与 **KMD log buffer**。保留 **问题复现时的 Topology 名称** 与 **cameraId**，可快速在 XML 中定位图结构。团队内部可维护 **「Topology 地图」** 文档：列出每个 Usecase 对应的 **Pipeline 名称、关键 Node、输出 Stream**，新人 onboarding 成本会显著下降。

## 十一、HAL3 Metadata、Vendor Tag 与 CTS 注意点

**ANDROID_* 标准标签** 必须在 **Result** 中按帧或按 **partial** 合规上报；**Vendor Tag** 则应注册在 **vendor tag section** 并避免与标准 ID 冲突。**PhysicalCameraSettings、ZoomRatio、LensFacing** 等与多摄相关的键在 **CTS** 中有严格断言，Chi Override 若绕过了默认 **ResultCollector**，易出现 **cts 失败** 而主观体验正常的情况。建议在流水线中保留 **「标准路径优先」**：自定义逻辑只补充 Vendor 信息，不截断必填标签。**Request 与 Result 的 frameNumber** 对齐问题会导致 **应用层卡顿**，调试时可在 Chi 层打开 **trace tag** 对比 **shutter、sensorTimestamp**。

## 十二、性能：DRQ、批处理与内存池

高负载场景要关注 **DRQ 深度**、**EarlyPCR（若启用）** 与 **Buffer 池大小**。过多 **in-flight Request** 会放大 **内存占用与延迟**；过少则 **吞吐下降**。可在 **PerfLock** 与 **CPU 亲和** 之外，结合 **CamX 配置** 调整 **pipelineQueueDepth**。自定义 Node 若做 **CPU 算法**，应避免在 **ProcessRequest 关键路径** 长时间持锁，改为 **异步线程 + fence** 合并，否则 **jank** 会体现在 **CameraServer** 线程调度上。

## 十三、跨项目迁移与 diff 习惯

平台升级时建议固定 **「Topology diff 模板」**：列出 **新增 Node、废弃 Link、默认 format 变更、max stream 数**。OEM 在多个 **SKU** 间复用 Chi 时，用 **条件编译或运行时 JSON** 区分 **镜头组合**，避免为每个项目复制整棵 XML 树。**Git blame** 应能关联到 **JIRA 单号**，方便回溯「为何增加该 Override」。**预研分支**上实验性 Node 不可直接 merge 到量产分支，需 **feature flag** 与 **默认关闭**。

## 十四、小结

CamX 以 Node/Pipeline/Session/Link 组织硬件与软件处理；Chi-CDK 通过 Usecase、Feature、Override 与自定义 Node 在不破坏核心的前提下实现差异化。XML 是二者与构建系统的契约，多摄与 SAT 则在同步与元数据层面提出更高要求。掌握格式协商、生命周期、合并构建、Metadata 合规、性能参数与跨项目 diff 习惯，可显著减少集成阶段的不明崩溃与 CTS 回归成本，并把差异化能力建立在可维护、可审计的工程基线之上。
