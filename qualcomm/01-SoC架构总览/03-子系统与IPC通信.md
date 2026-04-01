# 子系统与 IPC 通信

## 1. 多处理器子系统概述

Snapdragon 除运行 Linux 的 **APPS** 外，还有 **ADSP、CDSP、SLPI、MPSS** 等独立计算环境。它们运行 **RTOS（如 QuRT）** 或专用固件，具备 **独立中断、调度与局部存储**，通过 **共享内存、doorbell、DMA** 与 AP 协作。Linux 侧用 **remoteproc** 做 **生命周期管理**，用 **Rpmsg、GLINK、QRTR/QMI** 传 **控制面消息**，用 **ION/DMA-BUF、FastRPC** 传 **大数据面缓冲区**。

设计动机：**功耗**（传感器在 SLPI 常驻）、**实时性**（音频在 ADSP）、**吞吐**（Modem 在 MPSS）、**卸载计算**（CDSP 与 Hexagon）。BSP 问题常表现为 **单个子系统崩溃触发 SSR** 或 **QMI 超时导致 RIL 断连**，需分层排查。

---

## 2. Remoteproc 框架

**remoteproc** 抽象远程核心为 `struct rproc` / `struct rproc_device`（随内核版本命名），完成 **elf/mbn 解析、内存分配、启动地址跳转**。 sysfs 接口示例：

```bash
ls /sys/class/remoteproc/
cat /sys/class/remoteproc/remoteproc*/name
cat /sys/class/remoteproc/remoteproc*/state
```

状态机含 **`offline`、`running`、`crashed`** 等。固件路径由 **DTS 的 `firmware-name`** 或 **平台代码** 指定，常见目录：

```
/vendor/firmware/
/vendor/firmware_mnt/image/
```

调试日志：

```bash
dmesg | grep -iE 'remoteproc|pil|adsp|cdsp|modem'
```

**版本不匹配** 时常见 **magic 校验失败**；**内存不足** 时 **alloc segment fail**。产线需保证 **同一 BSP 包内 firmware 集合一致**。

---

## 3. Rpmsg 与 Virtio

**Rpmsg** 在 **virtqueue** 上实现多 **endpoint**，每个 endpoint 对应内核或用户态的一个 **逻辑通道**。驱动通过 `rpmsg_send` 发送小帧数据，接收在 **callback** 中完成。设备树常出现 `qcom,glink-channels` 等与 **GLINK** 绑定关系。

简化的内核侧概念代码：

```c
static int my_rpmsg_cb(struct rpmsg_device *rpdev, void *data, int len,
                       void *priv, u32 src)
{
    /* 解析 data，必要时 wake_up 读进程 */
    return 0;
}
```

**大包体** 不宜直接 Rpmsg，应 **协商物理地址** 或通过 **DMA buf fd** 传递。

---

## 4. QMI 与 QRTR

**QMI** 使用 **TLV** 编码定义服务与方法（如网络注册、语音通话控制）。用户空间 **libqmi**、**RIL**、**Loc HAL** 最终打包为 QMI 事务。内核 **QRTR** 子系统通过 **netlink** 或 **socket** 将消息送到 **Modem 侧**。

排查 **数据不通**：

```bash
getprop | grep -i ril
logcat -b radio -d | tail -n 200
```

需确认 **IPC Router 已起、Modem 已 out of reset、QMI 服务已注册**。深度分析常用 **QXDM** 抓 **Diag** 口日志。

---

## 5. IPC Router 与 SMD 演进

**IPC Router** 维护 **命名空间与端口**，使不同宿主之间 **寻址与转发** 消息。与历史 **SMD（Shared Memory Driver）** 并存演进；具体配置见内核 `CONFIG_IPC_ROUTER`、`CONFIG_QCOM_IPC_ROUTER_XXX`。

驱动工程师遇到 **errno=EPIPE** 类错误时，需区分 **对端子系统重启** 与 **客户端未打开端口**。

---

## 6. SMEM 与 SMP2P

**SMEM** 是跨核 **共享内存分配器**，表项记录各 **processor ID** 的 **heap 与固定槽位**。用于 **小结构、环形缓冲区元数据、SMSM 状态位**。错误写入可导致 **对端解析异常**，升级 BSP 时核对 **SMEM 布局变更说明**。

**SMP2P** 基于 SMEM 实现 **位图通知**，类似 **doorbell**：一端写位，另一端 **中断或轮询** 感知。常用于 **电源状态同步、轻量事件**。

