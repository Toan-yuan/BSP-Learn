# ADB 高级用法

## 一、ADB 架构概览

Android Debug Bridge（ADB）采用经典的三段式架构，将「开发机上的命令」与「设备上的守护进程」解耦，便于跨平台调试与自动化。

**ADB Client（客户端）**  
主机上的 `adb` 可执行文件：解析子命令、组包，经本机 Server 转发；多设备时用序列号区分。

**ADB Server（服务端）**  
本机守护进程，默认监听 **5037**，维护设备表与 USB/TCP 会话；首次执行 `adb` 时常由 Client 自动拉起。

**ADBD（设备端守护进程）**  
设备侧守护，权限随版本与构建为 `shell` 或 root；负责 shell、传文件、端口映射等。USB 走设备驱动通道，网络模式常见 **5555**。

三者协作流程可概括为：Client → 本地 Server → USB/TCP → 设备 ADBD → 系统调用。理解这一路径有助于排查「设备 offline」「unauthorized」等连接类问题。

## 二、常用命令分类

### 1. 设备管理

- `adb devices` / `adb devices -l`：列出设备并显示型号、传输方式等扩展信息。  
- `adb -s <serial> <cmd>`：指定序列号，避免多设备歧义。  
- `adb get-state` / `get-serialno`：查询状态与序列号。  
- `adb reconnect` / `adb usb` / `adb tcpip <port>`：重连或切换传输模式。

### 2. 文件操作

- `adb push <local> <remote>`、`adb pull <remote> <local>`：双向传输，注意权限与 SELinux 上下文。  
- `adb sync`：在部分工程场景下同步构建产物到设备（需配合特定目录结构）。

### 3. 调试与进程

`adb shell` / `adb exec-out`（二进制 stdout 用 exec-out）；`install` / `install-multiple` / `uninstall`；`jdwp` 列可调式进程；`bugreport` 体积极大，注意磁盘与流量。

### 4. 录屏与截屏

`screenrecord` 可调时长与码率；`exec-out screencap -p` 直接落盘到 PC。

### 5. 网络与端口转发

`forward` / `reverse`（Web 联调）；`ip addr`、`netstat` 等视系统版本选用。

## 三、`adb shell` 高级命令

系统开发与性能分析常需深入 shell：

**dumpsys**  
`dumpsys activity`、`dumpsys meminfo`、`dumpsys battery`、`dumpsys SurfaceFlinger` 等，可导出对应服务的内部状态。结合 `grep` 或重定向到文件便于离线分析。注意部分子命令需足够权限。

**am（Activity Manager）**  
`am start`、`am force-stop`、`am broadcast`、`am instrument` 等，用于启动组件、发送广播、运行 Instrumentation 测试。

**pm（Package Manager）**  
`pm list packages`、`pm path`、`pm grant` / `pm revoke`、`pm install`/`pm uninstall`（与 adb install 互补），适合脚本化包与权限管理。

**wm（Window Manager）**  
`wm size`、`wm density` 可临时修改分辨率与密度，用于 UI 适配验证（重启可能恢复）。

**settings**  
`settings get` / `put` 读写 `Settings.Global`、`Secure`、`System`，便于切换功能开关（需权限，误操作可能影响稳定性）。

**cmd**  
Android 7+ 将部分服务命令统一到 `cmd`，如 `cmd wifi`、`cmd statusbar`，具体可用 `cmd -l` 或查阅源码帮助字符串。

**service**  
`service list` 列出 Binder 服务；`service call` 可调用指定接口（需知 AIDL 事务号，多用于底层调试，版本耦合强）。

## 四、无线 ADB 与网络调试

**WiFi ADB（经典流程）**  
USB 连接后执行 `adb tcpip 5555`，断开 USB，再 `adb connect <设备IP>:5555`。设备与 PC 须同网段且防火墙放行。Android 11+ 可在开发者选项中启用「无线调试」，支持配对码配对（`adb pair ip:port`）后 `adb connect`，安全性优于长期开放 5555。

**pair 机制**  
配对端口与连接端口可能不同；配对成功后得到信任关系，再使用连接端口进行日常调试。企业环境建议配合 VPN 或隔离网段，避免未授权访问。

**ADB over Ethernet**  
开发板或车机等有线以太网场景下，设备获得固定 IP 后同样使用 `adb connect`。若 ADBD 仅监听 USB，需在 `default.prop` 或构建配置中开启网络 ADB（产品策略需评估安全风险）。

## 五、实践建议与注意点

生产或用户设备上长期开启网络 ADB 存在被局域网扫描利用的风险，仅建议在开发网络使用。脚本化时优先使用 `adb wait-for-device` 与退出码判断，避免竞态。遇到「offline」可尝试 `adb kill-server` 后重连、检查驱动与授权对话框。将常用命令封装为 Makefile 或 CI 步骤，可统一团队调试入口，减少环境差异带来的沟通成本。

---

*本文档侧重 ADB 架构与高频进阶用法，具体参数请以当前 Android 平台版本帮助信息为准。*
