# Fastboot 与 EDL 模式

## 1. Fastboot 模式的角色

**Fastboot** 是运行在 **Bootloader（ABL）** 内的 **USB 刷机协议**，不依赖 Android 用户空间。工程师用它 **烧写 boot、vbmeta、dtbo、super 子镜像**，OEM 用它 **产线配置与校准数据写入**。与 **recovery** 不同，Fastboot 直接操作 **GPT 分区**（或 **fastbootd** 下的 **逻辑分区**）。

进入方式因机型而异：**音量下+电源**、**adb reboot bootloader**、部分工程机 **adb reboot fastboot**（进入 **fastbootd**，用户空间守护进程配合 **动态分区**）。PC 端需 **Google USB 驱动 / WinUSB / Linux udev 规则**。

验证连接：

```bash
fastboot devices
```

无设备时更换 **数据线、USB2 口**，Windows 下检查 **设备管理器** 中驱动是否正常。

---

## 2. 常用 Fastboot 命令详解

```bash
fastboot getvar all 2>&1 | tee vars.txt
fastboot flash boot boot.img
fastboot flash init_boot init_boot.img
fastboot flash vendor_boot vendor_boot.img
fastboot flash dtbo dtbo.img
fastboot flash vbmeta vbmeta.img
fastboot erase userdata
fastboot reboot
fastboot reboot recovery
```

**解锁 bootloader**（会清除数据）：

```bash
fastboot flashing unlock
```

**动态分区** 机型可先 `fastboot reboot fastboot` 进入 **fastbootd** 再刷 **system/vendor** 等逻辑分区。

---

## 3. EDL（Emergency Download）与 9008

**EDL** 下 SoC **ROM** 枚举 **USB**，常见为 **Qualcomm HS-USB QDLoader 9008**。用于 **XBL 损坏、无法进 Fastboot** 的救砖。进入：**Test Point 短接**、`adb reboot edl`、部分 **`fastboot oem edl`**。使用 **QFIL/QPST** 与 **高通 USB 驱动**；勿使用不明 **programmer** 与 XML。

---

## 4. Sahara 与 Firehose 协议细节

PC 端工具与芯片 **ROM** 首先建立 **Sahara** 会话：**主机发送 hello，设备应答芯片 ID**，随后 **主机流式上传 programmer**。该 **programmer** 是与 **MSM ID、OEM ID、PK Hash** 匹配的 **.mbn**，在 **片上 SRAM/DRAM 初始区** 执行后，枚举为 **Bulk 管道** 进入 **Firehose**。

**Firehose XML** 常用标签包括 **`program`（写扇区）**、**`read`（读回校验）**、**`erase`**、**`configure`**（设定 **MaxPayloadSizeToTargetInBytes** 等）。**`physical_partition_number`** 对应 **UFS LUN**；**eMMC** 多为 **0**。**扇区大小** 常见 **4096**，需与 **存储几何** 一致，否则 **偏移错位** 导致 **下一分区被覆盖**。

示例（格式说明用，**start_sector 不可照抄**）：

```xml
<?xml version="1.0" ?>
<data>
  <program SECTOR_SIZE_IN_BYTES="4096" file_sector_offset="0"
           filename="xbl_s.melf" label="xbl" num_partition_sectors="1024"
           physical_partition_number="0" start_sector="2048"/>
</data>
```

**patch0.xml** 用于 **回填 GPT 条目、修正 CRC**，与 **rawprogram** 成对使用。**Sahara 握手失败** 时，优先 **核对 loader 与芯片丝印 SKU**、**关闭 USB 选择性暂停**、**缩短 USB 走线（硬件同事配合）**。

---

## 5. GPT 分区、A/B 槽与基带镜像

高通 Android 设备的 **GUID 分区表** 除 **标准 EFI 分区** 外，含大量 **高通自定义分区**。**boot / init_boot / vendor_boot** 与 **GKI** 拆分相关；**super** 承载 **system/vendor/product** 逻辑分区；**modem 相关** 分区（命名随项目）存放 **协议栈镜像与 NV**。

**A/B 更新** 下，**metadata** 记录 **当前槽** 与 **合并状态**。仅刷 **boot_a** 而 **modem 在 _b** 仍旧，可能出现 **版本不匹配** 或 **QMI 异常**。开发中建议 **`fastboot getvar current-slot`**（若支持）并 **成组刷写** 同一 BSP 版本的全套镜像。

