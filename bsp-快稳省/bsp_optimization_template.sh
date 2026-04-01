#!/system/bin/sh
# BSP 快稳省 — 系统优化分析与诊断模板（函数化、中文注释，供 Android/Linux BSP 现场采集）
# Shebang：Android 用 /system/bin/sh；通用 Linux 可将首行改为 #!/bin/bash。
# 若无 /system 且存在 /bin/bash，下面会自动 exec bash 重新执行（等价于 bash 回退）。
if [ ! -d /system ] 2>/dev/null && [ -x /bin/bash ]; then
  exec /bin/bash "$0" "$@"
fi

set -u

# ---------------------------------------------------------------------------
# 全局变量与颜色（部分终端可能不支持，失败时自动降级为无颜色）
# ---------------------------------------------------------------------------
SCRIPT_NAME="$(basename "$0")"
LOG_DIR="${BSP_OPT_LOG_DIR:-/data/local/tmp}"
LOG_FILE=""
RUN_ALL=0
SECTION_BOOT=0
SECTION_CPU=0
SECTION_MEM=0
SECTION_IO=0
SECTION_POWER=0
SECTION_STABILITY=0
SECTION_THERMAL=0
SECTION_NET=0

# shellcheck disable=SC2034
RED='' GREEN='' YELLOW='' BLUE='' CYAN='' BOLD='' RESET=''
if [ -t 1 ] 2>/dev/null; then
  RED='\033[0;31m'
  GREEN='\033[0;32m'
  YELLOW='\033[1;33m'
  BLUE='\033[0;34m'
  CYAN='\033[0;36m'
  BOLD='\033[1m'
  RESET='\033[0m'
fi

# ---------------------------------------------------------------------------
# 工具函数
# ---------------------------------------------------------------------------

# 同时输出到终端与日志
log_line() {
  _msg="$1"
  printf '%b\n' "$_msg" | tee -a "$LOG_FILE" 2>/dev/null || printf '%b\n' "$_msg"
}

section_title() {
  log_line ""
  log_line "${BOLD}${CYAN}======== $1 ========${RESET}"
}

warn_msg() {
  log_line "${YELLOW}[WARN]${RESET} $1"
}

err_msg() {
  log_line "${RED}[ERR]${RESET} $1"
}

ok_msg() {
  log_line "${GREEN}[OK]${RESET} $1"
}

# 安全执行命令：缺失或失败时记录，不中断脚本
safe_run() {
  _desc="$1"
  shift
  if command -v "$1" >/dev/null 2>&1; then
    log_line "${BLUE}--- ${_desc} ---${RESET}"
    "$@" 2>&1 | tee -a "$LOG_FILE" 2>/dev/null || "$@" 2>&1
    return 0
  fi
  warn_msg "命令不可用，跳过: $1 (${_desc})"
  return 1
}

safe_cat() {
  _path="$1"
  _label="${2:-$1}"
  if [ -r "$_path" ]; then
    log_line "${BLUE}--- ${_label} ---${RESET}"
    cat "$_path" 2>/dev/null | tee -a "$LOG_FILE" 2>/dev/null || cat "$_path"
  else
    warn_msg "不可读或不存在: ${_label}"
  fi
}

init_log() {
  _ts="$(date '+%Y%m%d_%H%M%S' 2>/dev/null || echo 'nods')"
  LOG_FILE="${LOG_DIR}/bsp_opt_${_ts}.log"
  mkdir -p "$LOG_DIR" 2>/dev/null || LOG_FILE="/tmp/bsp_opt_${_ts}.log"
  : >>"$LOG_FILE" 2>/dev/null || LOG_FILE="/dev/stdout"
  ok_msg "日志文件: $LOG_FILE"
}

