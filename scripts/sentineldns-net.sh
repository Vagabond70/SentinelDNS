#!/usr/bin/env bash
# Control SentinelDNS as a local DNS filter for this machine.
#
#   ./scripts/sentineldns-net.sh start     start the core in the background
#   ./scripts/sentineldns-net.sh enable    point this machine's DNS at it
#   ./scripts/sentineldns-net.sh status    show what is running and what DNS is in use
#   ./scripts/sentineldns-net.sh disable   restore the original DNS
#   ./scripts/sentineldns-net.sh reload    re-push policies.yaml without restarting
#   ./scripts/sentineldns-net.sh stop      stop the core (leaves DNS alone)
#
# `enable` replaces the system resolver for the default-route links with the local
# core. While enabled, every lookup on this machine is filtered by
# config/policies.yaml. If the core is not running, DNS on this machine fails:
# `disable` restores the previous configuration immediately.
set -uo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PORT="${SENTINELDNS_PORT:-15353}"
INTERFACE="${SENTINELDNS_IFACE:-}"
STATE_DIR="${XDG_RUNTIME_DIR:-$HOME/.cache}/sentineldns-net"
PID_FILE="$STATE_DIR/core.pid"
LOG_FILE="$STATE_DIR/core.log"
BACKUP_FILE="$STATE_DIR/dns.backup"
SOCKET_FILE="$STATE_DIR/core.sock"
LISTEN_LINK_ARGS=()

c_red=$'\033[31m'; c_green=$'\033[32m'; c_yellow=$'\033[33m'; c_off=$'\033[0m'

die() { printf '%serror:%s %s\n' "$c_red" "$c_off" "$1" >&2; exit 1; }
info() { printf '%s\n' "$1"; }

require_systemctl() { command -v systemctl >/dev/null || die "systemctl not found"; }
require_resolved() { systemctl is-active --quiet systemd-resolved || die "systemd-resolved is not active"; }

core_pid() { [ -f "$PID_FILE" ] && cat "$PID_FILE" || echo ""; }

