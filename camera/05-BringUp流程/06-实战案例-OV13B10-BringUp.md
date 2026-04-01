# 实战案例：OV13B10 Bring Up

## 1. 项目背景

| 项目 | 信息 |
|------|------|
| Sensor 型号 | OmniVision OV13B10 |
| 分辨率 | 13MP (4208×3120) |
| 接口 | MIPI CSI-2, 4 Lane |
| 数据格式 | RAW10 |
| I2C 地址 | 0x10 (7bit) |
| Chip ID | 0x560D |
| 平台 | Rockchip RK3588 |
| ISP | RKISP v3.0 |

## 2. 准备工作

### 2.1 确认已有驱动

```bash
# 内核中已有 OV13B10 驱动
ls drivers/media/i2c/ov13b10.c
# → 存在！直接使用，只需配置 DTS
```

### 2.2 硬件连接确认（从原理图获取）

```
Camera 连接方式：
├── I2C: i2c4 (SDA/SCL)
├── CSI: MIPI CSI-2 Port 0, 4 Lane D-PHY
├── MCLK: CLK_MIPI_CAMARAOUT_M1 (24MHz)
├── Reset: GPIO4_A0 (Active Low)
├── PWDN: GPIO4_A1 (Active High)
├── AVDD: LDO7 (2.8V)
├── DVDD: GPIO 控制的 fixed regulator (1.2V)
└── DOVDD: LDO6 (1.8V)
```

## 3. DTS 配置

### 3.1 电源 Regulator 定义

```dts
/* 在根节点添加 fixed regulator */
cam_dvdd: cam-dvdd-regulator {
    compatible = "regulator-fixed";
    regulator-name = "cam_dvdd";
    regulator-min-microvolt = <1200000>;
    regulator-max-microvolt = <1200000>;
    gpio = <&gpio3 RK_PB0 GPIO_ACTIVE_HIGH>;
    enable-active-high;
    startup-delay-us = <500>;
};
```

### 3.2 Sensor I2C 节点

```dts
&i2c4 {
    status = "okay";
    clock-frequency = <400000>;  /* I2C Fast Mode */

    ov13b10: camera@10 {
        compatible = "ovti,ov13b10";
        reg = <0x10>;

        clocks = <&cru CLK_MIPI_CAMARAOUT_M1>;
        clock-names = "xclk";
        clock-frequency = <24000000>;

        avdd-supply = <&vcc_cam_avdd>;   /* PMIC LDO7 2.8V */
        dvdd-supply = <&cam_dvdd>;        /* Fixed regulator 1.2V */
        dovdd-supply = <&vcc_cam_dovdd>;  /* PMIC LDO6 1.8V */

        reset-gpios = <&gpio4 RK_PA0 GPIO_ACTIVE_LOW>;

        rotation = <0>;
        orientation = <1>;  /* 后摄 */

        port {
            ov13b10_out: endpoint {
                remote-endpoint = <&mipi_in_ucam0>;
                data-lanes = <1 2 3 4>;
                clock-noncontinuous;
                link-frequencies = /bits/ 64 <560000000>;
            };
        };
    };
};
```

### 3.3 CSI D-PHY 和 ISP 连接

```dts
&csi2_dphy0_hw {
    status = "okay";
};

&csi2_dphy0 {
    status = "okay";

    ports {
        #address-cells = <1>;
        #size-cells = <0>;

        port@0 {
            reg = <0>;
            mipi_in_ucam0: endpoint {
                remote-endpoint = <&ov13b10_out>;
                data-lanes = <1 2 3 4>;
            };
        };

        port@1 {
            reg = <1>;
            csidphy0_out: endpoint {
                remote-endpoint = <&mipi0_csi2_input>;
            };
        };
    };
};

&mipi0_csi2 {
    status = "okay";

    ports {
        #address-cells = <1>;
        #size-cells = <0>;

        port@0 {
            reg = <0>;
            mipi0_csi2_input: endpoint {
                remote-endpoint = <&csidphy0_out>;
            };
        };

        port@1 {
            reg = <1>;
            mipi0_csi2_output: endpoint {
                remote-endpoint = <&cif_mipi_in0>;
            };
        };
    };
};

&rkcif {
    status = "okay";
};

&rkcif_mipi_lvds {
    status = "okay";

    port {
        cif_mipi_in0: endpoint {
            remote-endpoint = <&mipi0_csi2_output>;
        };
    };
};

&rkisp0 {
    status = "okay";
};

&isp0_mmu {
    status = "okay";
};
```