usage() {
  cat <<EOF
${SCRIPT_NAME} — BSP 优化分析诊断模板

用法:
  $SCRIPT_NAME [选项]

选项:
  --all          运行全部模块（含系统信息采集与报告）
  说明: 「1. 系统信息采集」在任意模式下都会执行，便于留存基线。
  --boot         启动时间分析
  --cpu          CPU 性能分析
  --mem          内存分析
  --io           IO 性能分析
  --power        功耗分析
  --stability    稳定性检查
  --thermal      Thermal 状态
  --net          网络状态
  --log-dir DIR  指定日志目录 (默认: $LOG_DIR)
  -h, --help     帮助

环境变量:
  BSP_OPT_LOG_DIR  同 --log-dir

示例:
  $SCRIPT_NAME --all
  $SCRIPT_NAME --cpu --mem --thermal
EOF
}

parse_args() {
  if [ "$#" -eq 0 ]; then
    usage
    exit 0
  fi
  while [ "$#" -gt 0 ]; do
    case "$1" in
      --all) RUN_ALL=1 ;;
      --boot) SECTION_BOOT=1 ;;
      --cpu) SECTION_CPU=1 ;;
      --mem) SECTION_MEM=1 ;;
      --io) SECTION_IO=1 ;;
      --power) SECTION_POWER=1 ;;
      --stability) SECTION_STABILITY=1 ;;
      --thermal) SECTION_THERMAL=1 ;;
      --net) SECTION_NET=1 ;;
      --log-dir)
        shift
        LOG_DIR="${1:-$LOG_DIR}"
        ;;
      -h|--help) usage; exit 0 ;;
      *)
        warn_msg "未知参数: $1"
        usage
        exit 1
        ;;
    esac
    shift
  done
  if [ "$RUN_ALL" -eq 1 ]; then
    SECTION_BOOT=1
    SECTION_CPU=1
    SECTION_MEM=1
    SECTION_IO=1
    SECTION_POWER=1
    SECTION_STABILITY=1
    SECTION_THERMAL=1
    SECTION_NET=1
  fi
}

# ---------------------------------------------------------------------------
# 1. 系统信息采集
# ---------------------------------------------------------------------------
collect_system_info() {
  section_title "1. 系统信息采集"

  log_line "${BOLD}主机与时间:${RESET}"
  hostname 2>/dev/null | tee -a "$LOG_FILE" || true
  date 2>/dev/null | tee -a "$LOG_FILE" || true

  log_line ""
  log_line "${BOLD}内核版本:${RESET}"
  safe_cat /proc/version "内核 /proc/version"
  uname -a 2>/dev/null | tee -a "$LOG_FILE" 2>/dev/null || uname -a

  log_line ""
  log_line "${BOLD}CPU 概要:${RESET}"
  if [ -r /proc/cpuinfo ]; then
    log_line "${BLUE}--- /proc/cpuinfo (前 80 行) ---${RESET}"
    head -n 80 /proc/cpuinfo 2>/dev/null | tee -a "$LOG_FILE" 2>/dev/null
  else
    warn_msg "/proc/cpuinfo 不可读"
  fi
  if [ -r /sys/devices/system/cpu/present ]; then
    safe_cat /sys/devices/system/cpu/present "CPU present"
  fi

  log_line ""
  log_line "${BOLD}内存概要:${RESET}"
  safe_cat /proc/meminfo "/proc/meminfo"

  log_line ""
  log_line "${BOLD}存储 / 挂载:${RESET}"
  safe_run "df" df -h 2>/dev/null || true
  safe_run "lsblk" lsblk -o NAME,SIZE,TYPE,MOUNTPOINT 2>/dev/null || true
  safe_run "mount 摘要" mount 2>/dev/null || true
  if [ -r /proc/mounts ]; then
    log_line "${BLUE}--- /proc/mounts (前 40 行) ---${RESET}"
    head -n 40 /proc/mounts 2>/dev/null | tee -a "$LOG_FILE" 2>/dev/null
  fi

  log_line ""
  log_line "${BOLD}Android 版本 / 构建:${RESET}"
  if [ -f /system/build.prop ]; then
    grep -E "ro.build.version|ro.product|ro.board|ro.hardware" /system/build.prop 2>/dev/null | tee -a "$LOG_FILE"
  fi
  if [ -f /vendor/build.prop ]; then
    grep -E "ro.vendor.build" /vendor/build.prop 2>/dev/null | tee -a "$LOG_FILE"
  fi
  getprop 2>/dev/null | grep -E "ro.build.version|ro.product|ro.board.platform|ro.boot" 2>/dev/null | head -n 60 | tee -a "$LOG_FILE"
}

