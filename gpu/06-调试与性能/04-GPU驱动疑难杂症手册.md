# GPU 驱动疑难杂症手册（实战调试）

本文面向 Linux DRM/KMS、Mesa 用户态栈与嵌入式 GPU（含 Adreno/Mali）的 hang、渲染错误、性能与功耗问题。

---

## 一、调试工具与用法

### 1. kmscube

- **用途**：验证 **KMS 模式设置、扫描输出、基础 GL ES** 是否正常。
- **命令**：`kmscube` 或指定 connector：`kmscube -c <index>`。
- **解读**：能跑通说明 **display pipeline** 与基础 **GEM buffer** 大体正常；花屏优先查 **modifier/format/plane**。

### 2. glmark2

- **用途**：综合 **OpenGL ES** 场景压测，易复现 **thermal/频率** 相关掉帧。
- **技巧**：长时间跑加 **监控 GPU 频率与温度**；对比 **全屏与离屏**（`--off-screen`）分离 **合成器** 影响。

### 3. vulkaninfo

- **用途**：枚举 **Vulkan 设备、扩展、队列、内存类型**。
- **排障**：`vkCreateInstance` 失败时查 **layers、ICD 路径**（`/usr/share/vulkan/icd.d`）；**missing extension** 多为 **Mesa/驱动版本** 不匹配。

### 4. /sys/kernel/debug/dri/

- **常见节点**：`**/gem_names**`、`**/state**`（视驱动）；**msm 系** 常有 **gpu snapshot** 相关（平台差异大）。
- **注意**：需 **root** 且 **debugfs 挂载**；生产环境谨慎开启避免 **信息泄露**。

### 5. GPU Profiler

- **类型**：厂商工具（**Snapdragon Profiler**、**Streamline**、**RenderDoc** 等）。
- **用途**：**draw call、带宽、shader 耗时、同步点**；定位 **vsync/blocking fence**。
- **实践**：先 **API trace** 再 **GPU counter**，避免一上来只看帧率。

---

## 二、关键日志与关注点

| 类别 | 典型关键字 | 说明 |
|------|------------|------|
| **GPU hang / recovery** | `gpu fault`、`watchdog`、`recover`、`ring timeout` | 提交环卡死、IB 错误、非法访问 |
| **Shader compile** | `compile`、`NIR/SPIR-V`、`disk cache` | 首次卡顿、cache 目录权限 |
| **Fence timeout** | `fence`、`syncobj`、`timeout` | 用户态等 GPU 过久，常伴 hang |
| **OOM** | `OOM`、`shrinker`、`GEM`、`dmabuf` | 显存/系统内存压力、泄漏 |

**dmesg** 与 **Android logcat**（`AdrenoGLES`、`Mesa`）应同时打开。

---

## 三、疑难杂症（现象 → 日志 → 排查 → 解决）

### 1. GPU hang

- **现象**：画面冻结、系统短暂卡死、自动恢复或整机重启。
- **日志**：`*ERROR* GPU crash`、`*ERROR* ring * hung`、`soft_recovery`。
- **排查**：是否特定 **应用/游戏**；**超频/欠压**；**thermal**；**IB/VA** 是否越界；**debugfs fault** 寄存器。
- **解决**：降频降压回滚；更新 **firmware/内核驱动**；应用侧 **避免未同步提交**；厂商 **CP FW** 补丁。

### 2. 渲染错误（花屏、黑屏、闪屏）

- **现象**：纹理错乱、全黑、间歇闪烁。
- **日志**：`GL_OUT_OF_MEMORY`、Vulkan **device lost**；内核 **page fault**。
- **排查**：**modifier** 与 **display** 是否匹配；**multi-plane YUV**；**secure buffer** 路径；**屏分辨率切换**。
- **解决**：统一 **DRM format modifier**；关 **部分 offload** 试验；检查 **tiling** 与 **scanout** 约束。

### 3. 性能低

- **现象**：帧率低、卡顿、benchmark 分数异常。
- **日志**：profiler 显示 **GPU 空闲但 CPU 忙** 或相反；**带宽瓶颈**。
- **排查**：**CPU governor**、**big.LITTLE 调度**；**GPU 频率曲线**；**sync 等待**；**overdraw**。
- **解决**：调 **DCVS/GPU 调速**；减少 **fence 链**；合并 **draw**；开启 **UBWC/AFBC**（若硬件支持且全链路一致）。

