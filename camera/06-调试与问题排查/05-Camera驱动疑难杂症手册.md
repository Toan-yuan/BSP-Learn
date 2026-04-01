# Camera 驱动实战调试与疑难杂症手册

本文面向 Linux/Android 相机链路（Sensor → CSI → ISP → HAL）的 bring-up 与线上问题排查，汇总常用工具、内核与平台日志特征，以及典型故障的闭环处理思路。建议与 DTS、CCI/I2C、pipeline 配置文档对照阅读。

---

## 一、常用调试工具详解

### 1.1 v4l2-ctl（V4L2 用户态瑞士军刀）

**作用**：枚举设备、查询/设置格式与控制项、触发抓帧、查看能力，是验证「内核节点是否就绪」的第一道门槛。

**列设备与能力**

```bash
# 列出所有 V4L2 设备节点
v4l2-ctl --list-devices

# 指定设备（常见为 /dev/video0 或平台自定义编号）
v4l2-ctl -d /dev/video0 --all

# 仅列出支持的像素格式与分辨率
v4l2-ctl -d /dev/video0 --list-formats-ext
```

**查格式 / 设格式**

```bash
# 当前格式
v4l2-ctl -d /dev/video0 --get-fmt-video

# 设置捕获格式（示例：1920x1080 NV12）
v4l2-ctl -d /dev/video0 --set-fmt-video=width=1920,height=1080,pixelformat=NV12

# 多平面（MPLANE）节点
v4l2-ctl -d /dev/video0 --get-fmt-video-mplane
v4l2-ctl -d /dev/video0 --set-fmt-video-mplane=width=3840,height=2160,pixelformat=NV12
```

**控件（曝光、增益等）**

```bash
# 列出所有控件及当前值
v4l2-ctl -d /dev/video0 --list-ctrls

# 列出扩展控件（含 ISP/sensor 自定义）
v4l2-ctl -d /dev/video0 --list-ctrls-menus

# 设置（示例）
v4l2-ctl -d /dev/video0 --set-ctrl=exposure=10000,gain=128
```

**抓帧到文件（验证数据通路）**

```bash
# 按帧数抓取 RAW/YUV（需节点支持且格式匹配）
v4l2-ctl -d /dev/video0 --set-fmt-video=width=4032,height=3024,pixelformat=RG10
v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=1 --stream-to=/data/cap.raw
```

**注意**：部分平台主路径在 `media` 子设备上，需先 `media-ctl` 把 pipeline 接通，否则 `v4l2-ctl` 会报 `EINVAL` 或 0 字节。

### 1.2 media-ctl（Media Controller 拓扑与链路）

**作用**：查看 entity/pad/link，配置「Sensor → CSIPHY → CSI2 → ISP」等拓扑，是 RAW 通路 bring-up 的核心工具。

**查看拓扑**

```bash
# 默认设备（多为 /dev/media0）
media-ctl -p

# 指定 media 设备
media-ctl -d /dev/media1 -p
```

**设置格式与链路（示例思路）**

```bash
# 在指定 pad 上设置格式（名称以 media-ctl -p 输出为准）
media-ctl -d /dev/media0 --set-v4l2 '"imx586 1-0010":0[fmt:SRGGB10_1X10/4032x3024]'

# 建立 link（enable/disable）
media-ctl -d /dev/media0 --link "'imx586 1-0010':0 -> 'csiphy0':0[1]"
media-ctl -d /dev/media0 --link "'csiphy0':1 -> 'csi2':0[1]"
```

实际 entity 名称因驱动而异，务必以 `-p` 输出为准复制粘贴，避免拼写错误导致 silent failure。

### 1.3 yavta（Yet Another V4L2 Test Application）

**作用**：对复杂 buffer、多 plane、RAW 抓取更友好，适合验证 stride、bytesperline 与用户态对齐。

**常用示例**

```bash
# 枚举设备与格式
yavta --enum-formats /dev/video0

# 抓取指定数量帧到文件
yavta -c1 -f SRGGB10_4032x3024 -s 4032x3024 --capture=10 -F /data/out.raw /dev/video0

# 带 mmap/userptr 等可查阅 yavta -h（不同版本选项略有差异）
```

若 yavta 报 `VIDIOC_S_FMT` 失败，优先回到 `media-ctl` 检查上游 pad 格式是否已协商一致。

