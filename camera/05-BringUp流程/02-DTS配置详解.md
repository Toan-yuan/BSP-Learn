# DTS 配置详解

## 1. Device Tree 在 Camera 中的作用

Device Tree（设备树）用于描述 Camera 硬件的连接关系和配置参数，包括：
- Sensor I2C 设备节点
- 电源和 GPIO 配置
- MIPI CSI 端口连接
- 时钟配置

## 2. Sensor I2C 节点

### 2.1 基本结构

```dts
&i2c4 {
    status = "okay";
    
    /* Sensor I2C 节点 */
    sensor@10 {
        compatible = "ovti,ov13b10";       /* 驱动匹配字符串 */
        reg = <0x10>;                       /* I2C 7bit 地址 */
        
        /* 时钟 */
        clocks = <&cru CLK_CIF_OUT>;        /* MCLK 时钟源 */
        clock-names = "xclk";               /* 时钟名称（与驱动对应） */
        clock-frequency = <24000000>;       /* MCLK 频率 24MHz */
        
        /* 电源 */
        avdd-supply = <&cam_avdd>;          /* 模拟电源 2.8V */
        dvdd-supply = <&cam_dvdd>;          /* 数字核心 1.2V */
        dovdd-supply = <&cam_dovdd>;        /* IO 电源 1.8V */
        
        /* GPIO */
        reset-gpios = <&gpio3 RK_PA4 GPIO_ACTIVE_LOW>;   /* 复位引脚 */
        powerdown-gpios = <&gpio3 RK_PA5 GPIO_ACTIVE_HIGH>; /* 待机引脚 */
        
        /* Sensor 方向和旋转 */
        rotation = <0>;                     /* 0 或 180 度旋转 */
        orientation = <1>;                  /* 0=前置, 1=后置, 2=外部 */
        
        /* MIPI CSI 端口配置 */
        port {
            sensor_out: endpoint {
                remote-endpoint = <&csi_in>;
                data-lanes = <1 2 3 4>;      /* MIPI Lane 分配 */
                clock-noncontinuous;          /* 非连续时钟模式 */
                link-frequencies = /bits/ 64 <360000000>;  /* 链路频率 */
            };
        };
    };
};
```

### 2.2 各属性详解

#### compatible
```dts
/* 格式: "vendor,model" */
compatible = "ovti,ov13b10";      /* OmniVision OV13B10 */
compatible = "sony,imx219";       /* Sony IMX219 */
compatible = "samsung,s5kgn2";    /* Samsung S5KGN2 */
compatible = "galaxycore,gc08a3"; /* GalaxyCore GC08A3 */
compatible = "hynix,hi846";       /* SK Hynix Hi846 */
```

#### reg（I2C 地址）
```dts
reg = <0x10>;     /* 7bit 地址 0x10 → 8bit 写地址 0x20 */
reg = <0x1a>;     /* 7bit 地址 0x1a → 8bit 写地址 0x34 */
reg = <0x36>;     /* 7bit 地址 0x36 → 8bit 写地址 0x6C */
```

#### 时钟配置
```dts
/* 引用平台时钟控制器的输出时钟 */
clocks = <&cru CLK_CIF_OUT>;        /* Rockchip */
clocks = <&clock_camcc CAM_CC_MCLK0_CLK>; /* Qualcomm */
clocks = <&camsys CLK_CAM_SENINF_CK>;     /* MTK */

clock-names = "xclk";    /* 或 "mclk", "xvclk" 等，与驱动代码对应 */
clock-frequency = <24000000>;  /* 24MHz */
clock-frequency = <19200000>;  /* 19.2MHz */
```

## 3. 电源配置

### 3.1 使用 Regulator

```dts
/* 在根节点或对应位置定义 regulator */
cam_avdd: cam-avdd-regulator {
    compatible = "regulator-fixed";
    regulator-name = "cam_avdd";
    regulator-min-microvolt = <2800000>;  /* 2.8V */
    regulator-max-microvolt = <2800000>;
    gpio = <&gpio0 RK_PB1 GPIO_ACTIVE_HIGH>;  /* GPIO 控制开关 */
    enable-active-high;
    startup-delay-us = <1000>;   /* 上电延时 */
};

cam_dvdd: cam-dvdd-regulator {
    compatible = "regulator-fixed";
    regulator-name = "cam_dvdd";
    regulator-min-microvolt = <1200000>;  /* 1.2V */
    regulator-max-microvolt = <1200000>;
    /* 如果是 PMIC 控制，引用 PMIC 的 LDO */
};

cam_dovdd: cam-dovdd-regulator {
    compatible = "regulator-fixed";
    regulator-name = "cam_dovdd";
    regulator-min-microvolt = <1800000>;  /* 1.8V */
    regulator-max-microvolt = <1800000>;
    vin-supply = <&vcc3v3_sys>;
};
```

### 3.2 使用 PMIC LDO

```dts
/* 如果电源由 PMIC 提供 */
&pmic {
    regulators {
        cam_avdd: LDO5 {
            regulator-name = "cam_avdd";
            regulator-min-microvolt = <2800000>;
            regulator-max-microvolt = <2800000>;
        };
    };
};

/* Sensor 节点中引用 */
sensor@10 {
    avdd-supply = <&cam_avdd>;  /* 引用 PMIC LDO */
};
```

## 4. CSI 端口配置

### 4.1 端口图（Port Graph）

V4L2 的 DTS 使用 OF Graph 绑定来描述设备之间的连接关系。

