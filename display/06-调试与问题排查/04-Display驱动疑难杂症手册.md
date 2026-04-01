# Display 驱动实战调试与疑难杂症手册

本文面向 **DRM/KMS、DSI/DP/HDMI、合成器与嵌入式 DPU** 的一线调试，覆盖常用工具、关键日志与典型故障的「现象 → 日志特征 → 排查步骤 → 解决方案」闭环。建议在问题现场同时保留 **`dmesg`**、**`modetest`/`drm_info` 输出** 与 **一次 `debugfs state` 快照**，便于回溯。

---

## 一、常用调试工具详解

### 1. modetest（libdrm 示例，点屏与模式验证）

**作用**：枚举 **CRTC / Connector / Plane / Encoder**，设置 **mode**，指定 **framebuffer/scanout buffer**，验证 **atomic** 或非 atomic 路径是否能把画面推到物理层。

**基础用法**：

```bash
# 指定 DRM 设备（多 GPU/多 card 时必用）
modetest -D /dev/dri/card0 -c    # 列出 connectors 与 modes
modetest -D /dev/dri/card0 -p    # 列出 planes
modetest -D /dev/dri/card0 -a    # 打印当前 atomic 能力（若支持）
```

**指定驱动模块名（-M）**：部分环境用 **模块别名** 选设备，例如 MSM：

```bash
modetest -M msm -c
```

**点屏：`-s`（设置 connector 模式并显示测试图）**

语法要点：**`connector_id@crtc_id:WxH[@freq]`**，其中 **freq** 为刷新率（Hz），可省略则取 mode 默认刷新率。

```bash
# 示例：在 connector 31 上使用 CRTC 42，1920x1080@60
modetest -M msm -s 31@42:1920x1080-60

# 仅指定分辨率（驱动选默认 refresh）
modetest -s 31@42:1920x1080
```

**常见变体**：

- **阻塞占屏**：不加额外参数时常驻前台，适合确认「能否 commit 成功」。
- **指定 property**：新版本 modetest 支持通过 **`-w`** 写 property（见下）。

**Plane 与 CRTC 测试：`-P`**

- **`-P`**：用于 **plane** 相关测试（显示 plane 列表、绑定测试图案到指定 plane 等，具体子选项随 libdrm 版本略有差异）。典型流程：**`-p`** 看 **plane id** 与 **possible_crtcs**，再用 **`-P`** 配合 **`-s`** 验证 **overlay** 路径。
- 若 **primary plane** 正常而 **overlay** 黑屏，优先怀疑 **plane format**、**scaling**、**Z-order** 与驱动 **underrun** 保护。

**写 DRM Property：`-w`**

```bash
# 示例：对 connector/crtc/plane 写属性（object id 与属性名以 modetest -p 为准）
modetest -w 33:"Broadcast RGB":1
```

用于验证 **Colorspace、HDR、Broadcast RGB、panel orientation** 等 **userspace 可写** 属性；若 **EINVAL**，对照 **`modetest -p`** 里该 object 的 **properties** 列表。

**Scanout buffer / 测试图案**

modetest 会使用内部分配的 **dumb buffer** 或指定图案填充 framebuffer，用于确认 **CRTC → encoder → PHY** 链路。若 **modetest 能亮而 Weston 不亮**，问题多在 **合成器、EGL、fence**；若 **modetest 也不亮**，优先 **驱动、电源、Panel、模式表**。

**权限**：若 **`Permission denied`**，将用户加入 **`video`** 组或使用 **root**；容器内需挂载 **`/dev/dri`**。

---

### 2. drm_info

**drm_info** 以可读格式 dump **DRM 能力**（connectors、formats、modifiers、IN_FORMATS 等），适合 **归档测试环境** 与 **跨版本对比**。

```bash
drm_info > drm_info_card0.txt
```

重点对照：**plane 支持的 format/modifier**、**connector 的 modes 列表**、**writeback**（若有）。与 **`modetest -c`** 交叉验证可避免「userspace 以为支持 RGBA，驱动只标 YUV」类问题。

---

### 3. /sys/class/drm/ 目录结构（快速定位热插拔与状态）