# ---------------------------------------------------------------------------
# 2. 启动时间分析 — 辅助：从 printk 风格 dmesg 提取时间戳并计算相邻关键事件间隔
#    关键词可按项目 init 阶段自定义；单位为秒（单调时间）
# ---------------------------------------------------------------------------
boot_stage_deltas_from_dmesg() {
  dmesg 2>/dev/null | awk '
  function extract_ts(s,   line) {
    if (match(s, /\[[[:space:]]*[0-9]+\.[0-9]+\]/)) {
      line = substr(s, RSTART, RLENGTH)
      gsub(/\[/, "", line)
      gsub(/\]/, "", line)
      gsub(/^[[:space:]]+|[[:space:]]+$/, "", line)
      return line + 0
    }
    return -1
  }
  function hit_kw(s) {
    if (index(s, "Kernel command line")) return "kernel_cmdline"
    if (index(s, "Freeing unused kernel")) return "freeing_kernel"
    if (index(s, "Run /init") || index(s, "Starting init")) return "init_start"
    if (index(s, "init:") && index(s, "first stage")) return "init_first"
    if (index(s, "EXT4-fs") || index(s, "F2FS-fs") || index(s, "erofs")) return "fs_mount"
    if (index(s, "zygote")) return "zygote"
    if (index(s, "SystemServer")) return "system_server"
    return ""
  }
  BEGIN { last = -1; last_lbl = "" }
  {
    t = extract_ts($0)
    if (t < 0) next
    lbl = hit_kw($0)
    if (lbl != "") {
      if (last >= 0) {
        delta = t - last
        printf "  [%0.3fs] 阶段 \"%s\" <- 距上一标记 \"%s\" 间隔 %0.3fs\n", t, lbl, last_lbl, delta
      } else {
        printf "  [%0.3fs] 阶段 \"%s\" (首条匹配)\n", t, lbl
      }
      last = t
      last_lbl = lbl
    }
  }
  END {
    if (last < 0) print "  (未匹配到预设关键字，请按项目 init 调整 boot_stage_deltas_from_dmesg)"
  }
  ' 2>/dev/null | tee -a "$LOG_FILE"
}

# ---------------------------------------------------------------------------
# 2. 启动时间分析（基于 dmesg 时间戳粗算各阶段，实际项目可对接 bootchart）
# ---------------------------------------------------------------------------
analyze_boot_time() {
  section_title "2. 启动时间分析"

  if ! command -v dmesg >/dev/null 2>&1; then
    warn_msg "dmesg 不可用"
    return 1
  fi

  log_line "${BOLD}dmesg 时间戳样例（含 init/kernel 关键字）:${RESET}"
  dmesg -T 2>/dev/null | grep -iE "init|Kernel command line|Freeing|systemd|zygote|init:|: Started" | head -n 80 | tee -a "$LOG_FILE" 2>/dev/null \
    || dmesg 2>/dev/null | head -n 120 | tee -a "$LOG_FILE"

  log_line ""
  log_line "${BOLD}各启动阶段间隔（相邻关键 dmesg 行，需 [秒.微秒] printk 时间戳）:${RESET}"
  _dm="$(dmesg 2>/dev/null)"
  if echo "$_dm" | grep -q '\[[[:space:]]*[0-9]*\.[0-9]*\]'; then
    boot_stage_deltas_from_dmesg
    log_line ""
    log_line "${BOLD}抽样行（用于人工对照）:${RESET}"
    echo "$_dm" | sed -n '1p;10p;50p;100p;200p;500p;1000p' 2>/dev/null | tee -a "$LOG_FILE"
    log_line "${YELLOW}提示:${RESET} 精确阶段划分请结合 bootchart、logcat -b events、/proc/uptime 与厂商 init 日志。"
  else
    warn_msg "dmesg 可能无单调时间戳，请确认 CONFIG_PRINTK_TIME 或使用支持的时间格式"
  fi

  safe_cat /proc/uptime "/proc/uptime (当前运行时长)"
}