# Trust the listening socket as much as the pid file: the launcher may have been
# started by hand, and a stale pid file must not make `enable` refuse to run.
core_running() {
  ss -lun 2>/dev/null | grep -q ":$PORT " && return 0
  local pid; pid="$(core_pid)"
  [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null
}

# Always prefer the pid file's process; fall back to matching the launcher.
core_pid_effective() {
  local pid; pid="$(core_pid)"
  if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then echo "$pid"; return 0; fi
  pgrep -f "host.launch --port $PORT" 2>/dev/null | head -1
}

# Default-route interfaces straight from the routing table, which is stable and
# does not depend on how systemd-resolved happens to print its status.
default_route_links() {
  ip route show default 2>/dev/null \
    | awk '{ for (i = 1; i < NF; i++) if ($i == "dev") { print $(i + 1); break } }' \
    | sort -u
}

detect_interfaces() {
  if [ -n "$INTERFACE" ]; then LISTEN_LINK_ARGS=("$INTERFACE"); return; fi
  mapfile -t links < <(default_route_links)
  [ "${#links[@]}" -gt 0 ] || die "could not detect a default-route interface; pass --iface or set SENTINELDNS_IFACE"
  LISTEN_LINK_ARGS=("${links[@]}")
}

cmd_start() {
  mkdir -p "$STATE_DIR"
  if core_running; then info "${c_green}core already running${c_off} (pid $(core_pid_effective)) on 127.0.0.1:$PORT"; return 0; fi
  [ -x "$REPO/build/core/sentineldns-core" ] || die "core binary missing; run: cmake --preset default && cmake --build --preset default"
  info "starting core on 127.0.0.1:$PORT (log: $LOG_FILE)"
  # nohup without setsid: the recorded PID is the python process itself and stays
  # valid, which setsid would break by forking and exiting.
  ( cd "$REPO" && nohup python3 -u -m host.launch --port "$PORT" --socket "$SOCKET_FILE" >"$LOG_FILE" 2>&1 & echo $! >"$PID_FILE" )
  for _ in $(seq 1 40); do
    if ss -lun 2>/dev/null | grep -q ":$PORT "; then
      core_pid_effective > "$PID_FILE" 2>/dev/null || true
      info "${c_green}core is up${c_off} (pid $(core_pid_effective))"; return 0
    fi
    sleep 0.25
  done
  info "${c_red}core did not start; last log lines:${c_off}"
  tail -n 15 "$LOG_FILE" >&2
  return 1
}

cmd_stop() {
  local pid; pid="$(core_pid_effective)"
  if [ -z "$pid" ]; then info "core not running"; rm -f "$PID_FILE"; return 0; fi
  kill -INT "$pid" 2>/dev/null
  for _ in $(seq 1 40); do kill -0 "$pid" 2>/dev/null || break; sleep 0.25; done
  kill -0 "$pid" 2>/dev/null && kill -TERM "$pid" 2>/dev/null
  sleep 0.5
  rm -f "$PID_FILE"
  info "core stopped"
}

cmd_enable() {
  require_resolved; core_running || die "core is not running; run '$0 start' first"
  mkdir -p "$STATE_DIR"
  detect_interfaces
  [ -f "$BACKUP_FILE" ] || { for l in "${LISTEN_LINK_ARGS[@]}"; do
      echo "$l $(resolvectl dns "$l" 2>/dev/null | sed "s/^Link $l: *//")" >>"$BACKUP_FILE"
    done; }
  for l in "${LISTEN_LINK_ARGS[@]}"; do
    resolvectl dns "$l" "127.0.0.1:$PORT" >/dev/null || die "failed to set DNS on $l"
    info "  $l -> 127.0.0.1:$PORT"
  done
  resolvectl flush-caches >/dev/null 2>&1
  info "${c_green}enabled${c_off}: DNS on ${LISTEN_LINK_ARGS[*]} now goes through SentinelDNS"
  info "${c_yellow}if anything breaks, run: $0 disable${c_off}"
}

cmd_disable() {
  require_resolved; detect_interfaces
  for l in "${LISTEN_LINK_ARGS[@]}"; do
    resolvectl revert "$l" >/dev/null 2>&1 && info "  $l reverted to system default"
  done
  resolvectl flush-caches >/dev/null 2>&1
  info "${c_green}disabled${c_off}: original DNS restored"
}

# Push the current policies.yaml to the running core without restarting it, so
# editing the policy does not interrupt DNS.
cmd_reload() {
  core_running || die "core is not running; run '$0 start' first"
  local pid; pid="$(core_pid_effective)"
  [ -n "$pid" ] || die "could not find the launcher pid to signal"
  # The core services one IPC connection at a time, and the launcher owns it, so
  # the reload is a SIGHUP to the launcher rather than a second client.
  kill -HUP "$pid" || die "failed to signal the launcher (pid $pid)"
  local seen=0
  for _ in $(seq 1 40); do
    if grep -q "reload complete" "$LOG_FILE" 2>/dev/null; then seen=1; break; fi
    if grep -q "reload failed" "$LOG_FILE" 2>/dev/null; then
      tail -n 5 "$LOG_FILE" >&2; die "reload failed; the previous policy is still active"
    fi
    sleep 0.25
  done
  [ "$seen" = 1 ] || die "timed out waiting for the reload to be acknowledged"
  grep "reload complete" "$LOG_FILE" | tail -1 | sed 's/^/  /'
}

cmd_status() {
  local color="$c_yellow"
  core_running && color="$c_green"
  if core_running; then info "core:    ${color}running${c_off} (pid $(core_pid_effective)) on 127.0.0.1:$PORT"; else info "core:    ${c_yellow}not running${c_off}"; fi
  info "policy:  $REPO/config/policies.yaml"
  info "system DNS per link:"
  resolvectl dns 2>/dev/null | sed 's/^/  /'
  info ""
  info "verification:"
  for d in github.com uidai.gov.in wireshark.org youtube.com netflix.com; do
    if getent hosts "$d" >/dev/null 2>&1; then info "  ${c_green}resolves${c_off}  $d"; else info "  ${c_red}blocked${c_off}   $d"; fi
  done
}

case "${1:-status}" in
  start) cmd_start ;;
  stop) cmd_stop ;;
  enable) cmd_enable ;;
  disable) cmd_disable ;;
  restart) cmd_stop; cmd_start ;;
  reload) cmd_reload ;;
  status) cmd_status ;;
  *) die "unknown command '$1' (use start|stop|enable|disable|restart|reload|status)" ;;
esac