# Log 分析技巧

## 1. dmesg 日志分析

### 1.1 关键信息筛选

```bash
# Sensor 相关日志
dmesg | grep -iE "sensor|ov13b|imx|s5k|gc08"

# I2C 相关日志
dmesg | grep -iE "i2c|smbus"

# MIPI/CSI 相关日志
dmesg | grep -iE "mipi|csi|dphy|phy"

# ISP 相关日志
dmesg | grep -iE "isp|rkisp"

# V4L2 相关日志
dmesg | grep -iE "v4l2|video|media"

# 错误和警告
dmesg | grep -iE "error|fail|warn|bug|oops"
```

### 1.2 正常 Probe 日志示例

```
[  3.245] ov13b10 4-0010: chip id: 0x560d
[  3.246] ov13b10 4-0010: sensor probed successfully
[  3.280] rkisp1 ff910000.isp: Registered ov13b10 4-0010 as /dev/v4l-subdev0
[  3.281] rkisp1 ff910000.isp: Async subdev notifier completed
[  3.282] rkisp1 ff910000.isp: Registered /dev/video0
[  3.283] rkisp1 ff910000.isp: Registered /dev/media0
```

### 1.3 异常日志分析

```
# I2C 通信失败
[  3.100] ov13b10 4-0010: failed to read chip id: -6
  → -6 = -ENXIO: I2C 地址无应答
  → 检查：电源、MCLK、Reset、I2C 地址

[  3.100] ov13b10 4-0010: failed to read reg 0x300a: -110
  → -110 = -ETIMEDOUT: I2C 超时
  → 检查：SDA/SCL 是否被拉低，I2C 总线是否 stuck

# Chip ID 不匹配
[  3.100] ov13b10 4-0010: chip id mismatch: expected 0x560d, got 0x0000
  → Sensor 未正确初始化
  → 检查上电时序

# MIPI 错误
[  3.500] rkisp1: CRC error on MIPI CSI-2 data lane 0
  → MIPI 信号质量问题
  → 检查走线、阻抗、settle time

# Stream 超时
[  5.000] rkisp1: stream timeout waiting for frame start
  → Sensor 未输出数据
  → 检查 streaming 寄存器、MIPI lane 配置
```

## 2. 动态调试（dynamic_debug）

### 2.1 开启特定驱动的 debug 输出

```bash
# 开启特定文件的所有 dev_dbg
echo "file drivers/media/i2c/ov13b10.c +p" > \
  /sys/kernel/debug/dynamic_debug/control

# 开启特定模块
echo "module ov13b10 +p" > /sys/kernel/debug/dynamic_debug/control

# 开启特定函数
echo "func ov13b10_set_ctrl +p" > /sys/kernel/debug/dynamic_debug/control

# 开启 V4L2 框架调试
echo "module videobuf2_common +p" > /sys/kernel/debug/dynamic_debug/control
echo "module videobuf2_v4l2 +p" > /sys/kernel/debug/dynamic_debug/control
echo "module videodev +p" > /sys/kernel/debug/dynamic_debug/control

# 查看当前已开启的调试
cat /sys/kernel/debug/dynamic_debug/control | grep -v "^#" | grep "=p"

# 关闭调试
echo "module ov13b10 -p" > /sys/kernel/debug/dynamic_debug/control
```

### 2.2 增加打印信息

```bash
# 除了基本的打印，还可以添加行号、函数名、线程信息
# +p 启用打印
# +f 添加函数名
# +l 添加行号
# +t 添加线程 ID
echo "module ov13b10 +pflt" > /sys/kernel/debug/dynamic_debug/control
```

## 3. ftrace 跟踪

### 3.1 函数调用跟踪

```bash
# 追踪 V4L2 ioctl 调用链
echo nop > /sys/kernel/debug/tracing/current_tracer
echo function_graph > /sys/kernel/debug/tracing/current_tracer
echo 'v4l_*' > /sys/kernel/debug/tracing/set_graph_function

echo 1 > /sys/kernel/debug/tracing/tracing_on
# 执行操作...
v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=5
echo 0 > /sys/kernel/debug/tracing/tracing_on

cat /sys/kernel/debug/tracing/trace

# 输出示例（函数调用图）：
#  3)               |  v4l_streamon() {
#  3)               |    vb2_streamon() {
#  3)               |      vb2_core_streamon() {
#  3)               |        vb2_start_streaming() {
#  3)               |          rkisp1_start_streaming() {
#  3)   0.832 us    |            ov13b10_s_stream();
#  3)   1.234 us    |          }
#  3)   2.456 us    |        }
#  3)   3.789 us    |      }
#  3)   4.012 us    |    }
#  3)   4.567 us    |  }
```

### 3.2 I2C 操作跟踪