典型条目：

- **`card0`**、**`card0-DSI-1`**、**`card0-HDMI-A-1`** 等：每个 **connector** 对应一个 **symlink** 节点。
- **`status`**：`connected` / `disconnected` / `unknown`。
- **`enabled`**：是否被 KMS 启用（视驱动实现）。
- **`modes`**：内核解析到的 **mode 列表**（一行一个）。
- **`edid`**：原始 EDID 二进制（外接屏必备）。
- **`dpms`**：遗留电源状态（部分平台仍可读）。

排查分辨率错误时：**`cat modes`** 与 **`edid | edid-decode`** 一起看；若 **modes 为空** 但 **status=connected**，多为 **EDID 读失败** 或 **DDC 线路** 问题。

---

### 4. /sys/kernel/debug/dri/（debugfs）

在 **`CONFIG_DEBUG_FS`** 与驱动支持的前提下：

```bash
ls /sys/kernel/debug/dri/0/
cat /sys/kernel/debug/dri/0/state
cat /sys/kernel/debug/dri/0/clients
```

**`state`**：一次性 dump **CRTC/Plane/Connector** 的 **atomic state**，是分析 **为什么 commit 失败** 的利器（与 dmesg 里 **EINVAL/EBUSY** 对照）。**`clients`** 可看占用 **DRM master** 的进程。

各厂商驱动常增加 **私有节点**（如 **SDE、MTK DISP**），见下文「平台特有调试」。

---

### 5. Weston / Wayland 测试

**目的**：验证 **EGL、GL、composer、dmabuf** 与 **KMS** 的衔接。

```bash
weston --backend=drm-backend.so --tty=1
# 或指定 seat、repaint-debug 等
```

若 **modetest 正常、Weston 花屏或崩溃**：查 **GBM、EGL 扩展、modifier**、**weston.ini 中 output 配置**。**`WAYLAND_DEBUG=1`** 可辅助；性能问题配合 **`weston-debug`**（版本依赖）。

---

### 6. fbtest / deqp-egl（图形栈冒烟）

- **fbtest**：在仍走 **fbdev** 或 **simplefb** 的环境做 **填充/条纹** 测试；若项目已 **纯 DRM**，优先 **modetest**。
- **deqp-egl**（Android CTS / 独立构建）：覆盖 **EGL、 GLES、部分合成相关** 行为；用于回归 **驱动与 GLES 栈** 兼容性。失败用例需对应 **GPU 驱动日志** 与 **dEQP 用例名** 精确定位。

---

## 二、关键日志解读

### 1. DRM 框架：atomic commit 成功/失败

- **成功路径**：通常无冗余日志；开启 **`drm.debug=0x1ff`**（按需 bitmask）可见 **atomic_check、commit_tail**。
- **失败特征**：**`failed to apply atomic commit`**、**`Atomic check failed`**、**`-EINVAL` / `-EBUSY`**。
- **常见原因**：**mode 不在白名单**、**plane scaling 非法**、**CRTC 与 connector 拓扑不匹配**、**fence 超时**、**带宽/时钟不足** 被 **atomic_check** 拒绝。

对照 **`debugfs .../state`** 与 **`modetest -s`** 最小复现。

### 2. DSI：链路训练与 LP→HS

关注关键字：**LP-11、LP-00、enter HS、clk lane、data lane、esc mode、BTA、peripheral timeout**。

- **Clock Lane** 未稳定：常见 **时序不符规范**、**PHY 配置错误**。
- **Error Recovery**：出现 **DSI protocol error、CRC** 类日志时，检查 **skew、drive strength、LP 转 HS 的 Tlpx/Ths-prep** 与 **panel 规格书**。

### 3. Panel 初始化：DSI 命令序列

驱动日志中常有 **`mipi_dsi_dcs_write`** 或厂商封装的 **`panel_init`** 序列。若 **屏不亮**：

- 是否 **reset 后延时不够** 就发 **exit_sleep / display on**；
- **LP 命令** 是否在 **video mode** 下被错误发送；
- **长包/短包** 长度与 **Manufacturer 命令集** 是否一致。

### 4. HDMI/DP：HPD 与 EDID

