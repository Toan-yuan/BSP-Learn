#!/system/bin/sh
# BSP 快稳省 — Suspend/Resume 循环测试（rtcwake / sysfs mem，可配置次数与间隔）
# 需 root 或可写 /sys/power/state。Shebang：Android 用本行；Linux 可改 #!/bin/bash。
if [ ! -d /system ] 2>/dev/null && [ -x /bin/bash ]; then
  exec /bin/bash "$0" "$@"
fi

set -u

CYCLES="${BSP_SUSPEND_CYCLES:-10}"
INTERVAL_SEC="${BSP_SUSPEND_INTERVAL:-2}"
METHOD="${BSP_SUSPEND_METHOD:-auto}"
WAKE_SEC="${BSP_SUSPEND_WAKE_SEC:-5}"
LOG_DIR="${BSP_SUSPEND_LOG_DIR:-/data/local/tmp}"
RTCWAKE_BIN="${RTCWAKE:-rtcwake}"
DMESG_LINES="${BSP_SUSPEND_DMESG_TAIL:-80}"
MAX_CONSEC_FAIL="${BSP_SUSPEND_MAX_CONSECUTIVE_FAIL:-3}"

PASS_COUNT=0
FAIL_COUNT=0
ABORT=0
CONSEC_FAIL=0
SUM_WALL_SEC=0
SUM_POST_INTERVAL_SEC=0
SUM_SUSPEND_MS=0
CNT_SUSPEND_MS=0

RED='' GREEN='' YELLOW='' CYAN='' BOLD='' RESET=''
[ -t 1 ] 2>/dev/null && RED='\033[0;31m' GREEN='\033[0;32m' YELLOW='\033[1;33m' CYAN='\033[0;36m' BOLD='\033[1m' RESET='\033[0m'

log() {
  if [ -n "${LOG_FILE:-}" ]; then
    printf '%b\n' "$1" | tee -a "$LOG_FILE"
  else
    printf '%b\n' "$1"
  fi
}

usage() {
  cat <<EOF
用法: $(basename "$0") [-n 次数] [-i 间隔秒] [-m auto|rtcwake|mem] [-w rtcwake睡眠秒] [-d 日志目录] [-h]
环境变量: BSP_SUSPEND_*, RTCWAKE；BSP_SUSPEND_STOP_ON_FAIL(默认1单次即停)；设为0则按 BSP_SUSPEND_MAX_CONSECUTIVE_FAIL 连续失败早停
示例: $(basename "$0") -n 5 -m rtcwake -w 8
EOF
}

parse_args() {
  while [ "$#" -gt 0 ]; do
    case "$1" in
      -n) CYCLES="${2:-$CYCLES}"; shift ;;
      -i) INTERVAL_SEC="${2:-$INTERVAL_SEC}"; shift ;;
      -m) METHOD="${2:-$METHOD}"; shift ;;
      -w) WAKE_SEC="${2:-$WAKE_SEC}"; shift ;;
      -d) LOG_DIR="${2:-$LOG_DIR}"; shift ;;
      -h|--help) usage; exit 0 ;;
      *) printf '%b\n' "${RED}未知参数: $1${RESET}" >&2; usage; exit 1 ;;
    esac
    shift
  done
}

init_log() {
  _ts="$(date '+%Y%m%d_%H%M%S' 2>/dev/null || echo nodate)"
  mkdir -p "$LOG_DIR" 2>/dev/null || LOG_DIR="/tmp"
  LOG_FILE="${LOG_DIR}/bsp_suspend_${_ts}.log"
  : >>"$LOG_FILE" 2>/dev/null || LOG_FILE="/dev/stdout"
}

# 挂起前：wakeup_sources、power 节点、可写性
pre_suspend_check() {
  log "${CYAN}[PRE]${RESET} wakeup_sources / power / 存储"
  if [ -r /sys/kernel/debug/wakeup_sources ]; then
    head -n 30 /sys/kernel/debug/wakeup_sources 2>/dev/null | tee -a "$LOG_FILE"
  else
    log "${YELLOW}[PRE] wakeup_sources 不可读（可忽略）${RESET}"
  fi
  for f in /sys/power/state /sys/power/mem_sleep; do
    [ -r "$f" ] && log "  $f: $(cat "$f" 2>/dev/null)"
  done
  [ -w /sys/power/state ] && log "${GREEN}[PRE]${RESET} /sys/power/state 可写" || log "${YELLOW}[PRE]${RESET} /sys/power/state 不可写（mem 路径需物理唤醒或 rtcwake）"
  { [ -w /data/local/tmp ] || [ -w /tmp ]; } && log "${GREEN}[PRE]${RESET} 临时目录可写" || log "${YELLOW}[PRE]${RESET} 临时目录可能不可写"
}