# ---------------------------------------------------------------------------
# 3. CPU 性能分析
# ---------------------------------------------------------------------------
analyze_cpu() {
  section_title "3. CPU 性能分析"

  for _cpu in /sys/devices/system/cpu/cpu[0-9]*; do
    [ -d "$_cpu" ] || continue
    _n="$(basename "$_cpu")"
    log_line "${BOLD}${_n}:${RESET}"
    safe_cat "$_cpu/online" "  online"
    safe_cat "$_cpu/cpufreq/scaling_governor" "  scaling_governor"
    safe_cat "$_cpu/cpufreq/scaling_cur_freq" "  scaling_cur_freq"
    safe_cat "$_cpu/cpufreq/scaling_max_freq" "  scaling_max_freq"
    safe_cat "$_cpu/cpufreq/scaling_min_freq" "  scaling_min_freq"
  done

  log_line ""
  safe_run "cpufreq-info" cpufreq-info 2>/dev/null || true

  log_line ""
  log_line "${BOLD}Thermal zones（索引，与 CPU 温控相关）:${RESET}"
  for z in /sys/class/thermal/thermal_zone*; do
    [ -d "$z" ] || continue
    _type="$(cat "$z/type" 2>/dev/null || echo '?')"
    echo "  $z type=$_type" | tee -a "$LOG_FILE"
  done

  log_line ""
  log_line "${BOLD}CPU 利用率（约 1s 双采样 /proc/stat，非 idle 占比）:${RESET}"
  if [ -r /proc/stat ]; then
    _l1="$(grep '^cpu ' /proc/stat)"
    log_line "  t0: $_l1"
    sleep 1
    _l2="$(grep '^cpu ' /proc/stat)"
    log_line "  t1: $_l2"
    if command -v awk >/dev/null 2>&1; then
      printf '%s\n%s\n' "$_l1" "$_l2" | awk '
      NR==1 { split($0, a); u1=a2+0; n1=a3+0; s1=a4+0; i1=a5+0; w1=a6+0; q1=a7+0; sq1=a8+0 }
      NR==2 {
        split($0, b)
        u2=b2+0; n2=b3+0; s2=b4+0; i2=b5+0; w2=b6+0; q2=b7+0; sq2=b8+0
        du=u2-u1; dn=n2-n1; ds=s2-s1; di=i2-i1; dw=w2-w1; dq=q2-q1; dsq=sq2-sq1
        idle=di+dw; total=du+dn+ds+idle+dq+dsq
        if (total <= 0) { print "  (无法计算)"; exit }
        printf "  非 idle 约 %.1f%%\n", 100.0 * (total - idle) / total
      }
      ' 2>/dev/null | tee -a "$LOG_FILE" || warn_msg "awk 计算失败"
    else
      warn_msg "无 awk，请用 busybox top -n1 人工查看"
    fi
  else
    warn_msg "/proc/stat 不可读"
  fi
}