- **HPD**：**hotplug detect** 中断风暴或 **debounce** 不当会导致 **频繁重枚举**。
- **EDID**：**`failed to read edid`**、**`EDID invalid`**；检查 **DDC/I2C**、**电平转换**、**线缆**。DP 还有 **AUX channel** 错误。

### 5. 高通 DPU / SDE

关键词：**commit、flush、pp_done、underrun、ctl_start、vbif、rotator**。

- **underrun**：带宽或 **clock** 不够，或 **tear-free** 配置与 **vblank** 不匹配。
- **flush 无 pp_done**：可能 **hang** 在 **DSPP/SSPP** 或 **fence** 未 signal。

### 6. MTK OVL / DISP

关键词：**ovl、rdma、wdma、mutex、disp_clock、MML**（新平台）。**mutex** 配置错误会导致 **图层不更新或花屏**。

---

## 三、疑难杂症排查（结构化）

### 1. 不亮屏（背光有/无）

| 项目 | 内容 |
|------|------|
| **现象** | 全黑；或背光亮但无图像。 |
| **日志特征** | **DSI timeout**；**panel not ready**；**failed to enable vdd**；无 **first vblank**；**pwm/backlight** 报错。 |
| **排查步骤** | ① **`modetest -s`** 能否出图；② 量测 **reset/LCD_EN/IOVCC** 时序；③ 核对 **DSI init 序列** 与 **sleep 延时**；④ 查 **backlight pwm polarity/duty**；⑤ **regulator/clk** 是否按序开关。 |
| **解决方案** | 修正 **DTS 时序** 与 **驱动 power-on 顺序**；补齐 **panel 规格书** 要求的 **delay**；修正 **PWM active level**；必要时 **降低 DSI lane rate** 排除信号完整性。 |

### 2. 花屏 / 闪屏

| 项目 | 内容 |
|------|------|
| **现象** | 条纹、色块、整屏闪动。 |
| **日志特征** | **DSI CRC**、**fifo overflow**、**underflow**；偶发 **link training failed**（对 DP）。 |
| **排查步骤** | ① 核对 **timing/porch/clock** 与 panel **datasheet**；② 检查 **LP/HS 切换** 与 **burst/video mode**；③ 测 **供电纹波** 与 **接地**；④ 降 **bit rate** 或调 **drive strength**。 |
| **解决方案** | 修正 **mode 参数**；调整 **PHY**；改善 **电源**；更新 **init 序列**（部分 panel 需 **gamma/VCOM** 寄存器）。 |

### 3. 撕裂（Tearing）

| 项目 | 内容 |
|------|------|
| **现象** | 横向撕裂线，动态画面明显。 |
| **日志特征** | **missed vblank**、**present early**、**fence timeout**；合成器 **repaint** 日志异常。 |
| **排查步骤** | ① 确认 **double/triple buffering**；② **page flip** 是否在 **vblank** 内提交；③ 关闭 **FRC/插帧** 对比；④ 查 **CRTC 与 panel TE** 是否同源。 |
| **解决方案** | 启用 **drmModePageFlip** 与 **vblank event**；Weston/KWin 打开 **tear-free**；嵌入式可接 **TE GPIO** 做 **sync**；保证 **atomic commit** 与 **fence** 顺序正确。 |

### 4. 颜色异常

| 项目 | 内容 |
|------|------|
| **现象** | 偏色、通道互换、发灰。 |
| **日志特征** | 少见；多在 **userspace** 或 **CSC** 配置。 |
| **排查步骤** | ① 确认 **RGB/BGR** 与 **DRM format**（**XRGB8888 vs XBGR**）；② 查 **gamma/BCLUT**；③ **Broadcast RGB**（HDMI）与 **limited/full range**。 |
| **解决方案** | 修正 **plane format** 与 **panel bus format**；调整 **gamma 表**；HDMI 用 **modetest -w** 或 **用户态属性** 设 **limited/full**。 |

### 5. 分辨率错误

