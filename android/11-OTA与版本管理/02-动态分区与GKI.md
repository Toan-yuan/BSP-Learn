# 动态分区与 GKI

## 一、动态分区概述

**super 分区**  
Android 10 起广泛采用 **super** 物理分区，内部用 **LP（Logical Partition）** 划分 `system`、`vendor`、`product` 等逻辑卷。OTA 时可调整逻辑分区大小而无需重划整盘分区表，提高灵活性。

**dm-linear 与 Device Mapper**  
内核通过 **device-mapper** 将 super 上的 extent 映射为块设备（如 `dm-0`）。挂载前由 **first stage init** / **lpdump** 等解析 **metadata**，创建线性映射表。损坏或版本不匹配的 metadata 会导致无法开机，需通过 recovery 或 fastbootd 修复。

**lpmake / lpdump / lptools**  
构建系统用 **lpmake** 生成 super 镜像与 metadata；开发与救砖用 **lpdump** 查看布局，**lpflash**（或厂商工具）写入。调试动态分区问题需熟悉 **JSON** 描述与 **group** 配额概念。

## 二、分区布局与逻辑角色

典型 GSI/产品布局包括：

- **system**：AOSP 框架与系统应用主体。  
- **vendor**：SoC 与 OEM HAL、闭源驱动。  
- **product**：产品定制功能与预装（可选）。  
- **system_ext**：介于 system 与 product 之间的扩展分区（Android 11+ 常见）。  
- **odm**：设备变种差异配置。

各分区在 **VTS** 与 **兼容性矩阵** 中有接口边界；越界依赖会导致升级失败或认证不过。Treble 要求 vendor 与 system 可独立升级，动态分区进一步要求 metadata 与 **vbmeta** 链一致。

## 三、GKI 架构（Generic Kernel Image）

**通用内核**  
Google 推动 **GKI**：内核 **Image** 由 Google（或按 KMI 合同）提供统一二进制，**vendor** 通过 **可加载模块（.ko）** 扩展硬件支持，减少碎片化内核树。

**Vendor Boot**  
**vendor_boot** 分区携带 vendor 侧 ramdisk、模块加载清单等与硬件强相关部分，与 **generic boot** 分离。Fastboot 刷机时需匹配 **boot + vendor_boot**（及 init_boot 等新布局，视版本而定）。

**Vendor DLKM**  
动态可加载内核模块存放于指定分区或 **vendor_dlkm** 镜像，启动时由 init 或 modprobe 按依赖装载。需与 GKI 的 **KMI** 符号版本严格匹配，否则出现 **undefined symbol** 或运行时崩溃。

## 四、内核模块管理

OEM 应仅通过模块扩展私有驱动，避免修改 GKI 核心树导致无法接收月度安全合并。模块签名、**depmod**、**modules.load** 顺序需在构建脚本中固化。调试时可 `lsmod`、`modinfo`，但 user 构建可能限制 insmod。

## 五、GKI 兼容性与 KMI

**KMI（Kernel Module Interface）**  
规定内核导出给 vendor 模块的稳定符号子集。**Symbol list** 与白名单机制防止 vendor 依赖未承诺的内部符号。Android 发布说明中会给出各 LTS 版本的 KMI 冻结范围。

违反 KMI 会导致 GKI 升级后模块失效，表现为无法启动外设、相机/音频不可用等。SoC 厂需跟随 **Android Common Kernel** 分支与预发布测试。

## 六、实践建议

新平台立项即评估 **super** 大小预留与 **vendor_boot** 容量；ODM 项目复用 GKI 时优先对齐 **认证矩阵** 中的内核版本。问题定位可结合 `proc/version`、`sysfs` 模块列表与 **dmesg** 中的 dm 与 ext4 挂载日志。

---

*动态分区解决「空间弹性」，GKI 解决「内核碎片化」；两者叠加后，集成重点是 metadata、vbmeta 与模块符号三者的版本一致性。*