---

## 6. 安全启动、AVB 与防回滚（深入）

**AVB 2.0** 在 **vbmeta** 中链接 **boot、dtbo、kernel、system** 等描述符。**chaining** 允许多个 **vbmeta** 分区串联。解锁后部分设备显示 **橙色警告**，属预期现象。**dm-verity** 与 **fstab** 中 **verify** 标志配合，**禁用校验** 需同步改 **内核 cmdline 与 vbmeta**，否则 **first stage init 挂载失败**。

**Anti-Rollback** 由 **eFuse/QFPROM** 记录 **最低接受版本**；写入 **低于阈值** 的 **XBL/Modem** 会被 **硬件拒绝**。售后 **降级修复** 前必须 **对照发布说明** 中的 **AR 版本**，避免 **不可逆砖**。

```bash
fastboot getvar all 2>&1 | findstr /i slot
```

（Linux 可用 `grep -i slot`。）

---

## 7. 常见错误排查（扩展）

| 现象 | 处理 |
|------|------|
| writing 'system' FAILED | 进入 **fastbootd**；确认 **super** 空间；检查 **动态分区映射** |
| remote: 'unknown command' | **ABL 版本过旧** 或 **OEM 裁剪命令集** |
| vbmeta: verification failed | **同步刷 vbmeta** 或 **临时禁用校验**（仅调试） |
| EDL 9008 一闪即逝 | **电池电量、VBUS 跌落、TestPoint 接触** |
| 刷机后 Wi‑Fi MAC 变 | **persist/BT WiFi NV** 未恢复或 **错误 erase** |

**刷机前备份** 建议包含：**persist、modemst1/2、fsg、efs 类分区**（名称以 **GPT** 为准），并 **文本记录** `getprop ro.build.fingerprint` 与 **基带版本**。

---

## 8. fastbootd、快照与逻辑分区

**Userspace Fastboot** 依赖 **已启动内核** 与 **dm-linear/dm-verity 设备**。典型交互：**`fastboot reboot fastboot`** → 主机侧出现 **“fastbootd”** 提示 → 执行 **`fastboot flash system system.img`**。**snapshot 更新** 期间 **禁止断电**；若 **合并失败**，部分版本提供 **`fastboot snapshot-update cancel`** 或 **恢复出厂** 路径，以 **`fastboot --help`** 与 **设备文档** 为准。

**resize 逻辑分区**（若实现）用于 **厂内 super 空间重整**，消费端慎用。

---

## 9. 量产工具与流程小结

量产线 **QFIL** 加载 **prog_firehose_*.mbn** 与 **rawprogram/patch XML**，扫码绑定 **IMEI** 后写入 **校准与标识**。**QPST** 多用于 **Diag 口参数读写**。售后 **卡刷包** 走 **Recovery/update_engine**，**不能** 直接当作 **Firehose 扁平包** 使用。

**Fastboot** 服务 **开发与分区级调试**；**EDL** 服务 **Bootloader 级救砖**。

---

## 10. OEM 扩展命令与脚本化刷机

部分厂商实现 **`fastboot oem` 子命令**（**写号、写校准、切换工厂模式**），**无统一标准**，需查阅 **OEM 发布文档**。脚本化刷机可用 **bash 循环调用 `fastboot flash`**，注意 **`set -e` 与每步返回值**；**Windows** 可用 **PowerShell** 或 **厂商套件**。

**高通 CRAT/工具链**（名称随包而异）有时提供 **批量端口检测**，产线需处理 **多设备串口冲突**。开发机建议 **单口单设备**，避免 **误选 COM 号写错机台**。

---

## 11. Windows 主机环境注意事项

**驱动**：安装 **Google USB Driver** 或 **OEM 联合驱动**；EDL 需 **Qualcomm QDLoader**。**端口占用**：关闭 **手机助手、厂商套件** 的 **后台抢占**。**路径**：脚本中 **避免中文路径** 导致 **fastboot 找不到镜像**。**权限**：必要时 **管理员运行 PowerShell**。**杀毒软件**：可能拦截 **fastboot.exe** 写 USB，需 **临时排除**。