## 4. 内核配置

```bash
# 确保以下选项开启
make menuconfig

# Device Drivers → Multimedia support
CONFIG_MEDIA_SUPPORT=y
CONFIG_MEDIA_CAMERA_SUPPORT=y
CONFIG_VIDEO_V4L2_SUBDEV_API=y

# Device Drivers → Multimedia → Sensors
CONFIG_VIDEO_OV13B10=m  # 或 =y

# Device Drivers → Multimedia → Rockchip
CONFIG_VIDEO_ROCKCHIP_ISP=y
CONFIG_PHY_ROCKCHIP_CSI2_DPHY=y
```

## 5. 编译部署

```bash
# 编译
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j$(nproc)

# 拷贝内核和模块到设备
adb push arch/arm64/boot/Image /tmp/
adb push drivers/media/i2c/ov13b10.ko /tmp/

# 部署 DTB
adb push arch/arm64/boot/dts/rockchip/rk3588-board.dtb /tmp/
```

## 6. 验证过程

### Step 1: I2C 验证

```bash
# 开机后检查 I2C
i2cdetect -y 4

# 输出：
#      0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f
# 10: 10 -- -- -- -- -- -- -- -- -- -- -- -- -- -- --
# → 在 0x10 检测到设备，I2C 通信正常！

# 手动读取 Chip ID
i2ctransfer -y 4 w2@0x10 0x30 0x0A r2
# 输出: 0x56 0x0d → Chip ID = 0x560D ✓
```

### Step 2: 驱动加载

```bash
# 加载驱动模块
insmod /tmp/ov13b10.ko

# 检查 probe 结果
dmesg | tail -20
# [  12.345] ov13b10 4-0010: chip id: 0x560d
# [  12.346] ov13b10 4-0010: detected OV13B10 sensor
# [  12.400] rkisp0: Async subdev notifier completed
# → Probe 成功！

# 检查设备节点
ls /dev/video*
# /dev/video0 /dev/video1 /dev/video2 ...

ls /dev/v4l-subdev*
# /dev/v4l-subdev0

ls /dev/media*
# /dev/media0
```

### Step 3: 拓扑检查

```bash
media-ctl -d /dev/media0 -p

# 关键输出：
# Entity: ov13b10 4-0010
#   pad0: Source
#         -> "rockchip-csi2-dphy0":0 [ENABLED]
#
# Entity: rockchip-csi2-dphy0
#   pad0: Sink
#         <- "ov13b10 4-0010":0 [ENABLED]
#   pad1: Source
#         -> "rkisp0-isp-subdev":0 [ENABLED]
# ...
```

### Step 4: 测试图案出图

```bash
# 使能 Color Bar
v4l2-ctl -d /dev/v4l-subdev0 --set-ctrl test_pattern=1

# 配置格式
v4l2-ctl -d /dev/video0 \
  --set-fmt-video width=1920,height=1080,pixelformat=NV12

# 采集
v4l2-ctl -d /dev/video0 \
  --stream-mmap --stream-count=5 --stream-to=test_bar.raw

# 验证文件大小 (1920×1080×1.5 = 3,110,400)
ls -la test_bar.raw
# -rw-r--r-- 1 root root 3110400 ... test_bar.raw ✓

# 查看图像
ffplay -f rawvideo -pix_fmt nv12 -s 1920x1080 test_bar.raw
# → 显示正确的彩条图案 ✓
```

