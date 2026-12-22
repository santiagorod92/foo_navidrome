#!/usr/bin/env bash
usage() {
  cat <<'USAGE'
Usage: test-proxy.sh <command>
  up       start a local tinyproxy on PROXY_PORT (default 8888), bound to PROXY_BIND
           (default 127.0.0.1, which the Win11 ARM VM reaches as 10.0.2.2; 0.0.0.0 for
           the terminal-mac VM, which reaches it as 192.168.64.1; only those VMs and
           this Mac are allowed in), with
           Basic auth PROXY_USER:PROXY_PASS (default fb2k:proxy-test); PROXY_AUTH=0
           runs it without auth
  down     stop it
  status   whether it runs, and the address to type in foobar2000's
           Preferences > Networking > Specify proxy address
  log [N]  the last N lines (default 40) of its log: every request that went
           through it, CONNECT host:port for HTTPS
  hits     how many requests reached it since it started
  check    send one request through it with curl, with and without the credentials

Used to test that foo_navidrome follows foobar2000's proxy setting (issue #65).
Needs tinyproxy (brew install tinyproxy). State lives in build/test-proxy/.
USAGE
}

set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
DIR="$REPO/build/test-proxy"
CONF="$DIR/tinyproxy.conf"
PIDF="$DIR/tinyproxy.pid"
LOG="$DIR/tinyproxy.log"
PORT="${PROXY_PORT:-8888}"
BIND="${PROXY_BIND:-$(cat "$DIR/bind" 2>/dev/null || echo 127.0.0.1)}"
USER_="${PROXY_USER:-fb2k}"
PASS="${PROXY_PASS:-proxy-test}"
AUTH="${PROXY_AUTH:-1}"

say()  { printf '\033[1;36m==> %s\033[0m\n' "$*"; }
fail() { printf '\033[1;31mERROR\033[0m %s\n' "$*" >&2; exit 1; }

running() { [ -f "$PIDF" ] && kill -0 "$(cat "$PIDF")" 2>/dev/null; }

up() {
  command -v tinyproxy >/dev/null || fail "tinyproxy not found: brew install tinyproxy"
  running && { say "already running (pid $(cat "$PIDF"))"; status; return; }
  mkdir -p "$DIR"
  : > "$LOG"
  {
    echo "Port $PORT"
    echo "Listen $BIND"
    echo "Timeout 600"
    echo "MaxClients 50"
    echo "LogFile \"$LOG\""
    echo "LogLevel Connect"
    echo "PidFile \"$PIDF\""
    echo "Allow 127.0.0.1"
    echo "Allow 10.0.2.0/24"
    echo "Allow 192.168.64.0/24"
    [ "$AUTH" = 1 ] && echo "BasicAuth $USER_ $PASS"
  } > "$CONF"
  tinyproxy -c "$CONF"
  for _ in $(seq 1 20); do running && break; sleep 0.2; done
  running || fail "tinyproxy didn't start, see $LOG"
  echo "$BIND" > "$DIR/bind"
  status
}

down() {
  if running; then kill "$(cat "$PIDF")"; say "stopped"; else say "not running"; fi
  rm -f "$PIDF"
}

address() {
  local host="$1"
  if grep -q '^BasicAuth' "$CONF" 2>/dev/null; then
    set -- $(awk '/^BasicAuth/{print $2, $3}' "$CONF")
    echo "$1:$2@$host:$PORT"
  else
    echo "$host:$PORT"
  fi
}

status() {
  if ! running; then say "not running"; return 1; fi
  say "running (pid $(cat "$PIDF")) on $BIND:$PORT"
  echo "foobar2000 proxy address from the Win11 ARM VM: $(address 10.0.2.2)"
  echo "foobar2000 proxy address on this Mac:           $(address 127.0.0.1)"
  [ "$BIND" = 0.0.0.0 ] && echo "foobar2000 proxy address from the terminal-mac VM: $(address 192.168.64.1)"
  echo "requests so far: $(hits)"
}

hits() { grep -c 'Request (file descriptor' "$LOG" 2>/dev/null || true; }

check() {
  running || fail "not running: $0 up"
  local url="${1:-https://example.com/}" code
  code="$(curl -s -o /dev/null -w '%{http_code}' -x "http://127.0.0.1:$PORT" "$url" || true)"
  echo "without credentials: $code"
  set -- $(awk '/^BasicAuth/{print $2, $3}' "$CONF")
  if [ $# -eq 2 ]; then
    code="$(curl -s -o /dev/null -w '%{http_code}' -x "http://$1:$2@127.0.0.1:$PORT" "${url}" || true)"
    echo "with credentials:    $code"
  fi
}

case "${1:-}" in
  up)     up ;;
  down)   down ;;
  status) status ;;
  log)    tail -n "${2:-40}" "$LOG" ;;
  hits)   hits ;;
  check)  shift; check "$@" ;;
  *)      usage; [ -n "${1:-}" ] && exit 1 || exit 0 ;;
esac