**Linux**：配置 **udev 规则** 将设备节点权限赋予 **plugdev** 用户组，避免 **permission denied**。

---

## 12. 小结与下一篇

**日志与追溯**：建议对每次 **产线烧录** 记录 **XML 版本、programmer 哈希、操作员工号、设备序列号**，便于 **批量问题召回**。**研发刷机** 在 **沟通群** 中附带 **`fastboot getvar all` 脱敏片段**（去除序列号）可显著减少 **“你刷的包不对”** 的往返。

**UFS 健康**：频繁 **全擦** 影响 **闪存寿命**；测试机 **优先使用 userdata 格式化** 而非 **反复 rawprogram 全盘**（视测试目的而定）。**加密设备** 刷机后 **首次开机耗时长** 属正常现象。

**团队规范**：建议在 **Wiki** 固定一页 **“受支持刷机包列表”**，含 **哈希、适用机型、最低 bootloader 版本**；禁止 **口头传 zip**。**新人上手**：先练习 **只读命令** `getvar`、`oem device-info`（若有），再 **练习 flash 单分区**，最后 **全量线刷**。

---

## 13. 附录：刷机作业检查表（文字版）

**作业前**：确认 **驱动正确**、**镜像哈希与发布单一致**、**电量充足**、**已备份不可替代分区**。**作业中**：**逐条阅读回显**、**禁止混用项目编程器**。**作业后**：**静置观察重启**、**核对基带与无线局域网地址**、**登记镜像版本**。**应急**：**中途断电勿乱试**，优先 **紧急下载模式** 恢复 **分区表与引导链**。

---

## 14. 附录：企业批量部署与教育场景

**企业环境** 可能对 **通用串行总线** 实施 **组策略封锁**，需 **白名单驱动** 或 **专用终端**。**虚拟机直通** 注意 **独占物理口**。**高校实验室** 使用 **工程机与脱敏包**，避免 **学生操作私人手机引发保修纠纷**。

**供应链安全**：刷机包应从 **内部制品库或签名官网** 获取，**禁止** 使用论坛匿名网盘资源，防止 **供应链投毒**。**哈希校验** 使用 **安全算法** 并在 **离线环境** 核对，避免 **中间人篡改**。

**长期维护机型**：对已停更项目，保留 **最后已知良好线刷包** 与 **对应编程器文件** 至少 **五年**，满足 **售后法定期限**。**备件机** 应 **定期上电自检**，防止 **电池过放鼓包**。

**多机并行**：产线 **多台电脑同时烧录** 时，**贴物理标签区分串口线**，**脚本日志写入带主机名路径**，避免 **串台写号**。**静电防护**：**冬季干燥环境** 烧录前 **佩戴腕带**，降低 **端口击穿风险**。

**固件完整性**：下载线刷包后 **务必校验数字摘要**，**解压目录** 避免 **中文与空格**，部分 **旧版工具** 对 **路径长度** 敏感。**笔记本** 烧录时 **接电源适配器**，防止 **电池低电量导致写入中断**。**机房** 使用 **不间断电源**，防止 **市电闪断** 造成 **整批设备半砖**。

**操作纪律**：**禁止** 在 **烧录窗口期** 插拔 **相邻工位** 的 **通用串行总线集线器**，防止 **总线复位波及**。

**读回校验**：关键分区写入后 **若工具支持读回比对**，应 **抽样执行**，防止 **坏块或接触不良导致静默错误**。**首次量产** 建议 **百分之百校验**，稳定后 **按比例抽检**。

**维修站**：备 **通用紧急下载线** 与 **防静电台垫**，**操作员持证上岗**，**记录每次写入的镜像版本与原因**，满足 **质量追溯**。**客户机** 送修前 **提醒备份个人数据**，**避免纠纷**。**返修机** 与 **新机** 共用脚本时 **注意机型前缀**，**禁止套用错误分区表**。**二次维修** 更应 **核对主板丝印与存储容量**。

下一篇《设备树与板级配置》说明 **设备树二进制与叠加层** 如何与 **刷入的启动与厂商启动镜像** 配套生效；理解 **分区表与叠加层索引** 后，可解释 **同包不同机型的显示差异** 等现象。