### Step 5: 实际出图

```bash
# 关闭测试图案
v4l2-ctl -d /dev/v4l-subdev0 --set-ctrl test_pattern=0

# 设置合理的曝光和增益
v4l2-ctl -d /dev/v4l-subdev0 --set-ctrl exposure=1000
v4l2-ctl -d /dev/v4l-subdev0 --set-ctrl analogue_gain=32

# 采集实际图像
v4l2-ctl -d /dev/video0 \
  --stream-mmap --stream-count=30 --stream-to=real.raw

# 查看帧率
v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=100
# fps: 29.97 ✓
```

### Step 6: 全分辨率测试

```bash
# 切换到 13MP 全分辨率
v4l2-ctl -d /dev/video0 \
  --set-fmt-video width=4208,height=3120,pixelformat=NV12

v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=10
# fps: 30.01 ✓
```

### Step 7: 功能验证

```bash
# 曝光测试
for exp in 100 500 1000 2000 3000; do
    v4l2-ctl -d /dev/v4l-subdev0 --set-ctrl exposure=$exp
    v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=3 \
      --stream-to=exp_${exp}.raw
done
# → 亮度随曝光增大逐渐变亮 ✓

# 增益测试
for gain in 16 32 64 128; do
    v4l2-ctl -d /dev/v4l-subdev0 --set-ctrl analogue_gain=$gain
    v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=3 \
      --stream-to=gain_${gain}.raw
done
# → 亮度和噪声随增益增大 ✓

# 翻转测试
v4l2-ctl -d /dev/v4l-subdev0 --set-ctrl horizontal_flip=1
v4l2-ctl -d /dev/v4l-subdev0 --set-ctrl vertical_flip=1
# → 图像正确翻转 ✓
```

### Step 8: 稳定性测试

```bash
# 长时间采集
v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=10000
# → 10000 帧无异常 ✓

# Stream on/off 循环
for i in $(seq 1 100); do
    v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=10 > /dev/null 2>&1
    echo "Cycle $i: OK"
done
# → 100 次循环无异常 ✓
```

## 7. 遇到的问题及解决

### 问题 1: 首次测试图像全绿

**现象**：采集到的 NV12 图像显示为全绿色
**原因**：ISP 输入的 Bayer 格式设置为 RGGB，但实际 OV13B10 默认输出为 BGGR
**解决**：

```bash
# 检查 Sensor 默认 Bayer 排列
# OV13B10 默认 flip=0 时输出 BGGR

# 修改 ISP 输入格式
media-ctl --set-v4l2 "'ov13b10 4-0010':0 [fmt:SBGGR10_1X10/1920x1080]"
# → 图像颜色正常 ✓
```

### 问题 2: 4 Lane 模式 MIPI 超时

**现象**：4 Lane 模式下 stream timeout
**原因**：DTS 中 CSI D-PHY 的 lane 映射与实际硬件不一致
**解决**：

```dts
/* 修改前 */
data-lanes = <1 2 3 4>;

/* 修改后（根据硬件 lane swap） */
data-lanes = <1 2 3 4>;  /* 本案例无需 swap，但需确认 */
/* 实际问题是 link-frequency 值不对 */
link-frequencies = /bits/ 64 <560000000>;  /* 修正为正确值 */
```

## 8. 最终验证结果

| 验证项 | 结果 |
|--------|------|
| I2C 通信 | PASS |
| Chip ID | 0x560D ✓ |
| 1080P 30fps | PASS |
| 4208x3120 30fps | PASS |
| Test Pattern | PASS |
| 曝光控制 | PASS |
| 增益控制 | PASS |
| H/V Flip | PASS |
| Stream 循环 100次 | PASS |
| 长时间 10000帧 | PASS |

**Bring Up 耗时**：约 2 天（有已有驱动的情况下）