```dts
/* Sensor 端 */
sensor@10 {
    port {
        sensor_out: endpoint {
            remote-endpoint = <&csi_in>;    /* 指向 CSI 的 endpoint */
            data-lanes = <1 2 3 4>;          /* 4 Lane MIPI */
        };
    };
};

/* CSI 端 */
&csi2_dphy0 {
    status = "okay";
    
    ports {
        port@0 {
            reg = <0>;
            csi_in: endpoint {
                remote-endpoint = <&sensor_out>; /* 指向 Sensor */
                data-lanes = <1 2 3 4>;
            };
        };
        
        port@1 {
            reg = <1>;
            csi_out: endpoint {
                remote-endpoint = <&isp_in>;     /* 指向 ISP */
            };
        };
    };
};

/* ISP 端 */
&rkisp1 {
    status = "okay";
    
    port {
        isp_in: endpoint {
            remote-endpoint = <&csi_out>;
        };
    };
};
```

### 4.2 Data Lanes 配置

```dts
/* 2 Lane MIPI */
data-lanes = <1 2>;

/* 4 Lane MIPI */
data-lanes = <1 2 3 4>;

/* 4 Lane MIPI 带 Lane Swap（物理 Lane 顺序与逻辑不同） */
data-lanes = <3 4 1 2>;    /* 物理 Lane 3→逻辑 Lane 0, 4→1, 1→2, 2→3 */

/* Clock Lane 不连续模式 */
clock-noncontinuous;       /* Sensor 在 blanking 期间关闭 clock lane */
```

### 4.3 Link Frequency

```dts
/* 指定支持的 MIPI 链路频率 */
link-frequencies = /bits/ 64 <360000000>;           /* 单一频率 */
link-frequencies = /bits/ 64 <360000000 180000000>; /* 多个频率 */
```

## 5. 多 Camera 配置

### 5.1 前后双摄

```dts
/* 后摄 - 主 Camera */
&i2c4 {
    rear_camera: sensor@10 {
        compatible = "sony,imx586";
        reg = <0x10>;
        /* ... 电源、时钟、GPIO ... */
        
        port {
            rear_out: endpoint {
                remote-endpoint = <&csi0_in>;
                data-lanes = <1 2 3 4>;
            };
        };
    };
};

/* 前摄 - 副 Camera */
&i2c5 {
    front_camera: sensor@36 {
        compatible = "ovti,ov5640";
        reg = <0x36>;
        /* ... 电源、时钟、GPIO ... */
        
        port {
            front_out: endpoint {
                remote-endpoint = <&csi1_in>;
                data-lanes = <1 2>;
            };
        };
    };
};

/* CSI 端口 0 连接后摄 */
&csi2_dphy0 {
    status = "okay";
    ports {
        port@0 {
            csi0_in: endpoint {
                remote-endpoint = <&rear_out>;
                data-lanes = <1 2 3 4>;
            };
        };
    };
};

/* CSI 端口 1 连接前摄 */
&csi2_dphy1 {
    status = "okay";
    ports {
        port@0 {
            csi1_in: endpoint {
                remote-endpoint = <&front_out>;
                data-lanes = <1 2>;
            };
        };
    };
};
```

### 5.2 共用 I2C 总线的多 Camera

```dts
/* 两个 Sensor 在同一 I2C 总线上，通过 SID 引脚区分地址 */
&i2c4 {
    camera0: sensor@10 {
        compatible = "ovti,ov13b10";
        reg = <0x10>;
        /* SID 引脚拉低 → 地址 0x10 */
        /* ... */
    };
    
    camera1: sensor@36 {
        compatible = "ovti,ov13b10";
        reg = <0x36>;
        /* SID 引脚拉高 → 地址 0x36 */
        /* ... */
    };
};
```

## 6. VCM（对焦马达）配置

```dts
&i2c4 {
    /* Sensor */
    sensor@10 {
        /* ... */
        lens-focus = <&vcm>;  /* 关联 VCM */
    };
    
    /* VCM 马达 */
    vcm: vcm@0c {
        compatible = "dongwoon,dw9714";
        reg = <0x0c>;
        vcc-supply = <&cam_afvdd>;
    };
};
```

## 7. 闪光灯配置

```dts
flash: flash-led {
    compatible = "led,lm3643";
    /* ... */
};

sensor@10 {
    /* ... */
    flash-leds = <&flash>;
};
```

## 8. 常见 DTS 错误及排查

| 错误 | 现象 | 排查方法 |
|------|------|---------|
| I2C 地址错误 | probe 时 I2C 超时 | `i2cdetect` 确认实际地址 |
| remote-endpoint 不匹配 | Pipeline 建立失败 | 检查 phandle 引用 |
| data-lanes 数量错误 | MIPI 接收异常 | 对照原理图确认 Lane 数 |
| 电源 regulator 名称错误 | 电源使能失败 | `cat /sys/class/regulator/*/name` |
| GPIO 极性反了 | Sensor 无法复位 | 检查 Active High/Low |
| clock-frequency 错误 | 帧率异常 | 用示波器测量 MCLK |
| status 未设为 "okay" | 设备未启用 | 检查所有相关节点 status |
| compatible 拼写错误 | 驱动无法匹配 | `dmesg` 查看 probe 信息 |

## 9. DTS 调试技巧

```bash
# 查看编译后的设备树
dtc -I dtb -O dts /sys/firmware/fdt > /tmp/current.dts

# 检查设备树节点
ls /proc/device-tree/
ls /proc/device-tree/soc/i2c@*/

# 查看 I2C 设备
ls /sys/bus/i2c/devices/

# 查看 platform 设备
ls /sys/bus/platform/devices/

# 查看驱动匹配情况
ls /sys/bus/i2c/drivers/
cat /sys/bus/i2c/drivers/ov13b10/*/name

# 使用 DTS overlay 动态加载（如果平台支持）
dtc -I dts -O dtb camera_overlay.dts -o camera_overlay.dtbo
# 加载 overlay（方式因平台而异）
```