---

## 7. GLINK 与 SSR

**GLINK** 对下封装 **UART、BAM、共享内存 FIFO** 等链路，对上提供 **通道抽象**。配置项如 `CONFIG_RPMSG_QCOM_GLINK`。**SSR（SubSystem Restart）** 在子系统崩溃时 **复位固件、重建通道**，日志含 `glink`、`ssr` 关键字。

测试 SSR 稳定性可 **注入崩溃**（仅工程机、需厂商接口），观察 **是否整机重启、RIL 是否自恢复**。

---

## 8. PIL 与安全校验

**PIL（Peripheral Image Loader）** 在加载前执行 **签名/hash 校验**（安全启动开启时），并将段装载到 **指定物理区域**。失败打印 **auth fail、reloc error**。与 **TZ** 交互的 **mba、modem** 镜像路径需严格匹配 **芯片安全策略**。

---

## 9. 子系统与典型固件（归纳）

| 子系统 | 典型职责 | 固件形态（示例） |
|--------|----------|------------------|
| ADSP | 音频、语音、A2DP offload | `adsp*.elf` / mbn |
| CDSP | CV、部分相机后处理 | `cdsp*` |
| SLPI | 传感器聚合、低功耗算法 | `slpi*` |
| MPSS | 蜂窝协议、射频控制 | `modem*`, `mba*` |

**init.rc** 中 `wait_for_prop`、`class late_start` 决定 **与 Zygote 的先后**；顺序错误会导致 **开机无网、无声音**。

---

## 10. 实践命令与日志组合

```bash
# 远程核心状态
adb shell cat /sys/kernel/debug/remoteproc/remoteproc*/state 2>/dev/null

# QRTR（视版本）
adb shell ps -A | grep -i qrtr

# 一次性抓取 IPC 相关内核行
adb shell dmesg -T | grep -iE 'rpmsg|glink|qmi|smem|smp2p'
```

## 11. FastRPC、Diag 与调试补充

