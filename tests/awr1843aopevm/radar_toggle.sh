#!/usr/bin/env bash
# radar_toggle.sh - toggle the AWR1843AOPEVM mmWave demo between running and stopped.
#
# Usage: radar_toggle.sh [toggle|on|off|status]    (default: toggle)
# Env:   RADAR_CLI  serial CLI port (default: auto-detect the CP2105 port0 by-id path)
#        RADAR_CFG  config sent when the board is unconfigured
#                   (default: profile_test.cfg next to this script)
set -u

readonly SCRIPT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
PORT=${RADAR_CLI:-}
CFG=${RADAR_CFG:-$SCRIPT_DIR/profile_test.cfg}
readonly TIMEOUT=3

# Reader run by python3 on fd 3 (inherited from bash). It first discards stale
# bytes for 0.3 s, then writes the command and returns once the prompt arrives.
# Exit codes: 0 ok, 3 prompt timeout, 4 board error, 5 write failed, 6 read failed.
# Prints the raw reply.
readonly READER='
import os, select, sys, time
fd = 3
def pump(seconds):
    end = time.time() + seconds
    while time.time() < end:
        if select.select([fd], [], [], end - time.time())[0]:
            os.read(fd, 65536)
try:
    pump(0.3)
except OSError:
    sys.exit(6)
try:
    os.write(fd, sys.argv[1].encode() + b"\n")
except OSError:
    sys.exit(5)
buf = b""
end = time.time() + float(sys.argv[2])
try:
    while b"mmwDemo:/>" not in buf:
        left = end - time.time()
        if left <= 0:
            sys.stdout.buffer.write(buf.replace(b"\0", b""))
            sys.exit(3)
        if select.select([fd], [], [], left)[0]:
            buf += os.read(fd, 65536)
except OSError:
    sys.stdout.buffer.write(buf.replace(b"\0", b""))
    sys.exit(6)
sys.stdout.buffer.write(buf.replace(b"\0", b""))
if b"Error" in buf or b"not recognized" in buf:
    sys.exit(4)
'

die() {
  printf 'radar_toggle: %s\n' "$*" >&2
  exit 1
}

# detect_port: print the one CP2105 port0 under by-id, or fail. Run in $(...), so it exits the subshell.
detect_port() {
  local -a found
  shopt -s nullglob
  found=(/dev/serial/by-id/usb-Silicon_Labs_CP2105*-if00-port0)
  shopt -u nullglob
  case ${#found[@]} in
    1) printf '%s\n' "${found[0]}" ;;
    0) die "no CP2105 radar board found (board unplugged?); set RADAR_CLI to pick a port" ;;
    *) printf 'radar_toggle: several CP2105 radar boards found:\n' >&2
       printf '  %s\n' "${found[@]}" >&2
       die "pick one with RADAR_CLI" ;;
  esac
}

# fail_cmd <command> <reply> <reason>: report a failed command and exit.
fail_cmd() {
  printf 'radar_toggle: command "%s" failed: %s\n' "$1" "$3" >&2
  printf -- '--- reply ---\n%s\n-------------\n' "$(printf '%s' "$2" | tr -d '\r')" >&2
  exit 1
}

# run_cmd <command>: one attempt through the reader. Sets REPLY_TXT and RC.
run_cmd() {
  REPLY_TXT=$(python3 -I -c "$READER" "$1" "$TIMEOUT"); RC=$?
}

# check_cmd <command>: fail_cmd unless the last run_cmd succeeded.
check_cmd() {
  case $RC in
    0) ;;
    3) fail_cmd "$1" "$REPLY_TXT" "timed out waiting for prompt" ;;
    4) fail_cmd "$1" "$REPLY_TXT" "board reported an error" ;;
    5) fail_cmd "$1" "" "write to port failed" ;;
    6) fail_cmd "$1" "$REPLY_TXT" "read from port failed" ;;
    *) fail_cmd "$1" "$REPLY_TXT" "python reader failed (exit $RC)" ;;
  esac
}

# send_cmd <command>: send one line through fd 3 and wait for the prompt.
# Sets REPLY_TXT to the raw reply.
send_cmd() {
  run_cmd "$1"
  check_cmd "$1"
}

# query_state: sets STATE to the numeric Sensor State.
query_state() {
  local try
  # Read-only query only: a dropped byte in the echo makes the board answer
  # "not recognized", so retry up to 3 times in that case and nothing else.
  for try in 1 2 3; do
    run_cmd queryDemoStatus
    [[ $RC -eq 4 && $REPLY_TXT == *"not recognized"* ]] || break
  done
  check_cmd queryDemoStatus
  STATE=$(LC_ALL=C sed -n 's/.*Sensor State: *\([0-9][0-9]*\).*/\1/p' <<<"$REPLY_TXT" | tail -n 1)
  [[ -n $STATE ]] || fail_cmd queryDemoStatus "$REPLY_TXT" "no 'Sensor State' line in reply"
}

# state_name <N>: sets NAME to running, stopped or unconfigured.
state_name() {
  case $1 in
    2) NAME=running ;;
    3) NAME=stopped ;;
    0|1) NAME=unconfigured ;;
    *) die "unexpected Sensor State: $1" ;;
  esac
}

# send_cfg: send every non-comment, non-blank line of CFG, one at a time.
send_cfg() {
  local line
  [[ -f $CFG ]] || die "config file not found: $CFG"
  [[ -r $CFG ]] || die "config file not readable: $CFG"
  while IFS= read -r line || [[ -n $line ]]; do
    line=${line%$'\r'}
    [[ $line =~ ^[[:space:]]*$ || $line =~ ^[[:space:]]*% ]] && continue
    send_cmd "$line"
  done < "$CFG"
}

mode=${1:-toggle}
case $mode in
  toggle|on|off|status) ;;
  *) die "usage: $(basename "$0") [toggle|on|off|status]" ;;
esac

[[ -n $PORT ]] || PORT=$(detect_port) || exit 1
[[ -e $PORT ]] || die "serial port $PORT does not exist (board unplugged?)"
[[ -c $PORT ]] || die "$PORT is not a character device"
[[ -r $PORT && -w $PORT ]] || die "no read/write access to $PORT"

exec 3<>"$PORT" || die "cannot open $PORT"
trap 'exec 3>&-' EXIT
stty -F "$PORT" 921600 raw -echo cs8 -cstopb -parenb -crtscts || die "stty failed on $PORT"

query_state
state_name "$STATE"
CUR=$NAME

if [[ $mode == status ]]; then
  if [[ $CUR == unconfigured ]]; then
    echo "radar: unconfigured (state $STATE, never configured since power-up)"
  else
    echo "radar: $CUR"
  fi
  exit 0
fi

case $mode in
  toggle) if [[ $CUR == running ]]; then TARGET=stopped; else TARGET=running; fi ;;
  on) TARGET=running ;;
  off) TARGET=stopped ;;
esac

if [[ $CUR == "$TARGET" ]]; then
  echo "radar: $CUR"
  exit 0
fi

case $CUR/$TARGET in
  running/stopped) send_cmd sensorStop ;;
  stopped/running) send_cmd "sensorStart 0" ;;
  unconfigured/running) send_cfg ;;
  unconfigured/stopped) echo "radar: unconfigured (state $STATE, never configured since power-up)"; exit 0 ;;
esac

query_state
state_name "$STATE"
if [[ $NAME != "$TARGET" ]]; then
  die "after $mode the radar is $NAME (state $STATE), expected $TARGET"
fi
echo "radar: $NAME"
exit 0
