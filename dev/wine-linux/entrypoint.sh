#!/usr/bin/env bash
set -euo pipefail
chown tester: /home/tester
[ -f /home/tester/.bashrc ] || cp -a /home/.tester-skel/. /home/tester/
rm -f /tmp/.X99-lock /tmp/.X11-unix/X99 /tmp/wine-linux-ready
screen="${WINE_SCREEN:-1600x1000x24}"
size="${screen%x*}"; w="${size%x*}"; h="${size#*x}"
Xvfb :99 -screen 0 "$screen" -ac -noreset -nolisten tcp &
for _ in $(seq 1 300); do xdpyinfo >/dev/null 2>&1 && break; sleep 0.1; done
for _ in $(seq 1 20); do
  xrandr --newmode "$size" 0 "$w" 0 0 0 "$h" 0 0 0 >/dev/null 2>&1 || true
  xrandr --addmode screen "$size" >/dev/null 2>&1 || true
  xrandr --output screen --mode "$size" >/dev/null 2>&1 && break
  sleep 0.5
done
su tester -c 'openbox' >/dev/null 2>&1 &
install -d -m 700 -o tester "$XDG_RUNTIME_DIR"
su tester -c "XDG_RUNTIME_DIR=$XDG_RUNTIME_DIR pulseaudio -D -n --exit-idle-time=-1 --load=module-null-sink --load=module-native-protocol-unix --load=module-always-sink" >/dev/null 2>&1 || true
x11vnc -display :99 -forever -shared -quiet -localhost -rfbport "${WINE_VNC_PORT:-5909}" -passwd "${WINE_VNC_PASSWORD:-fb2k}" >/dev/null 2>&1 &
touch /tmp/wine-linux-ready
exec sleep infinity