**FastRPC** 允许 **HLOS 用户态/内核** 将 **计算任务卸载到 CDSP/ADSP**，通过 **共享内存与句柄** 传递 **输入输出缓冲区**。相机、机器学习 Demo 常间接依赖 **adsprpc / cdsprpc** 守护进程与 **/dev/*dsp* 节点**。若 **守护进程未起** 或 **SELinux 拒绝**，表现为 **算法初始化失败**，需结合 **`logcat` 与 `dmesg`** 查 **avc denied**。

**Diag** 口（USB 复用或独立）承载 **QXDM** 抓包，用于 **Modem、RF、子系统日志**。工程模式开启 Diag 需注意 **安全与隐私合规**。抓取 **QMI 原始日志** 时，常与 **IPC Router 端口状态**、**SSR 计数** 交叉验证。

**端到端建议**：选定 **`svc data enable` 或相机 `open`** 等业务触发点，从 **framework → JNI/HAL → ioctl → kernel QMI/GLINK → 固件日志** 分层对齐时间戳，可快速判断 **瓶颈在 AP 还是远端核**。

---

## 12. 电源与 SSR 协同、开机顺序提示

**子系统下电** 常经 **rpmh、PMIC、局部 reset** 组合完成；**SSR** 触发时 **GLINK 通道 tear down** 再 **reload 固件**，期间 **RIL、音频、传感器** 可能短暂不可用。`init` 脚本中 **`class late_start`** 内的服务若 **强依赖 Modem ready**，应 **`wait_for_prop` 合适的系统属性**，避免 **竞态**。

**开机时间轴**（概念）：**PBL/XBL** → **Kernel remoteproc 注册** → **init 触发 firmware 挂载** → **PIL/remoteproc start** → **qrtr-ns 与 RIL 代理启动** → **Java 层注册 QMI 服务**。任一步滞后都会在 **`logcat`** 中表现为 **超时重试**。

---

## 13. 内核 Kconfig 与调试选项（参考）

下列选项名 **随内核版本变化**，仅作检索线索：`CONFIG_QCOM_RPMH`、`CONFIG_RPMSG_QCOM_GLINK`、`CONFIG_QCOM_QRTR`、`CONFIG_QCOM_SMEM`、`CONFIG_MSM_SMD`、`CONFIG_REMOTEPROC`、`CONFIG_QCOM_PIL`。开启 **部分 debug 选项** 会 **增大镜像体积**，**量产用户版本须关闭**。

问题可复现时，建议抓取 **`dmesg` 全量**、**`logcat -b radio`**，并记录 **固件版本号与复现步骤**。

---

## 14. 与其他 IPC 机制的对比（速记）

| 机制 | 典型负载 | 特点 |
|------|----------|------|
| Rpmsg | 小控制消息 | 基于 virtio，延迟较低 |
| QMI | Modem/数据服务 | 结构化 TLV，经 QRTR 路由 |
| SMEM | 元数据、小块共享 | 需严格版本对齐 |
| FastRPC | 计算卸载 | 大缓冲区与用户态句柄 |
| Binder | HLOS 进程间 | 不跨子系统，与 HAL 强相关 |

---

## 15. 虚拟化与多虚拟机（简要）

部分高端平台探索 **Type-1/Type-2 虚拟化** 或 **多 Guest**，**SMMU Stage 2、GIC ITS、内存分区** 与 **直通设备** 相关。**QHEE/HYP** 组件行为影响 **设备可见性与中断路由**；BSP 若涉及 **车载/工业**，需额外阅读 **高通虚拟化发布说明**，不可简单套用 **手机单机模型**。

**兼容性与升级**：**Modem NVM**、**DSP 固件**、**TZ 镜像** 之间存在 **隐式版本耦合**；**单独升级** 某一镜像可能导致 **QMI 服务注册失败** 或 **相机 open timeout**。升级包制作应 **整包回归**：**语音通话、数据上网、相机预览、视频硬解、蓝牙扫描** 作为 **最小冒烟集**。

**安全面**：IPC 通道上的 **伪造消息、越权 QMI** 属于 **攻击面**；**量产镜像** 应关闭 **工程 Diag 后门**、限制 **adb root**、配合 **SELinux** 收紧 **vendor 分区可执行文件** 权限。

**测试自动化**：可在 **实验室** 部署 **脚本周期性检查** `remoteproc` 状态、**`getprop sys.boot_completed`**、**简单 QMI ping（若工具可用）**，对 **子系统静默崩溃** 早报警。**内存泄漏** 类问题若发生在 **共享内存池**，需 **同时抓取 AP 与 DSP 侧统计**（工具依 BSP），单看 **Linux slab** 往往不够。

---

## 16. 附录：共享内存与版本协商

多核通信栈在 **大版本升级** 时经常出现 **结构体字段新增**。**旧固件配新内核** 或 **新固件配旧内核** 若 **未做能力协商**，表现为 **静默数据错位** 而非 **立即崩溃**。工程上应在 **握手阶段交换版本号与特性位图**，对 **不支持的字段** 走 **兼容路径**。**测试** 需覆盖 **灰度升级** 与 **跨跳升级** 两种路径。**隐私**：共享内存中可能短暂出现 **用户标识或短信片段**，**诊断抓取** 需 **脱敏流程** 与 **访问审批**。

---

## 17. 附录：典型故障叙事（对照）

**案例甲**：播放短视频 **偶发无声**，日志显示 **音频会话反复重建** 与 **远程核状态抖动**，根因 **休眠路径过早关电**，调整 **投票顺序** 后恢复。**案例乙**：数据 **间歇断流**，**子系统重启计数** 升，**固件与共享表版本不一致**，**整包对齐版本** 后恢复。**案例丙**：相机 **打开慢**，**计算核通道阻塞**，根因 **安全校验超时**，优化 **可信环境缓存** 后改善。

**文档化接口**：团队内部应维护 **服务标识与消息编号表**，避免 **口头约定字段含义**。**跨地域协作** 时，**时区与日志时间戳统一用协调世界时** 存储，展示层再 **本地化**，减少 **对齐误差**。

**压力测试**：对 **高并发 QMI 调用** 与 **大吞吐共享内存拷贝** 应设计 **长稳压测**，观察 **是否出现描述符泄漏与队列堆积**。**限流与退避** 策略需在 **异常场景** 验证，避免 **雪崩式重启**。**老化实验** 建议 **高温与低温箱交替**，暴露 **时序边际**。**偶现问题** 优先 **加长日志滚动缓冲区** 与 **内核环形缓冲区大小**，避免 **证据被覆盖**。

下一模块《启动流程》说明上述阶段在 **串口与内核环形缓冲日志** 上的对应现象。