pick_suspend_tool() {
  _use_rtc=0
  [ "$METHOD" = "rtcwake" ] && _use_rtc=1
  [ "$METHOD" = "mem" ] && _use_rtc=0
  if [ "$METHOD" = "auto" ]; then
    command -v "$RTCWAKE_BIN" >/dev/null 2>&1 && _use_rtc=1 || _use_rtc=0
  fi
  echo "$_use_rtc"
}

do_suspend() {
  _rtc="$1"
  if [ "$_rtc" -eq 1 ]; then
    log "${CYAN}[SUSPEND]${RESET} $RTCWAKE_BIN -m mem -s $WAKE_SEC"
    "$RTCWAKE_BIN" -m mem -s "$WAKE_SEC" 2>&1 | tee -a "$LOG_FILE"
    return $?
  fi
  if [ -w /sys/power/state ]; then
    log "${CYAN}[SUSPEND]${RESET} echo mem > /sys/power/state"
    echo mem >/sys/power/state 2>>"$LOG_FILE" && return 0
    return 1
  fi
  log "${RED}[ERR] 无 rtcwake 且不可写 /sys/power/state${RESET}"
  return 1
}

# 唤醒后：墙钟、高危 dmesg、/data、boot_completed 提示
post_resume_verify() {
  _cycle="$1"
  _rtc_mode="$2"
  _wall_sec="$3"
  _ok=1
  if [ "$_rtc_mode" -eq 1 ]; then
    _min=$((WAKE_SEC - 1))
    [ "$_min" -lt 1 ] && _min=1
    if [ "$_wall_sec" -lt "$_min" ]; then
      log "${YELLOW}[POST c$_cycle] 墙钟 ${_wall_sec}s < 预期 WAKE_SEC=${WAKE_SEC}s${RESET}"
      _ok=0
    fi
  fi
  _dm_after="$(dmesg 2>/dev/null | tail -n "$DMESG_LINES" || true)"
  if echo "$_dm_after" | grep -qiE "Call trace|BUG:|Internal error|Unable to handle kernel"; then
    log "${RED}[POST c$_cycle] dmesg 高危关键字${RESET}"
    echo "$_dm_after" | grep -iE "Call trace|BUG:|Internal error|Unable to handle kernel" | tail -n 15 | tee -a "$LOG_FILE"
    _ok=0
  fi
  if command -v getprop >/dev/null 2>&1; then
    _bc="$(getprop sys.boot_completed 2>/dev/null)"
    [ "$_bc" != "1" ] && log "${YELLOW}[POST c$_cycle] sys.boot_completed=$_bc${RESET}"
  fi
  if [ ! -d /data ] || [ ! -r /data ]; then
    log "${YELLOW}[POST c$_cycle] /data 不可读${RESET}"
    _ok=0
  fi
  [ "$_ok" -eq 1 ] && return 0
  return 1
}

# 从 dmesg 解析 suspend 相关 ms（内核格式各异，仅供参考）
extract_suspend_ms_from_dmesg() {
  _chunk="$1"
  echo "$_chunk" | grep -iE "PM:.*suspend|suspend of devices took|late suspend|suspend entry|suspend exit" | tail -n 8 | tee -a "$LOG_FILE"
  _ms="$(echo "$_chunk" | grep -i suspend | tail -n 3 | sed -n 's/.*[^0-9]\([0-9][0-9]*\) ms.*/\1/p' | tail -n 1)"
  case "$_ms" in ''|*[!0-9]*) echo "" ;; *) echo "$_ms" ;; esac
}

mark_time() { date '+%s' 2>/dev/null || echo 0; }