---

## 二、关键日志解读

### 2.1 dmesg：Sensor probe 成功 / 失败

**成功特征（典型）**

- 出现 `probe`/`bound`/`registered` 等字样，且 I2C 地址、compatible 与 DTS 一致。
- 无连续 `i2c transfer failed`、`-6`（ENXIO）、`-110`（ETIMEDOUT）在 probe 阶段刷屏。

**失败特征**

- `error -121`（EREMOTEIO）或 `failed to read chip id`：多为 I2C 不通、地址错误、电平/时序问题。
- `deferred probe`：依赖的 clock/regulator/gpio 未就绪，需查依赖驱动与 DTS `phandle`。
- `match of_node failed`：compatible 与驱动 `of_match_table` 不一致。

### 2.2 CSI 错误：CRC、SOT、Settle

| 日志关键词 | 含义简述 | 常见原因 |
|-----------|----------|----------|
| CRC error | 包校验失败 | 线材/连接器、ESD、速率过高、端接不当 |
| SOT / sync / SOF 异常 | 起始同步异常 | 时钟 lane 极性、HS settle、频率与 datasheet 不符 |
| settle / settle_cnt | HS 进入稳定时间 | settle 寄存器或 DT 参数与 PHY 不匹配 |

**排查方向**：核对 MIPI lane 数、速率（Mbps）、HS prepare/zero/settle（或平台等价参数）、极性 swap；示波器/协议分析仪辅助；降低速率做二分验证。

### 2.3 ISP：overflow、underflow、frame drop

- **overflow**：ISP 或内存口来不及消费，带宽或时钟不足、DDR 拥塞、多个 context 抢总线。
- **underflow**：某级 pipeline 供数不足，常见于错误停流顺序或时钟门控过早关闭。
- **frame drop / skip**：队列满、同步信号抖动、用户态取帧慢。

结合 `debugfs`/厂商计数器（若开放）与 `perf`/`DDR` 带宽数据交叉验证。

### 2.4 高通 CamX 日志关键词

在 logcat 中过滤（包名/Tag 因版本而异，以下为常见语义）：

- **CHI**：Camera HAL Interface 层，自定义 feature、sensor 模块常在此打印。
- **Node**：拓扑中的处理节点（IFE/BPS/IPE 等），节点创建、端口连接失败会带 Node 名。
- **Pipeline**：整条管线配置；`CreatePipeline` 失败多因 XML/JSON 与硬件能力不匹配。
- **Request**：一帧请求生命周期；`RequestError`、`BufferError` 多与 fence、buffer 池、同步有关。

### 2.5 MTK imgsensor 日志关键词

内核 `dmesg` / `logcat`（视集成方式）中关注：

- `imgsensor`、`sensor_list`、`i2c_write`、`set_mirror_flip` 等驱动特有符号。
- `SENSOR_FEATURE`、`frame_length`、`line_length` 与曝光行计算相关打印（调试帧率、曝光时）。
- 配对失败时常见 `read id fail`、`sensor not found`。

---

## 三、疑难杂症排查（现象 → 日志 → 步骤 → 解决）

### 3.1 花屏

| 项目 | 内容 |
|------|------|
| **现象** | 预览块状错位、彩色条纹、周期性错乱。 |
| **日志特征** | 较少直接报「花屏」；可能伴随 CSI CRC、或用户态 stride 警告；格式协商 silent wrong。 |
| **排查步骤** | ① `v4l2-ctl --get-fmt-video` 与 `media-ctl -p` 核对 width/height/pixelformat；② 确认 bytesperline/stride 对齐（常 64/128/256）；③ 核对 Bayer order（BGGR/RGGB/GRBG/GBRG）与 ISP 默认是否一致。 |
| **解决方案** | 修正 DT/驱动默认格式；ISP 输入 order 寄存器或 CHI 中 swap；用户态 buffer stride 按驱动要求分配。 |

### 3.2 绿屏 / 黑屏

| 项目 | 内容 |
|------|------|
| **现象** | 全绿或全黑，无有效图像。 |
| **日志特征** | I2C 超时；`No frame`；MCLK 相关 clock enable 打印缺失；regulator 未 `enabled`。 |
| **排查步骤** | ① 万用表/示波器查 DVDD/AVDD/IOVDD 时序；② 量 MCLK 频率与幅度；③ `i2cdetect -y bus` 是否可见地址；④ 核对 reset/gpio 极性与上电延时。 |
| **解决方案** | 调整 DTS `power-on-sequence`；修正 `pwdn`/`reset` active level；补 MCLK parent 与 enable 依赖；修 I2C 地址（见 3.5）。 |

