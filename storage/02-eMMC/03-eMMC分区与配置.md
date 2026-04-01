# eMMC 分区与配置

## 概述

**eMMC** 上 **操作系统可见分区** 通常由 **GPT** 或 **Android 稀疏镜像** 在 **User Area** 内划分；同时存在 **硬件分区（Boot/RPMB/GPP）** 与 **软件分区（mmcblk0pX）** 两个层次。量产与 OTA 流程要求 **分区表**、**AB 槽位**、**metadata** 与 **bootloader 寻址** 一致。本章说明 **常用布局**、**工具链** 与 **与 dynamic partition** 的关系。

## 核心概念

**User Area GPT**：主存储上的 **EFI GPT** 包含 **分区条目** 与 **备份头**。**fastboot**、**edl**、**QFIL** 等工具按 **镜像名** 烧录到 **指定 lun/分区**。注意 **对齐** 与 **sparse** 格式对 **烧录工具** 的要求。

**Boot 分区**：**mmcblk0boot0/1** 对应 **BP1/BP2**，容量小、用于 **preloader/secondary bootloader**。通过 **mmc-utils** 或 **内核接口** 切换 **分区使能** 与 **写保护**。

**RPMB**：需 **密钥与计数器** 协议，**不能** 直接 **`mkfs`**。访问通常经 **TEE** 或 **厂商库**。

**Android super**：**动态分区** 将 **system/vendor/product** 等映射到 **`/dev/block/by-name/super`** 上的 **logical partition**，与 **eMMC 物理分区表** 并存，需理解 **LPMetadata**。

## 架构图（ASCII）

```
 eMMC User Area (mmcblk0)
 +--------------------------------------------------+
 | GPT | boot_a | vendor_a | userdata | super | ... |
 +--------------------------------------------------+

 eMMC HW partitions (示例)
 +----------+----------+----------+
 | boot0    | boot1    | RPMB     |
 +----------+----------+----------+
```

## 代码示例（parted 脚本片段）

```bash
# 交互式：创建 GPT（示意，设备名请替换）
sudo parted /dev/mmcblk0 mklabel gpt
sudo parted /dev/mmcblk0 mkpart boot ext4 1MiB 129MiB
```

## 命令示例

```bash
# 列出分区
sudo parted /dev/mmcblk0 print

# sgdisk 备份分区表
sgdisk --backup=mmc0-gpt.bin /dev/mmcblk0

# 查看 by-name（Android 常见）
ls -l /dev/block/by-name/
```

## 实用技巧

- **分区表双备份**：量产线保存 **GPT 镜像**，现场 **损坏分区头** 时可恢复。
- **uuid 与 fstab**：**init** 阶段 **挂载** 依赖 **PARTUUID**；**复制分区** 后需 **重新随机化 GUID** 避免冲突。
- **resize 与文件系统**：**f2fs/ext4 resize** 前确认 **分区末尾** 未被 **后续分区占用**。

## A/B 槽与 metadata

**A/B OTA** 场景下，**boot_a/boot_b**、**system_a/system_b** 等分区成对出现，**metadata 分区** 记录 **当前槽位** 与 **合并状态**。**misc** 或 **bootctrl** 相关实现因 **厂商引导** 而异。修改分区表时，若 **截断 super 或 metadata**，会导致 **无法进入 recovery** 或 **OTA 失败**。建议在 **分区规划表** 中标注：**是否被 fastboot flashall 脚本引用**、**是否与 dynamic partition 冲突**。

## 厂商镜像与稀疏格式

**Android** 常见 **sparse 镜像**（**simg**），烧录工具会 **按 chunk 还原**。**ext4 raw 镜像** 直接写入时需 **长度对齐**。工站脚本应校验 **镜像哈希** 与 **目标分区大小**，避免 **写穿到相邻分区**。对于 **userdata** 首刷，有些项目采用 **空分区 + 首次启动格式化** 以缩短 **产线时间**。

## 小结

**eMMC 分区** 是 **硬件分区 + GPT + Android 逻辑分区** 的叠加。BringUp 时先确认 **`mmcblk`** 拓扑，再对齐 **烧录包** 与 **启动链**，可减少 **无法开机** 类问题。