### 4. 功耗高 / 发热

- **现象**：待机 GPU 占用高、续航差、温升快。
- **日志**：`debugfs` **频率驻留**；**rpm 状态** 是否 **runtime suspend**。
- **排查**：**应用后台渲染**；**屏幕常亮合成**；**vsync off** 疯狂重绘。
- **解决**：修正 **应用唤醒**；启用 **显示省电**；驱动 **idle timeout**；检查 **clocks-off** 路径。

### 5. EGL 初始化失败

- **现象**：应用启动报 **EGL_BAD_ALLOC**、**cannot find EGL config**。
- **日志**：`EGL`、`mesa`、`failed to load dri driver`。
- **排查**：**libEGL 与 dri 驱动** 架构一致（32/64）；**permissions**；**MESA_LOADER_DRIVER_OVERRIDE** 误设。
- **解决**：对齐 **Mesa/驱动包**；恢复默认 **ICD**；嵌入式核对 **glibc** 与 **预编译 blob** 版本。

---

## 四、Adreno / Mali 特有调试

### Adreno（msm/msm_drm + freedreno）

- **关注点**：**a6xx/a7xx** 系 **GPMU**、**ifpc**、**hwfence**；**UBWC** 布局与 **ION/_dma-buf** 对齐。
- **日志前缀**：常出现 **adreno、KGSL（Android）** 与 **msm_drm** 交叉；hang 时抓 **snapshot**（若平台提供脚本）。
- **建议**：Android 上 ** kgsl prop** 与 **游戏模式** 会改 **调度**；对比 **关闭游戏加速** 基线。

### Mali（panfrost / arm 专有）

- **关注点**：**JMJD** vs **Bifrost/Valhall** 架构差异；**tiler** 负载与 **vertex bound**。
- **日志**：`panfrost`、`CSF` 固件超时；**mali_kbase** 的 **JS_SOFT_STOP**。
- **建议**：核对 **mali 固件** 与内核 **kbase** 版本配对；**wayland vs X** 下 **modifiers** 差异。

---

## 五、排障流程小结

1. **显示还是计算**：kmscube / 屏上内容是否正常。
2. **用户态还是内核**：Vulkan/OpenGL 层错误 vs dmesg **GPU fault**。
3. **同步**：fence 超时与 hang 的时间线对齐。
4. **资源**：OOM、GEM 占用、dmabuf 泄漏。
5. **平台工具**：厂商 profiler 抓 **一帧完整管线**。

---

## 六、kmscube / glmark2 结果与下一步

若 **kmscube 正常** 而 **桌面合成花屏**，问题多半在 **compositor（Wayland/X）** 与 **overlay plane**，而非 **3D 核心**。若 **kmscube 即崩溃**，优先 **`dmesg` 中 DRM/GPU fault**。**glmark2** 分项分数异常时：某几项特低可能指向 **fill-rate** 或 **bandwidth**；**全项均匀低** 多为 **频率封顶** 或 **thermal**。建议在相同 **电源模式** 下对比 **插电与电池**，排除 **功耗策略** 误导。

---

## 七、shader 编译与磁盘缓存

**现象**：应用首次进入关卡 **长时间卡顿**，第二次流畅。**日志** 用户态出现 **shader compile**、**disk cache** 相关提示；或 **MESA_SHADER_CACHE_DIR** 不可写。**排查**：**文件系统只读**、**SELinux**、**沙箱目录**。**解决**：指定 **可写缓存路径**；预置 **离线缓存**（若合规）；升级 **Mesa** 修复 **编译器回归**。Android 上注意 **应用私有目录** 与 **多用户** 隔离导致的 **缓存未命中**。

---

## 八、fence timeout 与 hang 的时间线分析

将 **用户态 fence 超时日志时间** 与 **内核 GPU reset 时间** 对齐：若 **fence 在先、reset 在后**，多为 **GPU 真 hang**；若 **仅有 fence 无 reset**，可能是 **调度饿死** 或 **display 阻塞**。抓取 **同一帧** 的 **GPU 频率、温度、CPU 频率** 曲线，判断是否 **thermal throttle 触发连锁**。**dmabuf 跨进程** 时，确认 **producer 与 consumer** 的 **format/modifier** 一致，否则可能在 **显示侧** 才暴露为 **黑屏**。

