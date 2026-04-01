# Block 层与 I/O 调度

## 概述

Linux **块设备子系统** 连接 **文件系统** 与 **存储驱动**。**bio** 表示 **块 IO 请求**；**gendisk** 与 **request_queue** 描述 **磁盘与队列属性**。**blk-mq（multi-queue）** 是现代内核默认路径，将 **软件队列** 与 **硬件队列** 映射，提高 **多核** 下的 **并行提交能力**。**I/O 调度器** 在 **合并、排序、延迟目标** 之间权衡，对 **UFS/NVMe** 与 **eMMC** 的默认选择可能不同。

## 核心概念

**bio**：包含 **扇区范围**、**BIO 向量**、**标志**（**`REQ_OP_READ`** 等）。**文件系统** 通过 **`submit_bio`** 提交。

**request_queue**：维护 **IO 调度** 与 **派发规则**。**`limits`** 描述 **最大段大小**、**对齐**、**物理块大小** 等；影响 **合并** 是否可行。

**blk-mq tagset**：**`blk_mq_alloc_tag_set`** 分配 **tag 集合**，配置 **队列深度**、**回调（queue_rq/complete）**。**驱动** 在 **`queue_rq`** 将 **request** 转为 **DMA 描述符**。

**I/O Scheduler**：**`mq-deadline`** 提供 **读写期限**；**`bfq`** 侧重 **公平与延迟**；**`none`** 接近 **直通**。**NVMe** 常用 **`none`** 或 **`mq-deadline`**，视 **内核默认** 与 **产品策略**。

**PM QoS / WBT**：**写回节流（WBT）** 等机制在 **块层** 限制 **脏页** 压力，间接影响 **存储突发**。

## 架构图（ASCII）

```
 submit_bio()
      |
      v
 +-----+------+
 | 文件系统层  |
 +-----+------+
      |
      v
 +-----+------+      +----------------+
 | 通用块层    |----->| blk-mq 软件队列 |
 +-----+------+      +--------+-------+
                            |
                            v
                     +------+-------+
                     | 硬件队列映射  |
                     +------+-------+
                            |
                            v
                     +------+-------+
                     | 驱动 queue_rq |
                     +--------------+
```

## 代码示例（查看调度器）

```bash
cat /sys/block/sda/queue/scheduler
echo none | sudo tee /sys/block/sda/queue/scheduler
```

## 命令示例

```bash
# 队列深度与 nr_requests
cat /sys/block/sda/queue/nr_requests

# blktrace
sudo blktrace -d /dev/sda -o - | blkparse -i -
```

## 实用技巧

- **单变量原则**：改 **scheduler** 时固定 **fio 参数**，避免 **同时改文件系统挂载选项**。
- **观察 merge**：**`/sys/block/*/stat`** 中 **合并计数** 反映 **调度效果**。
- **zram/loop**：同样是 **块设备**，但 **queue limits** 与 **真实闪存** 差异大，**对比测试** 需注明 **设备类型**。

## 与上层系统的耦合

**Page Cache 回写** 会在 **块层** 形成 **突发写峰**；**虚拟机/容器** 叠加 **多层块设备**（**loop、dm**）时，**调度器** 设置在 **哪一层生效** 需要逐一确认。**Android** 上 **zram swap** 与 **userdata** 可能在 **不同队列** 上呈现 **不同的 scheduler 默认值**。

## 小结

**Block 层 + blk-mq** 决定 **请求如何进入驱动**。**I/O 调度** 是 **延迟与吞吐** 的旋钮之一，应与 **存储协议能力**（**NVMe 深队列** vs **eMMC 单通道**）匹配使用。