| 项目 | 内容 |
|------|------|
| **现象** | 黑边、拉伸、模式 fallback 到安全模式。 |
| **日志特征** | **failed to read EDID**；**mode "3840x2160" not supported**；**invalid mode**。 |
| **排查步骤** | ① **`cat modes`** 与 **edid-decode**；② **`modetest -s` 指定 mode**；③ 查 **Scaler/BRD** 限制；④ **HDMI TMDS clock** 是否够。 |
| **解决方案** | 修 **EDID/线缆**；加 **whitelist mode**；降 **pixel clock** 或 **4:2:2**；更新 **firmware/PHY** 配置。 |

### 6. 触摸不同步

| 项目 | 内容 |
|------|------|
| **现象** | 触点偏移、跟手延迟大。 |
| **日志特征** | **input** 层 **rate** 与 **frame** 日志不同步；合成器 **latency** 大。 |
| **排查步骤** | ① 对比 **touch report rate** 与 **显示刷新率**；② 校准 **坐标映射**（旋转、缩放、多屏）；③ 查 **defer module** 与 **buffer queue**。 |
| **解决方案** | 调整 **input 驱动 reporting**；Weston **calibration**；统一 **rotation** 与 **touch matrix**；降低 **pipeline depth**。 |

### 7. 休眠唤醒不恢复

| 项目 | 内容 |
|------|------|
| **现象** | 唤醒黑屏、闪一下灭、需重启。 |
| **日志特征** | **resume failed**；**DSI LP11** 异常；**regulator disable stuck**；**timeout on wait for vblank**。 |
| **排查步骤** | ① 抓 **suspend/resume** 全日志；② 核对 **power sequence** 与 **panel off→on**；③ 确认 **LP11** 在进入 ULPS 前后符合规范；④ 测 **唤醒后第一帧 commit** 是否成功。 |
| **解决方案** | 修正 **DTS pinctrl/regulator** 顺序；**resume** 里 **re-init panel**；必要时 **disable ULPS** 做 A/B；修复 **atomic state** 在 resume 的 **stale** 问题。 |

---

## 四、平台特有调试

### 高通（Qualcomm）

- **SDE debugfs**：在 **`/sys/kernel/debug/dri/0/`** 下查找 **sde、sde_dbg** 等节点（随版本变化），可 dump **pipe、mixer、ctl**。
- **`dsi_display_ctrl_*`**：DSI/Panel 控制相关日志与节点命名常带此前缀，配合 **`dmesg | grep -i dsi`**。
- **Android**：**`adb shell dumpsys SurfaceFlinger`** 查看 **layer、composition、HWC**；**`lshal`** 确认 **composer HAL** 版本。

### MTK（MediaTek）

- **`/d/mediatek/disp/`**（debugfs 挂载路径因内核配置而异）：**disp_dump**、**mutex**、**ovl** 状态。
- **`mtkfb_debug`**（传统）：部分平台仍支持 **layer dump**；新平台逐步迁移至 **DRM debugfs**。

---

## 五、建议的排障顺序（速查）

1. **`dmesg`** 粗看 **DSI/HDMI/DP/atomic** 报错。  
2. **`modetest -c/-p/-s`** 最小化复现 **KMS** 是否正常。  
3. **`debugfs .../state`** 定格 **失败时 topology**。  
4. **外接屏**：**EDID + 线缆 + HPD**；**内屏**：**reset/PWM/init 序列/供电**。  
5. **仅合成器异常**：**Weston + WAYLAND_DEBUG**，查 **EGL/modifier**。  

将上述输出与 **现象表** 一并归档，可显著缩短二次分析时间。

---

## 六、附录：命令与内核开关速查

### 附录 A：modetest 进阶与排错要点

**查看帮助与子命令差异**：不同发行版打包的 **modetest** 版本不一，建议先执行 **`modetest --help`** 确认是否支持 **`-a`（atomic 能力）**、**`-r`（仅探测）** 等选项。若在 **SSH 会话** 中运行点屏命令，需保证 **当前 VT 未被其他进程独占 DRM master**，否则可能得到 **EBUSY**；可临时停 **图形服务** 或在 **串口控制台** 复现。

