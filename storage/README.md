# 存储技术知识库（eMMC / UFS / NVMe）

本知识库面向 **嵌入式与 Android 存储 BringUp**、**Linux 块设备栈** 与 **UFS/eMMC/NVMe 协议** 的系统化学习，覆盖从 **NAND 物理基础** 到 **主机驱动、分区、性能与稳定性** 的全链路。配套 **交互式知识图谱** 便于建立整体心智模型。

## 交互图谱

在浏览器中打开 **`storage-knowledge-map.html`**：粉色主题、四 Tab（存储全景、Linux 栈、UFS 架构、BringUp），点击节点可弹出详解。

## UFS 驱动模板

**`03-UFS/04-ufs_driver_template.c`** 提供约四百行 **Linux UFS 主机平台驱动** 教学骨架，包含 **`ufs_hba_variant_ops`**、**链路建立钩子**、**时钟与电源**、**性能（时钟缩放）通知**、**线程化中断**、**platform_driver probe/remove**；合入内核树时需对接真实 **`ufshcd.h`** 与 **`ufshcd_pltfrm`** 流程。

## 完整目录结构

```
storage/
├── README.md
├── storage-knowledge-map.html
├── 01-基础知识/
│   ├── 01-存储技术概述.md
│   ├── 02-NAND-Flash原理.md
│   └── 03-存储接口协议.md
├── 02-eMMC/
│   ├── 01-eMMC协议与架构.md
│   ├── 02-eMMC驱动框架.md
│   └── 03-eMMC分区与配置.md
├── 03-UFS/
│   ├── 01-UFS协议与架构.md
│   ├── 02-UFS驱动框架-UFSHCD.md
│   ├── 03-UFS性能特性.md
│   └── 04-ufs_driver_template.c
├── 04-NVMe/
│   ├── 01-NVMe协议与架构.md
│   ├── 02-NVMe驱动框架.md
│   └── 03-NVMe-over-Fabrics.md
├── 05-Linux块设备层/
│   ├── 01-Block层与IO调度.md
│   ├── 02-文件系统接口.md
│   └── 03-IO性能调优.md
├── 06-BringUp与调试/
│   ├── 01-存储BringUp流程.md
│   ├── 02-存储调试工具.md
│   └── 03-常见问题与解决.md
└── 07-平台参考/
    ├── 01-Qualcomm-SDHCI.md
    └── 02-UFS-Gear与Lane配置.md
```

## 推荐学习路径

| 阶段 | 目标 | 建议阅读顺序 |
|------|------|----------------|
| 入门 | 建立术语与分类 | `01-基础知识` 三篇 → 打开 **知识图谱 Tab1** |
| 移动存储 | 掌握 eMMC/UFS | `02-eMMC` → `03-UFS` → **图谱 Tab2、Tab3** |
| 高性能盘 | 理解 NVMe 与队列 | `04-NVMe` → `05-Linux块设备层` |
| 实战 | BringUp 与排障 | `06-BringUp与调试` → `07-平台参考` → **图谱 Tab4** |
| 驱动 | UFS 软件结构 | `03-UFS/02` + `04-ufs_driver_template.c` |

**实践建议**：每读完一章，用 **`fio`** 与 **`iostat`** 在目标板上做一次 **顺序/随机** 基线记录，便于后续对比调度器、文件系统或 Gear 调整带来的差异。

## 关键概念速查表

| 术语 | 一句话解释 |
|------|------------|
| **FTL** | Flash 转换层：逻辑块地址到物理 NAND 页的映射、垃圾回收与磨损均衡。 |
| **LBA** | 逻辑块地址：主机可见的线性扇区编号，经 FTL 映射到物理介质。 |
| **eMMC** | 集成控制器的 NAND 封装，**MMC 并行总线**，典型 **mmcblk** 设备节点。 |
| **UFS** | **UniPro + M-PHY** 上的 **SCSI 语义** 存储，**UTP** 传命令，块设备常为 **sdX**。 |
| **NVMe** | 基于 **PCIe** 的寄存器与 **SQ/CQ 队列对**，高并发、低延迟。 |
| **UFSHCD** | Linux **UFS 主机控制器驱动** 核心，与 **SCSI 子系统** 衔接。 |
| **LU / LUN** | UFS 内 **逻辑单元**，划分 **Boot、User、RPMB** 等地址空间。 |
| **RPMB** | **防重放** 鉴权分区，用于安全存储，不可当普通分区挂载。 |
| **Gear** | **M-PHY** 速率档；**Lane** 为差分对数量，影响总带宽上限。 |
| **blk-mq** | 现代 **块层多队列** 框架，映射 CPU 队列到硬件队列。 |
| **I/O Scheduler** | **mq-deadline / bfq / none** 等，影响合并与延迟特性。 |
| **NVMe-oF** | **NVMe over Fabrics**，通过网络扩展 NVMe 语义。 |
| **GPT** | **GUID 分区表**，替代 MBR，支持大磁盘与多分区。 |
| **dm-verity** | 只读块设备的 **哈希校验**，常用于 **Android verified boot**。 |

---

*文档与模板仅供学习参考；生产环境请以器件手册、内核主线实现与安全规范为准。*