### 3.3 偏色

| 项目 | 内容 |
|------|------|
| **现象** | 整体色偏、肤色异常。 |
| **日志特征** | AWB 收敛日志（若有）；tuning 加载失败；CCM 矩阵全 0 或默认未替换。 |
| **排查步骤** | ① 确认光源与标定场景一致；② 检查 shading/CCM/AWB 参数是否针对当前 sensor/module；③ 确认 IR cut 与 lens 型号匹配。 |
| **解决方案** | 重新色温标定与 3A tuning；更新 chromatix/XML；验证 R/G/B channel gain 限幅。 |

### 3.4 帧率不稳

| 项目 | 内容 |
|------|------|
| **现象** | FPS 波动、预览卡顿。 |
| **日志特征** | SOF 间隔抖动打印；ISP `drop`；DDR 带宽警告。 |
| **排查步骤** | ① 统计帧间隔（内核 trace 或 HAL）；② 降分辨率/关闭多路并发试复现；③ 查 VBLANK/HTS/VTS 与 line rate。 |
| **解决方案** | 优化 exposure cap；调整 blanking；提升 ISP 时钟或 DDR 频点；减少同开 pipeline。 |

### 3.5 Sensor 无法识别

| 项目 | 内容 |
|------|------|
| **现象** | 驱动不加载或 probe 失败，HAL 枚举不到。 |
| **日志特征** | `read reg 0xXXXX failed`；`chip id mismatch`。 |
| **排查步骤** | ① **7-bit 与 8-bit 地址**：Linux DTS 中 I2C 通常写 **7-bit**（如 0x34），部分文档给 8-bit（0x68），需右移一位核对；② 电源顺序：先核再 IO 再 MCLK 再 I2C；③ 检查 `i2c-gpio` 或 bitbang 速率。 |
| **解决方案** | 更正 `reg = <0x34>`；延长 reset 后延时；修复上拉与线长。 |

### 3.6 多摄切换闪退

| 项目 | 内容 |
|------|------|
| **现象** | 切换前后摄应用崩溃或卡死。 |
| **日志特征** | `fence timeout`；`BufferQueue` abandoned；`use-after-free`（内核若有问题）。 |
| **排查步骤** | ① 确认关闭顺序：先停流再关设备再释 buffer；② 查同步 fence 是否重复 signal；③ 多摄共享 CCI/ISP 时的锁与 refcount。 |
| **解决方案** | HAL 层保证 resource 释放顺序与 CamX session 一致；修复驱动中 `streamoff` 与 powerdown 竞态；调高 fence 超时仅作权宜，须根治阻塞点。 |

---

## 四、平台特有调试

### 4.1 高通

- **camxoverridesettings.txt**：覆盖日志等级、dump 路径、部分特性开关；路径因版本在 `/vendor/etc/camera/` 或类似目录，修改后需权限与重启策略符合平台要求。
- **dumpState**：相机服务卡死或 ANR 时，`dumpsys` 相关子系统（如 `media.camera`）抓取 pipeline 状态。
- **adb shell dumpsys media.camera**：查看 HAL 层 camera id、能力、当前 client 与错误统计。

```bash
adb shell dumpsys media.camera > /tmp/camera_dumpsys.txt
```

### 4.2 MTK

- **`/proc/driver/imgsensor`**（具体路径以机型为准）：部分版本暴露 sensor 状态、debug 开关。
- **hallog / 厂商 log 开关**：打开 imgsensor 与 HAL 详细日志，配合内部文档过滤 PID。

---

## 五、小结

实战调试应遵循「拓扑先于格式、格式先于 buffer、电感时序先于软件」的顺序：**media-ctl / v4l2-ctl** 验证内核；**dmesg** 看 CSI/I2C/probe；**平台日志（CamX / imgsensor）** 对接 HAL 与 tuning。每个异常尽量固化为「现象—日志—步骤—解决」四要素，便于团队复用与回归。

---

*文档版本：实战向速查；具体寄存器与路径请以芯片 BSP 与项目代码为准。*