**CRTC 与 Connector 绑定**：**`-s`** 中的 **`@crtc_id`** 必须与该 connector 的 **encoder 拓扑** 相容。用 **`-c`** 看 **possible encoders/crtcs**（若打印项较旧，以 **`drm_info`** 的 JSON 为准）。错误示例：把 **DSI connector** 绑到 **仅支持 DP 的 CRTC**，会在 **atomic_check** 阶段失败。

**刷新率写法**：**`1920x1080-60`** 中的 **60** 表示 **60Hz**；若面板 **modes** 列表里是 **59.94**，需用 **精确 mode 名** 或让驱动 **round**。嵌入式 **DSI command mode** 常只有 **固定几种 mode**，强行指定 **不存在** 的 **WxH** 会 **EINVAL**。

**`-P` 与 overlay 验证流程（推荐）**：① **`modetest -p`** 记录 **plane id**、**type（Primary/Cursor/Overlay）**、**formats**；② 用 **`-s`** 先点亮 **primary**；③ 再用 **`-P`**（按本机 **help** 说明）叠加 **第二块 buffer**，观察 **硬件合成** 是否走 **DPU OVL** 而非 **GPU compose**。若 **overlay 始终不走硬件**，可能是 **modifier**、**alpha** 或 **Zpos** 不被接受。

**`-w` 写属性调试技巧**：属性名含空格时需按 **shell 引号** 包裹；值为 **range** 时超出范围会 **EINVAL**。可配合 **`drm_info`** 查看 **enum** 合法取值。对 **HDR metadata**、**Colorspace** 类属性，建议 **先 modetest 验证** 再接到 **Weston/KWin**。

### 附录 B：`drm.debug` 与 dynamic_debug

在 **cmdline** 或 **sysctl** 中设置 **`drm.debug=0x1ff`** 可打开较全的 **DRM 核心日志**（具体 **bit** 含义见 **Documentation/gpu/drm-mm.rst** 与内核 **drm_drv.c** 注释）。生产环境慎用，避免 **日志风暴**；排障时可 **短时开启** 并 **串口抓取**。

对驱动私有 **`pr_info`**，可用：

```bash
# 示例：打开 drm 子系统部分文件的 dynamic debug
echo 'file msm_* +p' > /sys/kernel/debug/dynamic_debug/control
```

路径与通配符随 **驱动源码文件名** 变化，以 **`dynamic_debug`** 文档为准。

### 附录 C：EDID 与 DDC 辅助工具

**`edid-decode`** 除分辨率外，还可看 **Established/Timings**、**CTA-861** 扩展、**HDR static metadata**。若 **HDMI 颜色异常**，核对 **Video Data Range** 与 **IT content** 标志。

**`i2cdetect`**（硬件可达时）扫描 **DDC 地址 0x50** 是否存在，快速判断 **线缆/电平转换/Mux** 是否断链。注意 **ARM64 SBC** 上 **I2C bus 号** 与 **原理图** 一致。

### 附录 D：Weston 与 dmabuf 常见问题

**`weston.ini`** 中 **`output`** 的 **mode**、**transform** 与 **KMS mode** 不一致时，可能出现 **缩放模糊** 或 **刷新率错误**。**`--use-pixman`** 可绕过 **GL** 做 **对照实验**（性能差，仅用于区分 **渲染路径** 问题）。

**`WAYLAND_DEBUG=server`** 类日志体量极大，建议 **复现瞬间短采** 并配合 **`grep dmabuf`**、**`grep failed`**。

### 附录 E：fbtest 与 deqp-egl 使用边界

**fbtest** 更适合 **legacy fbdev** 或 **early boot**；在 **KMS-only** 栈上若仍残留 **/dev/fb0**，测试结果只验证 **fbdev 兼容层**，**不能替代 modetest**。**deqp-egl** 失败需记录 **用例全名**、**GPU 驱动版本**、**Mesa/EGL** 版本；同一用例在 **不同分辨率** 下失败，常与 **tiling、modifier、resolve** 相关。

### 附录 F：DSI 低功耗与错误恢复的日志阅读要点