---

## 九、Adreno 深度：UBWC 与显示通路

**现象**：**摄像头预览正常，OpenGL 纹理花屏**。**日志** 或无明显 GPU fault。**排查**：**YUV→RGB** 路径、**UBWC stride**、**ION heap** 选择是否与 **Gralloc** 一致。**解决**：统一 **HAL 与内核驱动** 版本；检查 **secure/non-secure** buffer 混用；在 **debug 构建** 打开 **驱动校验**。

**Android KGSL** 侧可关注 **`/sys/class/kgsl/kgsl/proc/*/mem`**（路径随版本变化）观察 **进程占用**；**`echo hang` 类 debug**（若平台开放）需谨慎，仅在 **试验机** 使用。

---

## 十、Mali 深度：tiler 瓶颈与固件

**现象**：**顶点多、场景复杂** 时帧率崩，**简单全屏后处理** 反而还行。**日志** profiler 显示 **tiler 满载**。**排查**：**几何裁剪**、**LOD**、**实例化**。**解决**：减 **draw call**；使用 **可见性剔除**；核对 **mali 固件** 是否与 **内核 kbase** 匹配，避免 **CSF 调度 bug**。

---

## 十一、GPU profiler 使用要点（通用）

先固定 **分辨率、垂直同步、性能模式**，再采 **10 秒以上** 样本。**CPU timeline** 与 **GPU timeline** 对照，找 **bubble**（GPU 等 CPU 或相反）。**带宽计数器** 异常高时，检查 **纹理尺寸、MSAA、过度 render-to-texture**。记录 **驱动版本、内核版本、Mesa 版本、合成器类型** 便于回归。

---

## 十二、显示管线与合成器交叉验证

**Wayland** 下 **dmabuf 与 modifiers** 由 **compositor、客户端、驱动** 三角协商；若 **kmscube 正常而桌面花屏**，优先怀疑 **compositor 的 direct scan-out 失败回退路径**。**X11** 下 **DRI3/Present** 与 **tear-free** 选项会改变 **vblank 同步** 行为。多屏 **热插拔** 后 **CRTC/plane 资源** 重新分配，易触发 **驱动 corner case**，应在复现脚本中固定 **插拔顺序与间隔**。

**HDR、宽色域** 路径上 **tone mapping** 与 **GPU 合成** 交织，性能问题可能被误认为 **3D 能力不足**；需用 **profiler** 区分 **compositing pass** 与 **应用 pass**。

---

## 十三、性能与功耗的「双目标」调优

移动端常需在 **帧率与续航** 间折中。**现象**：标准测试帧率合格，但 **用户抱怨发热**。**日志** thermal **频繁贴边**。**排查** **分辨率动态提升策略、后台 GPU 占用、WebView 动画**。**解决** **分场景 QoS**：游戏模式放开，阅读模式限帧；检查 **不必要的持续 shader**。

---

## 十四、开源驱动与专有驱动切换注意

同一硬件在 **freedreno/panfrost** 与 **厂商闭源用户态** 间切换时，**DRI 设备节点、权限、Vulkan ICD** 可能不一致。**现象**：升级系统后 **Vulkan 应用全挂**。**日志** `Cannot open /dev/dri/*`。**排查** **udev 规则、组权限、SELinux**。**解决** 对齐 **镜像打包脚本**；文档化 **受支持组合**。

---

## 十五、现场记录模板（建议字段）

**样机编号、屏幕分辨率、刷新率、GPU 频率表版本、温控策略名、是否充电、是否壳温限制、应用包名与版本、复现步骤分钟级、logcat 与 dmesg 路径、是否抓取 GPU trace**。信息越完整，**跨地域协作** 越快。

---

## 十六、`/sys/kernel/debug/dri/` 与权限

部分平台 **debugfs** 默认 **0700**，需 **root** 或 **调整挂载参数** 才能读 **gem_names**。生产镜像常 **裁剪 debugfs**，此时应依赖 **厂商 snapshot 工具** 或 **内核模块参数** 打开 **受限统计**。读取 **state** 转储可能 **很大**，注意 **磁盘空间** 与 **敏感信息**（窗口标题若被捕获）。

---

## 十七、OOM 与 dmabuf 泄漏排查