```bash
# 跟踪 I2C 传输
echo nop > /sys/kernel/debug/tracing/current_tracer
echo 1 > /sys/kernel/debug/tracing/events/i2c/enable
echo 1 > /sys/kernel/debug/tracing/tracing_on

# 执行 I2C 操作...

echo 0 > /sys/kernel/debug/tracing/tracing_on
cat /sys/kernel/debug/tracing/trace

# 可以看到每次 I2C 读写的地址、数据、时间
```

### 3.3 中断跟踪

```bash
# 跟踪 ISP 相关中断
echo 1 > /sys/kernel/debug/tracing/events/irq/irq_handler_entry/enable
echo 1 > /sys/kernel/debug/tracing/events/irq/irq_handler_exit/enable
echo 1 > /sys/kernel/debug/tracing/tracing_on

# 采集几帧...

echo 0 > /sys/kernel/debug/tracing/tracing_on
cat /sys/kernel/debug/tracing/trace | grep -i "isp\|csi"
```

## 4. 性能分析

### 4.1 帧间隔分析

```bash
# 使用 v4l2-ctl 的 verbose 输出分析帧间隔
v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=100 2>&1 | \
  grep "fps"

# 使用 timestamp 分析
v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=100 \
  --stream-to=/dev/null 2>&1

# 计算帧间隔标准差，判断帧率稳定性
```

### 4.2 延迟分析

```bash
# SOF (Start of Frame) 到应用收到 buffer 的延迟

# 方法1：使用 ftrace timestamp
echo function > /sys/kernel/debug/tracing/current_tracer
echo 'rkisp1_isr vb2_buffer_done' > /sys/kernel/debug/tracing/set_ftrace_filter
# ISR timestamp → buffer done timestamp = 处理延迟

# 方法2：在驱动中添加 ktime_get() 打印
```

## 5. 常用日志模式

### 5.1 完整调试模式

```bash
#!/bin/bash
# camera_debug.sh - Camera 完整调试脚本

echo "=== 系统信息 ==="
uname -a
cat /proc/version

echo "=== Camera 设备 ==="
v4l2-ctl --list-devices 2>/dev/null

echo "=== Media 拓扑 ==="
media-ctl -d /dev/media0 -p 2>/dev/null

echo "=== I2C 设备 ==="
for bus in /dev/i2c-*; do
    bus_num=$(basename $bus | sed 's/i2c-//')
    echo "Bus $bus_num:"
    i2cdetect -y $bus_num 2>/dev/null
done

echo "=== GPIO 状态 ==="
cat /sys/kernel/debug/gpio 2>/dev/null | grep -i cam

echo "=== 时钟状态 ==="
cat /sys/kernel/debug/clk/clk_summary 2>/dev/null | grep -iE "cam|cif|isp|csi"

echo "=== Regulator 状态 ==="
for reg in /sys/class/regulator/regulator.*; do
    name=$(cat $reg/name 2>/dev/null)
    if echo "$name" | grep -qi "cam\|avdd\|dvdd\|dovdd"; then
        echo "$name: $(cat $reg/state 2>/dev/null) $(cat $reg/microvolts 2>/dev/null)uV"
    fi
done

echo "=== dmesg Camera 日志 ==="
dmesg | grep -iE "camera|sensor|ov|imx|csi|mipi|isp|v4l2" | tail -50

echo "=== 错误日志 ==="
dmesg | grep -iE "error|fail|warn" | grep -iE "camera|sensor|i2c|csi|mipi|isp" | tail -20
```

### 5.2 持续监控模式

```bash
#!/bin/bash
# camera_monitor.sh - 持续监控 Camera 状态

while true; do
    clear
    echo "=== $(date) ==="
    
    # 帧率监控
    echo "--- Frame Rate ---"
    timeout 3 v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=30 2>&1 | \
      tail -1
    
    # 错误监控
    echo "--- Recent Errors ---"
    dmesg | grep -iE "error|fail" | grep -iE "cam|sensor|csi|isp" | tail -5
    
    # 中断计数
    echo "--- Interrupts ---"
    cat /proc/interrupts | grep -iE "isp\|csi" 2>/dev/null
    
    sleep 5
done
```

## 6. 日志保存建议

```bash
# 出问题时保存完整日志
mkdir -p /tmp/camera_debug_$(date +%Y%m%d_%H%M%S)
cd /tmp/camera_debug_*

dmesg > dmesg.log
media-ctl -d /dev/media0 -p > media_topology.log
v4l2-ctl -d /dev/video0 --all > v4l2_info.log 2>&1
v4l2-ctl -d /dev/v4l-subdev0 --list-ctrls > subdev_ctrls.log 2>&1
cat /sys/kernel/debug/gpio > gpio.log 2>/dev/null
cat /sys/kernel/debug/clk/clk_summary > clk.log 2>/dev/null
cat /proc/interrupts > interrupts.log

# 打包发送给同事分析
tar czf camera_debug.tar.gz *.log
```