# ---------------------------------------------------------------------------
# 4. 内存分析
# ---------------------------------------------------------------------------
analyze_memory() {
  section_title "4. 内存分析"

  safe_cat /proc/meminfo "/proc/meminfo"
  if [ -r /proc/vmstat ]; then
    log_line "${BLUE}--- /proc/vmstat (前 80 行) ---${RESET}"
    head -n 80 /proc/vmstat 2>/dev/null | tee -a "$LOG_FILE"
  fi

  log_line ""
  log_line "${BOLD}Slab / 页表（meminfo 摘要）:${RESET}"
  if [ -r /proc/meminfo ]; then
    grep -E "Slab|SReclaimable|PageTables|KernelStack" /proc/meminfo 2>/dev/null | tee -a "$LOG_FILE"
  fi

  log_line ""
  log_line "${BOLD}zram:${RESET}"
  for z in /sys/block/zram*; do
    [ -d "$z" ] || continue
    safe_cat "$z/disksize" "  $z/disksize"
    safe_cat "$z/mm_stat" "  $z/mm_stat"
  done
  safe_cat /sys/module/zram/parameters/max_comp_streams "zram max_comp_streams" 2>/dev/null || true

  log_line ""
  log_line "${BOLD}ION / dma-buf（debugfs，需 root）:${RESET}"
  _ion_ok=0
  for _ion in /sys/kernel/debug/ion /sys/kernel/debug/dri; do
    if [ -d "$_ion" ]; then
      _ion_ok=1
      log_line "${BLUE}--- 列举 $_ion ---${RESET}"
      ls -la "$_ion" 2>/dev/null | head -n 30 | tee -a "$LOG_FILE"
    fi
  done
  [ "$_ion_ok" -eq 0 ] && warn_msg "无 ion/dri debug 节点或未挂载 debugfs"

  log_line ""
  log_line "${BOLD}Android 内存服务（若存在）:${RESET}"
  if command -v dumpsys >/dev/null 2>&1; then
    log_line "${BLUE}--- dumpsys meminfo (摘要) ---${RESET}"
    dumpsys meminfo 2>/dev/null | head -n 30 | tee -a "$LOG_FILE"
    log_line "${BLUE}--- dumpsys activity oom ---${RESET}"
    dumpsys activity oom 2>/dev/null | head -n 50 | tee -a "$LOG_FILE"
  else
    warn_msg "非 Android 或未提供 dumpsys"
  fi

  log_line ""
  log_line "${BOLD}LMK 内核参数:${RESET}"
  safe_cat /sys/module/lowmemorykiller/parameters/minfree "LMK minfree" 2>/dev/null || true
  safe_cat /sys/module/lowmemorykiller/parameters/adj "LMK adj" 2>/dev/null || true
}

# ---------------------------------------------------------------------------
# 5. IO 性能分析
# ---------------------------------------------------------------------------
analyze_io() {
  section_title "5. IO 性能分析"

  for d in /sys/block/sd* /sys/block/mmcblk* /sys/block/nvme* /sys/block/dm-* /sys/block/loop*; do
    [ -d "$d" ] || continue
    _bn="$(basename "$d")"
    log_line "${BOLD}块设备 ${_bn}:${RESET}"
    safe_cat "$d/queue/scheduler" "  scheduler"
    safe_cat "$d/queue/nr_requests" "  nr_requests"
    safe_cat "$d/queue/read_ahead_kb" "  read_ahead_kb"
    safe_cat "$d/queue/max_sectors_kb" "  max_sectors_kb"
    safe_cat "$d/queue/nomerges" "  nomerges" 2>/dev/null || true
  done

  log_line ""
  log_line "${BOLD}简易写吞吐（1MB + fsync，失败则检查路径权限）:${RESET}"
  _testfile="/data/local/tmp/bsp_io_test_$$"
  if touch "$_testfile" 2>/dev/null; then
    if command -v dd >/dev/null 2>&1; then
      dd if=/dev/zero of="$_testfile" bs=1M count=1 conv=fsync 2>&1 | tee -a "$LOG_FILE"
      rm -f "$_testfile" 2>/dev/null
    else
      warn_msg "dd 不可用"
    fi
  else
    warn_msg "无法在 /data/local/tmp 写入，可换可写目录后重试"
  fi

  log_line ""
  log_line "${BOLD}根分区设备（直读块设备有风险，仅作记录）:${RESET}"
  if [ -r /proc/mounts ]; then
    awk '$2=="/" {print "  root dev:", $1; exit}' /proc/mounts 2>/dev/null | tee -a "$LOG_FILE"
  fi
}

