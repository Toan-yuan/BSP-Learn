# BSP 与代码结构

## 1. 高通 BSP 整体结构（QSSI + Vendor）

高通 Android BSP 在工程上通常拆为三层认知模型：**QSSI（Qualcomm Single System Image）**、**Vendor/OEM 定制树**、**Kernel（含 GKI 与 vendor 模块）**。

**QSSI** 侧重 **system 镜像** 的通用化：同一 `system.img` 或极小差异可覆盖多款机型，便于谷歌安全补丁合入与版本节奏统一。树内常见 **frameworks、packages、部分硬件无关服务**，但 **不包含** 具体 SoC 的闭源 HAL 与固件。

**Vendor 侧** 承载 **高通专有与项目专有** 内容：`vendor/qcom/proprietary` 下的 **相机、显示、多媒体、连接、指纹** 等二进制；`device/qcom` 或 OEM `device/<vendor>` 下的 **分区表、init.rc、产品 makefile**；以及 **bootloader、TrustZone、Modem NVM** 等发布包中的镜像。

**Kernel**：传统为 **msm-5.x / msm-6.x** 长期分支；**GKI** 普及后，**boot.img 中的内核 ABI 更稳定**，大量驱动以 **`.ko` 形式** 进入 **vendor_boot 或 vendor_dlkm**，通过 **modprobe** 在 init 阶段加载。BSP 工程师需同时阅读 **kernel 源码** 与 **vendor_dlkm 仓库** 才能定位某外设驱动的完整实现。

三者关系可记为：**QSSI 回答“Android 通用策略”**，**Vendor 回答“这颗芯片这台机器怎么跑起来”**，**Kernel 回答“操作系统如何看见硬件”**。

---

## 2. 代码获取（CLO、repo、manifest）

历史开源入口为 **Code Aurora Forum（CLO）**，现多迁移至 **Chipcode / Linaro CLO / 客户门户**；实际 **manifest URL、分支名、标签** 以高通当期发布说明为准。通用工具为 Google **repo**，在 Python3 环境下安装后：

```bash
mkdir -p ~/qcom-bsp && cd ~/qcom-bsp
repo init -u <manifest-git-url> -b <release-branch> -m default.xml
repo sync -c -j$(nproc) --no-tags --fetch-submodules=no
```

**manifest** 是 XML，列出数百个 `project`：每个含 `name`（远端路径）、`path`（本地路径）、`revision`（commit 或分支）。**`-m`** 可切换不同组合，例如仅内核、仅 QSSI、或厂商合并 manifest。

常用维护命令：

```bash
repo status
repo forall -c 'git log -1 --oneline'
repo sync -j8
repo start my-topic --all
```

若同步失败，优先检查 **网络代理、磁盘空间、浅克隆深度**；大仓可配合 `repo sync --fail-fast` 定位失败项目。

---

## 3. 源码目录结构（典型）

同步后的顶层常见目录与职责如下表（名称随版本略有出入）：

| 路径 | 说明 |
|------|------|
| `kernel/msm-*` 或 `kernel_platform/` | Linux 内核与构建脚本 |
| `device/qcom` | 高通参考板型、分区、内核 defconfig 引用 |
| `vendor/qcom/proprietary` | 闭源 HAL、守护进程、预编译库 |
| `hardware/qcom` | 可开源的硬件抽象实现 |
| `bootable/bootloader/edk2` | UEFI/XBL/ABL 相关（依集成方式） |
| `prebuilts/` | 交叉编译器、clang、JDK 等 |

内核子路径重点：

```
arch/arm64/boot/dts/qcom/     # 设备树
drivers/soc/qcom/             # SMEM、SMP2P、SSR 等
drivers/clk/qcom/             # GCC、RPMh 时钟
drivers/pinctrl/qcom/         # TLMM 等
drivers/ufs/                  # 存储（含 host 控制器绑定）
```

从 **issue** 反查时，先在 DTS 找 **compatible**，再 `grep -R` 驱动目录。

---

## 4. 内核代码组织要点

**设备树** 是驱动与硬件的契约：`qcom,` 属性与 **SoC dtsi** 中的 **保留内存、电源域、时钟控制器** 必须一致。**probe 延迟（deferred probe）** 多因 **regulator、clk、pinctrl** 未就绪，需在启动日志中搜 `deferred`。

**SoC 驱动**（`drivers/soc/qcom/`）提供 **IPC、SSR、重启通知** 等基础设施；**Modem、DSP** 用户态服务依赖其初始化顺序。