**现象**：长时间运行后 **应用启动失败** 或 **EGL_BAD_ALLOC**。**日志** `shrinker`、`lowmemorykiller`、内核 **GEM** 统计异常。**排查** **`lsof`/`/proc/*/fd`** 中 **dmabuf**；**Gralloc 泄漏**；**未释放的 EGLSurface**。**解决** 修应用 **生命周期**；更新 **Mesa/驱动**；临时 **降低缓存上限** 验证。

---

## 十八、glmark2 与 vulkaninfo 联合基线

新板卡 **第一天** 应保存 **`vulkaninfo --html` 或文本** 与 **glmark2 分数**，作为 **回归基线**。后续任一 **内核或固件升级** 后重跑，**跌幅超阈值** 即触发 **GPU 侧 bisect**。注意 **屏分辨率与全屏** 对分数影响极大，**务必固定条件**。

---

## 十九、Adreno 与 Mali 共性：thermal 与限频

两架构在 **壳温策略** 下都会出现 **「benchmark 前五分钟高、随后断崖」**。**现象**：用户抱怨 **游戏越玩越卡**。**日志** thermal **连续降频**。**排查** **导热材料、中框接触、风扇策略**。**解决** **硬件散热** 为主，软件 **QoS** 为辅；避免 **单纯提高温度门限** 掩盖 **安全风险**。

---

## 二十、GPU profiler 与内核事件对齐

将 **profiler 时间轴** 与 **`trace-cmd` 抓取的 drm/sched 事件** 叠加，可区分 **用户态提交慢** 与 **内核调度慢**。**fence 信号** 晚于 **vblank** 时，优先查 **display commit** 路径；**fence 早于 GPU 完成** 则查 **信号错误** 或 **驱动 bug**。

---

## 二十一、shader 与 pipeline cache 合规

某些行业 **禁止磁盘缓存** 或 **要求指定目录**；需在 **镜像构建** 中 **预设环境变量** 并 **验证沙箱**。**首次启动卡顿** 若不可接受，可采用 **预编译缓存镜像**（需 **许可证合规**）。

---

## 二十二、EGL 与 Vulkan 双栈应用

同一进程 **混用 EGL 与 Vulkan** 时，**共享上下文** 与 **同步** 极易出错。**现象**：**偶发花屏**。**日志** **无明确 GPU fault**。**排查** **显式 sync 与 queue family**。**解决** **统一渲染 API** 或 **严格遵循厂商指南**。

---

## 二十三、kmscube 失败时的分支判断

若 **kmscube 报无法找到 connector**，先 **`modetest -c`**（若可用）列举 **CRTC/connector**；若 **DRM 设备不存在**，回到 **内核 modesetting 与设备树 display 路由**。若 **仅特定分辨率失败**，查 **模式时钟是否超面板 spec**。

---

## 二十四、glmark2 与合成器同步

**Wayland** 下 **帧节奏** 受 **compositor** 强烈影响；对比 **Weston、mutter、自家合成器** 时务必 **注明版本**。**X11** 下 **tear-free** 开关会导致 **分数不可比**。

---

## 二十五、vulkaninfo 与驱动能力矩阵

维护一张 **应用所需扩展与设备实际支持** 的对照表，可快速拒绝 **「驱动 bug」误报**。例如 **光线追踪、mesh shader、可变速率着色** 在嵌入式上常 **整体缺失**，应用若 **未做 feature 探测** 会在 **运行时崩溃**。将 **`vulkaninfo` 输出** 纳入 **版本基线库**，每次镜像升级 **diff** 一次，可提前发现 **意外裁剪**。游戏与 **计算混合** 负载下，注意 **同一队列族** 上 **图形与计算并发** 是否触发 **驱动调度缺陷**，此类问题 **profiler 上表现为不规则气泡**。

---

## 二十六、文档版本与复现包打包

闭环时建议输出 **最小复现 APK 或二进制**、**一键抓取 logcat+dmesg+gpuinfo 脚本**、**已知正常的对比机型号**，减少 **沟通轮次**。敏感项目可对 **GPU trace** **脱敏** 后外发。**长期维护** 的机型应每季度 **重跑基线** 并 **归档温度与壳厚变更记录**。

---

*文档版本：实战汇编，可与《GPU调试工具》《性能分析与优化》连读。*