# ---------------------------------------------------------------------------
# 6. 功耗分析
# ---------------------------------------------------------------------------
analyze_power() {
  section_title "6. 功耗分析"

  safe_cat /sys/kernel/debug/wakeup_sources "wakeup_sources" 2>/dev/null || warn_msg "wakeup_sources 需 debugfs 与权限"
  safe_cat /sys/kernel/wakeup_reasons/last_resume_reason "last_resume_reason" 2>/dev/null || true

  log_line ""
  log_line "${BOLD}wakelocks（Android dumpsys power 摘要）:${RESET}"
  if command -v dumpsys >/dev/null 2>&1; then
    dumpsys power 2>/dev/null | head -n 120 | tee -a "$LOG_FILE"
  fi
  if [ -r /sys/power/wake_lock ]; then
    safe_cat /sys/power/wake_lock "legacy wake_lock" 2>/dev/null || true
  fi

  log_line ""
  log_line "${BOLD}休眠统计:${RESET}"
  safe_cat /sys/power/pm_stats "pm_stats" 2>/dev/null || true
  safe_cat /sys/power/suspend_stats "suspend_stats" 2>/dev/null || true
  safe_cat /sys/power/state "power state"
  safe_cat /sys/power/mem_sleep "mem_sleep" 2>/dev/null || true

  log_line ""
  log_line "${BOLD}Runtime PM（前 40 个非 unsupported）:${RESET}"
  for p in /sys/bus/*/devices/*; do
    [ -f "$p/power/runtime_status" ] || continue
    _st="$(cat "$p/power/runtime_status" 2>/dev/null)"
    [ "$_st" != "unsupported" ] || continue
    echo "  $p -> $_st" | tee -a "$LOG_FILE"
  done | head -n 40
}

# ---------------------------------------------------------------------------
# 7. 稳定性检查
# ---------------------------------------------------------------------------
check_stability() {
  section_title "7. 稳定性检查"

  if command -v dmesg >/dev/null 2>&1; then
    _e="$(dmesg 2>/dev/null | grep -ci 'error' || true)"
    _w="$(dmesg 2>/dev/null | grep -ci 'warn' || true)"
    log_line "dmesg 含 'error' 行约: $_e , 含 'warn' 行约: $_w"
    log_line "${BOLD}最近 dmesg 错误样例:${RESET}"
    dmesg 2>/dev/null | grep -i error | tail -n 30 | tee -a "$LOG_FILE"
  fi

  log_line ""
  log_line "${BOLD}tombstone 数量:${RESET}"
  _ts=0
  for _ in /data/tombstones/tombstone_*; do
    [ -f "$_" ] && _ts=$((_ts + 1))
  done
  log_line "  /data/tombstones 匹配文件数: $_ts (需权限)"

  log_line ""
  log_line "${BOLD}ANR traces:${RESET}"
  if [ -d /data/anr ]; then
    ls -1 /data/anr 2>/dev/null | wc -l | tee -a "$LOG_FILE"
  else
    warn_msg "/data/anr 不可访问"
  fi

  log_line ""
  log_line "${BOLD}内核 OOM 记录（dmesg）:${RESET}"
  dmesg 2>/dev/null | grep -i "out of memory\|oom-killer\|Kill process" | tail -n 20 | tee -a "$LOG_FILE"
}

# ---------------------------------------------------------------------------
# 8. Thermal 状态
# ---------------------------------------------------------------------------
check_thermal() {
  section_title "8. Thermal 状态"

  for z in /sys/class/thermal/thermal_zone*; do
    [ -d "$z" ] || continue
    log_line "${BOLD}$(basename "$z"):${RESET}"
    safe_cat "$z/type" "  type"
    safe_cat "$z/temp" "  temp (毫摄氏度常见)"
    safe_cat "$z/mode" "  mode"
    safe_cat "$z/policy" "  policy"
  done

  log_line ""
  log_line "${BOLD}Cooling devices:${RESET}"
  for c in /sys/class/thermal/cooling_device*; do
    [ -d "$c" ] || continue
    echo "  $(basename "$c") type=$(cat "$c/type" 2>/dev/null) cur=$(cat "$c/cur_state" 2>/dev/null) max=$(cat "$c/max_state" 2>/dev/null)" | tee -a "$LOG_FILE"
  done
}

# ---------------------------------------------------------------------------
# 9. 网络状态
# ---------------------------------------------------------------------------
check_network() {
  section_title "9. 网络状态"

  safe_run "ip addr" ip addr 2>/dev/null || safe_run "ifconfig" ifconfig -a 2>/dev/null || true

  log_line ""
  log_line "${BOLD}路由:${RESET}"
  ip route 2>/dev/null | tee -a "$LOG_FILE" || route -n 2>/dev/null | tee -a "$LOG_FILE" || true

  log_line ""
  log_line "${BOLD}WiFi:${RESET}"
  if command -v dumpsys >/dev/null 2>&1; then
    dumpsys wifi 2>/dev/null | head -n 40 | tee -a "$LOG_FILE"
  fi
  safe_cat /proc/net/wireless "/proc/net/wireless"

  log_line ""
  log_line "${BOLD}蓝牙:${RESET}"
  if command -v dumpsys >/dev/null 2>&1; then
    dumpsys bluetooth_manager 2>/dev/null | head -n 30 | tee -a "$LOG_FILE"
  fi
  getprop 2>/dev/null | grep -i bluetooth | head -n 20 | tee -a "$LOG_FILE"
}

# ---------------------------------------------------------------------------
# 10. 生成汇总报告
# ---------------------------------------------------------------------------
generate_report() {
  section_title "10. 汇总报告"

  log_line "${BOLD}执行模块标记:${RESET}"
  log_line "  RUN_ALL=$RUN_ALL BOOT=$SECTION_BOOT CPU=$SECTION_CPU MEM=$SECTION_MEM IO=$SECTION_IO"
  log_line "  POWER=$SECTION_POWER STABILITY=$SECTION_STABILITY THERMAL=$SECTION_THERMAL NET=$SECTION_NET"
  log_line ""
  log_line "${BOLD}关键建议（人工复核）:${RESET}"
  log_line "  - 启动：结合 bootchart、init 日志优化串行瓶颈。"
  log_line "  - CPU：确认 governor、温控限频与业务负载匹配。"
  log_line "  - 内存：关注 zram、LMK、ION；避免频繁低内存回收。"
  log_line "  - IO：检查调度器、read_ahead；大文件与随机读分开评估。"
  log_line "  - 功耗：清理异常 wakeup source / wakelock，验证 suspend/resume。"
  log_line "  - 稳定：持续监控 tombstone、ANR、OOM 与 dmesg 新增错误。"
  log_line ""
  ok_msg "分析结束。完整日志: $LOG_FILE"
}

# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------
main() {
  parse_args "$@"
  init_log
  log_line "${BOLD}${SCRIPT_NAME}${RESET} 开始 @ $(date 2>/dev/null)"

  collect_system_info

  [ "$SECTION_BOOT" -eq 1 ] && analyze_boot_time
  [ "$SECTION_CPU" -eq 1 ] && analyze_cpu
  [ "$SECTION_MEM" -eq 1 ] && analyze_memory
  [ "$SECTION_IO" -eq 1 ] && analyze_io
  [ "$SECTION_POWER" -eq 1 ] && analyze_power
  [ "$SECTION_STABILITY" -eq 1 ] && check_stability
  [ "$SECTION_THERMAL" -eq 1 ] && check_thermal
  [ "$SECTION_NET" -eq 1 ] && check_network

  generate_report
}

main "$@"