**时钟子系统**：DTS 里 `assigned-clocks`、`assigned-clock-rates` 在 **early init** 生效；驱动 `clk_get` 失败时检查 **父时钟是否 gated** 与 **RPMh 投票**。

---

## 5. 编译系统（Make、Ninja、Soong）

Android 侧以 **Soong（Android.bp）** 为主、**Android.mk** 为辅。全量编译入口：

```bash
source build/envsetup.sh
lunch <product>-userdebug
m -j$(nproc)
```

单编镜像示例：

```bash
m bootimage
m vendorimage
m dtboimage
m vbmetaimage
```

内核单独构建（示例命令，具体 `BUILD_CONFIG` 以树内文档为准）：

```bash
cd kernel/msm-5.10
BUILD_CONFIG=common/build.config.msm.lahaina ./build/build.sh
```

**Android.bp** 声明模块依赖；遗留 **Android.mk** 仍大量存在于 vendor 树。部分实验分支引入 **Bazel**，需阅读该分支 **README**。

---

## 6. 镜像结构与刷写对应

| 产物 | 内容要点 |
|------|----------|
| boot.img | Kernel + 通用 ramdisk（GKI 场景较固定） |
| vendor_boot.img | Vendor ramdisk、部分 fstab/recovery 逻辑 |
| dtbo.img | 多 overlay，bootloader 按板型选择 |
| vbmeta*.img | AVB 描述符链 |
| super.img | logical partition 的物理容器 |
| vendor_dlkm.img | 可加载内核模块镜像（若启用） |

解包 **boot.img**（需主机工具）：

```bash
unpack_bootimg --boot_img ./boot.img --out ./out_boot
```

---

## 7. OTA 与 AB 分区、动态分区

**A/B 更新** 使用两套槽位，OTA 写入非活动槽，重启切换；**merge** 阶段需处理失败回滚。**动态分区** 下 `system`、`vendor` 等为 **logical**，由 `dm-linear` 映射到 **super** 内 extent，工厂与售后工具需使用 **lpmake、lpdump** 与 **fastbootd** 配合。

```bash
lpdump super.img | head
```

高通 OTA **payload** 由 **update_engine** 消费；定制 OTA 必须匹配 **防回滚版本** 与 **签名密钥**。

---

## 8. 产品定义与 lunch 目标

**lunch** 列表中的 **product** 决定 **`BOARD`、分区布局、内核 defconfig、特性宏**。同一 SoC 可有 **qssi 与 vendor 组合编译** 流程：先编 **system**，再编 **vendorimage**，或采用 **合并 lunch 目标**。错误选择会导致 **分区表与真机不一致** 或 **缺少闭源预编译**。团队应文档化 **`device/<vendor>/<product>/AndroidProducts.mk`** 中的产品名与 **OTA 类型（A-only / AB）**。

---

## 9. 常用编译与调试命令小结

```bash
# 仅编 DTB（视内核 Makefile）
make -C kernel/msm-xxx arch/arm64/boot/dts/qcom/<board>.dtb

# adb 侧确认 slot 与指纹
adb shell getprop ro.boot.slot_suffix
adb shell getprop ro.build.fingerprint

# 查看已加载模块
adb shell lsmod
```

BSP 新人建议：**先能完整编出一版 userdebug 并开机进系统**，再深入单模块。

---

## 10. 编译排错与依赖典型场景

**Soong 报错 “missing dependency”**：检查 **Android.bp** 的 **`shared_libs`、`header_libs`** 是否声明完整；**vendor 闭源头文件** 是否在 **`export_include_dirs`** 可见。

**内核 `MODULE_IMPORT_NS` 失败（GKI）**：说明 **vendor 模块** 使用了 **未导出的内核符号**；需 **改用稳定 KMI 接口** 或 **将代码移入可接受的封装层**（以高通 GKI 文档为准）。

**分区镜像过大无法生成**：检查 **`BOARD_SUPER_PARTITION_SIZE`** 与 **动态分区 JSON**；**ODM 臃肿** 时考虑 **拆分 product 特性** 或 **压缩资源**。

**多用户并行编译冲突**：统一 **`OUT_DIR`** 或使用 **ccache**；避免 **同一工作树** 被 **不同 lunch 目标** 交替污染，必要时 **`m installclean`**。

---

## 11. 与持续集成（CI）的结合建议

产线或 CI 上建议固定 **`repo manifest -r -o pinned.xml`** 记录 **可复现修订**；构建机缓存 **`~/.repo`、`prebuilts`**；对 **boot/vendor_boot** 做 **AVB 校验脚本** 防 **错包下发**。发布说明中 **并列给出**：**SoC 代号、LA 版本、安全补丁日期、Modem 版本、相机固件版本**。