main() {
  parse_args "$@"
  init_log
  log "${BOLD}======== BSP Suspend/Resume ========${RESET}"
  log "CYCLES=$CYCLES INTERVAL=${INTERVAL_SEC}s METHOD=$METHOD WAKE_SEC=$WAKE_SEC LOG=$LOG_FILE"

  if [ "$METHOD" = "rtcwake" ] && ! command -v "$RTCWAKE_BIN" >/dev/null 2>&1; then
    log "${RED}METHOD=rtcwake 但未找到 $RTCWAKE_BIN${RESET}"
    exit 1
  fi
  _rtc="$(pick_suspend_tool)"
  if [ "$_rtc" -eq 0 ] && [ ! -w /sys/power/state ]; then
    log "${RED}无法继续：无 rtcwake 且不可写 /sys/power/state${RESET}"
    exit 1
  fi

  pre_suspend_check
  _i=1
  while [ "$_i" -le "$CYCLES" ] && [ "$ABORT" -eq 0 ]; do
    log ""
    log "${BOLD}--- $_i / $CYCLES ---${RESET}"
    _t0="$(mark_time)"
    _dm0="$(dmesg 2>/dev/null | wc -l | tr -d ' ')"

    if ! do_suspend "$_rtc"; then
      FAIL_COUNT=$((FAIL_COUNT + 1))
      log "${RED}[FAIL] 触发休眠失败，结束${RESET}"
      ABORT=1
      break
    fi

    _t1="$(mark_time)"
    _wall=$((_t1 - _t0))
    SUM_WALL_SEC=$((SUM_WALL_SEC + _wall))
    _dm_lines_now="$(dmesg 2>/dev/null | wc -l | tr -d ' ')"
    log "${CYAN}[TIME]${RESET} wall=${_wall}s；dmesg行 $_dm0 -> $_dm_lines_now"

    log "${CYAN}[PM]${RESET} suspend 相关 dmesg:"
    _dm_tail="$(dmesg 2>/dev/null | tail -n 120)"
    _sms="$(extract_suspend_ms_from_dmesg "$_dm_tail")"
    if [ -n "$_sms" ]; then
      SUM_SUSPEND_MS=$((SUM_SUSPEND_MS + _sms))
      CNT_SUSPEND_MS=$((CNT_SUSPEND_MS + 1))
      log "  解析 ~${_sms} ms（样本=${CNT_SUSPEND_MS}）"
    fi
    if [ "$_rtc" -eq 1 ] && [ "$_wall" -ge "$WAKE_SEC" ]; then
      log "${CYAN}[TIME]${RESET} 粗算唤醒开销 ~$((_wall - WAKE_SEC))s (wall - WAKE_SEC)"
    fi

    if post_resume_verify "$_i" "$_rtc" "$_wall"; then
      PASS_COUNT=$((PASS_COUNT + 1))
      CONSEC_FAIL=0
      log "${GREEN}[PASS] c$_i wall=${_wall}s${RESET}"
    else
      FAIL_COUNT=$((FAIL_COUNT + 1))
      CONSEC_FAIL=$((CONSEC_FAIL + 1))
      log "${RED}[FAIL] c$_i 校验失败 连续$CONSEC_FAIL/$MAX_CONSEC_FAIL${RESET}"
      if [ "${BSP_SUSPEND_STOP_ON_FAIL:-1}" = "1" ]; then
        ABORT=1
        break
      fi
      if [ "$CONSEC_FAIL" -ge "$MAX_CONSEC_FAIL" ]; then
        log "${RED}连续失败上限，早停${RESET}"
        ABORT=1
        break
      fi
    fi

    SUM_POST_INTERVAL_SEC=$((SUM_POST_INTERVAL_SEC + INTERVAL_SEC))
    if [ "$_i" -lt "$CYCLES" ] && [ "$ABORT" -eq 0 ]; then
      sleep "$INTERVAL_SEC" 2>/dev/null || sleep 1
    fi
    _i=$((_i + 1))
  done

  log ""
  log "${BOLD}======== 统计 ========${RESET} PASS=$PASS_COUNT FAIL=$FAIL_COUNT ABORT=$ABORT"
  if [ "$PASS_COUNT" -gt 0 ]; then
    log "平均墙钟(s/轮): $((SUM_WALL_SEC / PASS_COUNT))；平均间隔(s): $((SUM_POST_INTERVAL_SEC / PASS_COUNT))"
  fi
  if [ "$CNT_SUSPEND_MS" -gt 0 ]; then
    log "dmesg 平均 suspend 相关 ms: $((SUM_SUSPEND_MS / CNT_SUSPEND_MS))（样本 $CNT_SUSPEND_MS，仅供参考）"
  else
    log "未解析到 suspend ms（可调 extract_suspend_ms_from_dmesg 匹配内核日志）"
  fi
  log "日志: $LOG_FILE"
  [ "$FAIL_COUNT" -eq 0 ] && [ "$ABORT" -eq 0 ] && exit 0
  exit 1
}

main "$@"