当内核打印 **进入 ULPS**、**退出 ULPS**、**lane turnaround** 相关语句时，建议结合 **示波器** 或 **逻辑分析仪** 核对 **数据 lane 与时钟 lane** 是否满足 **MIPI D-PHY** 规范中的 **准备时间与保持时间**。若 **错误恢复** 反复触发，除 **电气特性** 外，还应检查 **主机侧 escape 命令** 是否与 **面板固件版本** 匹配；部分 **车规或工控屏** 在 **宽温** 下需要 **重新校准** 驱动强度与 **均衡** 参数。**外围设备超时** 一类日志往往指向 **BTA** 未收到应答，此时可 **降低 bus 频率** 或 **拆分长包** 做对比实验。

### 附录 G：HDMI/DP 认证与 TMDS/FRL 相关误区

**HDMI 2.1** 引入 **FRL** 后，**source** 与 **sink** 的 **训练序列** 更长，日志中可能出现 **link training step failed**。若 **短米线正常、长线异常**，除 **线缆质量** 外，还要考虑 **预加重** 与 **源端输出幅度** 是否在 **驱动可配范围** 内。**DP** 侧 **AUX 读写失败** 有时是 **GPIO 复用** 或 **电源时序** 导致 **面板未上电** 就已发起 **读取 EDID**，表现为 **间歇性无法识别显示器**。此类问题在 **休眠唤醒** 后尤为常见，应在 **驱动 resume** 路径中确保 **DDC 供电** 与 **HPD 防抖** 完成后再 **发起 DRM 重探测**。

### 附录 H：合成器与内核协同的“假阳性”

有时 **用户报告花屏**，实际是 **应用层纹理格式** 与 **WL SHM** 或 **dmabuf modifier** 不一致造成的 **色带或错位**，内核 **DRM** 侧并无报错。处理流程应 **先用 modetest 纯色面** 排除 **显示链路**，再用 **最小 Wayland 客户端**（如 **simple-shm**）验证 **协议栈**。若 **仅特定 GPU 路径异常**，要抓取 **GL 驱动** 与 **composer** 日志，而不是在 **DSI 控制器** 上过度投入。

### 附录 I：文档化与回归建议

每一次重大显示问题 closure，建议保存：**（一）** 问题发生时的 **`/sys/class/drm` 全目录 tar**；**（二）** **`debugfs state`**；**（三）** **`modetest -cpr` 同类输出**；**（四）** **面板厂商提供的初始化脚本或寄存器表版本号**。回归时可用 **脚本化 modetest** 在 **CI 暗房设备** 上跑 **冒烟**，减少 **人为点屏遗漏**。

---

## 七、协作与沟通中的常见误区（中文补充）

第一，**“软件没问题”** 若仅指 **Android 框架无崩溃**，并不能推出 **KMS 配置正确**；必须以 **modetest 纯色面** 与 **weston-simple-egl** 这类 **最小用例** 分层验证。第二，**分辨率列表为空** 并不总是 **EDID 损坏**，也可能是 **HPD 脚悬空** 或 **电平转换器方向反接**，需要 **硬件同事** 参与 **示波** 而不是 **反复刷机**。第三，**花屏** 一词在 **现场** 常被混用：应区分 **整屏雪花**、**带状错位**、**局部窗口异常**，三者的 **日志指纹** 与 **怀疑对象** 完全不同。第四，**触摸不同步** 有时是 **输入子系统采样** 与 **显示合成** 的 **时钟域** 未对齐，而不是 **坐标矩阵** 算错；可在 **内核 tracepoint** 上 **打时间戳** 验证。第五，**休眠唤醒** 问题 **复现率低** 时，建议 **开启 freeze 任务** 与 **延长 resume 各阶段延时** 做 **压力注入**，以 **放大竞态**。

在 **跨地域协作** 时，附件应包含 **完整 dmesg** 与 **一次 modetest 录屏或照片**，避免仅凭 **口头描述颜色** 来 **推断色域** 问题。**版本信息** 至少写到 **内核 commit**、**驱动模块 vermagic**、**面板批次** 三级；同一 **面板料号** 不同 **玻璃供应商** 也可能 **微调初始化序列**，需要 **物料维度** 的记录。

---

*文档版本：与 libdrm/modetest 主流用法对齐；具体 property 名称以目标内核与驱动为准。*