---

## 12. 与 AOSP 上游的交界与合规

**Framework 补丁** 应尽量 **先提交 AOSP 或 QSSI 公共分支**，再 **cherry-pick 到厂商分支**，降低后续 **大版本合并成本**。**Vendor 闭源二进制** 的 **许可证**（**BSD、高通专有、第三方传感器库**）需在 **发布清单** 中可追溯；**GPL 内核模块** 与 **用户态** 的 **链接边界** 需法务与工程共同确认。

**SELinux neverallow** 与 **Google CTS/VTS** 约束下，**直接修改 system 分区策略** 可能 **无法过认证**；常见做法是把 **设备特有权限** 放在 **vendor_sepolicy** 并 **最小化权限集**。

---

## 13. 预编译与二进制交付包管理

量产 BSP 常附带 **Wi‑Fi、蓝牙、相机、GPU、Modem** 等 **预编译包**，通过 **脚本解压到 vendor**。**版本哈希** 应写入 **manifest 或 README**，避免 **“同一标签、不同二进制”** 造成的 **不可复现缺陷**。建议 CI 对 **关键 .so / .ko** 做 **SHA256 清单校验**。

---

## 14. 日常开发工作流示例

**修内核驱动**：`git format-patch` 导出补丁 → **自测 `adb shell lsmod` / 压力测试** → **提交 Gerrit** 并 **关联 bug ID**。**改 DTS**：**本地 dtc** → **刷 dtbo** → **拍照留存 `/proc/device-tree` 关键节点**。**改 HAL**：**mmma 单编** → **推包到设备** → **logcat 与 systrace** 验证。**发版前**：**跑一遍 CTS 子集（若适用）**、**核对符号未剥离的崩溃栈**、**确认 Modem/相机固件版本矩阵与发布说明一致**。

**主机磁盘规划**：**ccache** 建议 **100GB 以上**；**out/** 与 **kernel/out** 分开挂载 **SSD** 分区可显著缩短 **增量编译**。**Docker 编译** 时注意 **uid/gid 映射** 与 **符号链接**，部分 **prebuilts** 对 **大小写敏感文件系统** 有要求（**避免在 FAT/exFAT 上同步源码**）。

**环境变量**：`export ANDROID_CCACHE_DIR`、`export CCACHE_MAXSIZE` 等按团队规范写入 **`~/.bashrc`**；**Python 虚拟环境** 不要覆盖 **系统 repo 依赖**，防止 **`repo sync` 异常**。

**权限与密钥**：**签名 boot/vbmeta** 的 **私钥**、**发布 keystore**、**Modem 校准授权工具** 应 **分角色保管**；**CI 机器** 使用 **只读挂载的密钥容器**，避免 **整树拷贝泄露**。**开源合规**：对 **内核 MODULE_LICENSE**、**用户态 SO 的 NOTICE** 做 **自动化扫描**，防止 **违规拼接许可证**。

---

## 15. 附录：多仓库协作与代码评审要点

典型高通安卓工程包含 **数百个 Git 仓库**，**接口变更**（如 **硬件抽象层头文件**、**内核用户空间接口**）往往 **牵一发而动全身**。评审补丁时除 **功能正确性** 外，应检查 **是否同步更新** 所有 **依赖仓**、**是否在清单中锁定修订**、**是否补充构建依赖说明**。**大文件二进制** 变更需 **双人复核** 与 **病毒扫描**。**分支策略** 建议 **长期维护一条稳定集成分支**，特性开发使用 **短生命周期主题分支**，合并前 **强制跑冒烟编译与开机测试**。

**知识传承**：新人入职第一周完成 **本地全量同步与一次完整编译**，第二周 **跟线一次刷机救砖演练**，第三周 **独立修改设备树并验证外设**。把 **踩坑记录** 沉淀为 **可搜索的标题**（如 **“分区表合并失败之 super 空间不足”**），避免 **重复劳动**。

**夜间编译**：大规模并行任务可安排在 **非高峰时段**，配合 **电价与机房散热**；失败任务 **自动邮件通知** 附带 **最后两百行日志** 与 **失败模块名**。**编译缓存预热**：新同事入职首日可触发一次 **全量编译** 填充缓存，后续 **增量** 明显提速，可缩短 **联调等待**。

下一篇《子系统与 IPC 通信》说明各镜像运行后 **应用处理器与数字信号处理器及调制解调器** 如何对话。
