# Hibernate 与快速启动

## 概述

**Hibernate（休眠到磁盘）** 将 **内存镜像** 写入 **swap** 分区或文件，随后 **关机**；上电后 **bootloader** 或 **内核早期路径** 读回镜像并 **jump** 到 **原运行态**，实现 **近似零待机功耗**。其实现依赖 **swsusp**/**user space hibernation**、**resume** 与 **存储驱动** 的协同，对 **DMA**、**加密磁盘**、**安全启动** 有更复杂要求。**快速启动（Fast Boot）** 在移动端常指 **Snapshot Boot**、**厂商优化冷启动** 或 **Windows 式 hybrid sleep**，与上游 **hibernate** 概念部分重叠但实现各异。

嵌入式 Android 设备更多使用 **S2RAM** 与 **深度 Doze**，**hibernate** 较少默认开启；笔记本与 **Linux PC** 场景更常见。理解 **镜像一致性**、**驱动 resume** 顺序与 **固件** 角色，有助于评估是否在产品中启用 **disk suspend**。

## 核心概念

- **Image header**：描述 **内核版本**、**页表**、**校验** 等元数据，不匹配会 **拒绝恢复**。
- **Atomic restore**：恢复阶段 **中断关闭**、**单核** 执行，驱动需容忍 **非常规** 环境。
- **Encrypted swap**：**dm-crypt** 与 **hibernate** 组合需遵循发行版文档，密钥与 **initramfs** 衔接是关键。
- **Secure Boot**：**resume kernel** 必须与 **休眠时** 一致或通过 **签名链** 允许。
- **Fast startup 变体**：**保留内存** + **部分外设 re-init** 的 **快照** 与完整 **hibernate** 不同。

## 代码示例（用户态触发示意）

```bash
# 需配置 resume=/dev/XXX 与 swap 足够大
echo disk > /sys/power/state
```

内核配置通常需要 **CONFIG_HIBERNATION**；**Android** 常见 **defconfig** 关闭。

## 命令示例

```bash
# 检查是否支持
cat /sys/power/state   # 含 disk

# 查看 resume 参数（cmdline）
cat /proc/cmdline | tr ' ' '\n' | grep resume

# 估算镜像大小（与 RAM 使用相关）
free -h
```

## 架构图（ASCII）

```
 Running kernel
       |
       v
 +-------------+     write      +--------+
 | snapshot    | ------------> |  Swap  |
 +-------------+                +--------+
       |
       v
   power off
       |
       v
 Bootloader / early kernel
       |
       v
 +-------------+     read       +--------+
 | restore     | <------------  |  Swap  |
 +-------------+                +--------+
       |
       v
 Resume to userland
```

## 实用技巧

1. **先小内存验证**：在 **VM** 上开启 **hibernate** 全流程，再移植 **实体机**。
2. **驱动黑名单**：**已知 resume bug** 的模块可先 **rmmod** 再休眠试验。
3. **NVMe/USB**：外置盘 **resume** 风险高，优先 **内置 eMMC/UFS** 方案。
4. **与 STR 对比**：**hibernate** **唤醒慢**、**写入 wear**；**S2RAM** **漏电** 但 **恢复快**。

下一章 **《Thermal 管理》** 说明温度约束如何改变 **可用休眠深度** 与 **性能策略**（例如高温禁止充电或限频）。
