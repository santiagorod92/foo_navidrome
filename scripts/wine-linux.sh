#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'USAGE'
Usage: scripts/wine-linux.sh <up|provision|seed|install|deploy|fb2k|cfg|push|ssh|run|shot|key|click|move|tap|exec|open|status|down|reset|build>

foobar2000 under Linux Wine in a container, the way it runs on Arch: archlinux with
wine-staging and the AUR foobar2000 package (portable in ~/.foobar2000, prefix in
~/.local/share/wineprefixes/foobar2000), on an Xvfb screen with openbox. On a Mac the container
runs in its own colima profile (vz + Rosetta, x86_64 container); on Linux in the local docker.
Rosetta doesn't run 32-bit Windows code, so the prefix has no syswow64 there: x64 only.
The commands mirror win11-arm.sh, so the UI tests drive either one.

  up       start colima (Mac), build the image when it's missing and start the container
  build    rebuild the image (AUR foobar2000 and Arch's wine-staging at their current versions)
  provision  one-time, after up: create the prefix, put the WebView2 runtime in it (Fixed
           Version cab, registered like an installed runtime), install every sibling x64 DLL
           built next to this repo, make Panels UI the UI module and put two silent tracks
           in the default playlist, then seed
  seed     point foo_navidrome at NAVIDROME_TEST_URL as NAVIDROME_TEST_USERNAME /
           NAVIDROME_TEST_PASSWORD, browsing only the server's first library, so the root
           lists artists (skipped when they aren't set)
  install  copy DLL (default foo_navidrome.dll from build-wine/, build-win/ or build-win-mac/) into
           user-components-x64/<DLL name> (foobar2000 is stopped first)
  deploy   install, then start foobar2000
  fb2k     start|stop|cmd <menu command>|log [LINES] [REGEX] (COMPONENT, default foo_navidrome);
           start maximizes the main window, as a tiling compositor would, and appends Wine's
           output (WINEDEBUG, default -all) to home/.cache/wine-linux-fb2k.log
  cfg      run SQL on the profile's config.sqlite (foobar2000 is stopped first)
  push     push SRC DEST: copy a file or folder to DEST (relative to C:\users\tester, or a
           C:/... or Z:/... path); a folder of the same name already there is replaced
  ssh      run a cmd.exe command line in the prefix (what win11-arm's ssh runs in the guest)
  run      run EXE [ARGS] in the prefix (copied to the user's temp folder)
  shot     save the screen to FILE (default build/ui-test/wine-linux-<time>.png)
  key      send KEY... (QEMU sendkey names: ret, esc, shift-f10, alt-f4, ...), 0.4 s apart
  click    click [X Y [right|double]]: at the last move, or at X Y (pixels or X%,Y%)
  move     move the pointer to X% Y% of the screen
  tap      tap STEPS, as win11-arm's: X,Y[,right|double]; wait,MS; key,VK; drag,X1,Y1,X2,Y2;
           hover,X,Y; wheel,X,Y,DELTA[,COUNT] (whole notches: Linux Wine has no finer wheel)
  exec     run CMD... in the container as tester, in the current folder (the folder that holds
           this repo is mounted at the same path)
  open     open the screen in Screen Sharing (vnc://127.0.0.1:5909, password fb2k)
  status   colima, container, prefix and foobar2000 state
  down     stop the container (and the colima profile on a Mac); the home folder is kept
  reset    down, then delete the home folder (prefix, profile): the next provision starts over

Env: WINE_LINUX_DIR (default ~/.local/share/foo_navidrome-wine: home/ is the container user's
     home, cache/ the downloads), WINE_LINUX_PROFILE (colima profile, foo-wine),
     WINE_LINUX_CPUS (6), WINE_LINUX_MEMORY (8, GiB), WINE_SCREEN (1600x1000x24).
USAGE
}

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SELF="$ROOT/scripts/wine-linux.sh"
WORKSPACE="$(cd "$ROOT/.." && pwd)"
DIR="${WINE_LINUX_DIR:-$HOME/.local/share/foo_navidrome-wine}"
HOME_HOST="$DIR/home"
CACHE="$DIR/cache"
COLIMA_PROFILE="${WINE_LINUX_PROFILE:-foo-wine}"
CONTAINER=foo-wine
IMAGE=foo-wine
GUEST_HOME=/home/tester
GUEST_PREFIX="$GUEST_HOME/.local/share/wineprefixes/foobar2000"
VNC_PORT=5909
WEBVIEW2_VERSION=158.0.4370.45
WEBVIEW2_CAB="Microsoft.WebView2.FixedVersionRuntime.$WEBVIEW2_VERSION.x64.cab"
WEBVIEW2_URL="https://msedge.sf.dl.delivery.mp.microsoft.com/filestreamingservice/files/4fe269a2-de5a-488b-b6a0-9d9a42d641b8/$WEBVIEW2_CAB"
WEBVIEW2_SHA256=a7d41bc8b51f5594130113c8e218742a2762fbc74c4ee4c2a4e59b9ec172aff5
WEBVIEW2_CLIENT='{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}'
UI_MODULE='cfg_var.094A28DA-C6E8-4392-BAF1-AD0F29E5B303'
UI_KNOWN='cfg_var.AD13B1D4-A6F7-425E-A93B-2A3C7DC37A93'
UI_DEFAULT_BYTES='DEE8BC6E5CA5094E9EFEA8B6A66D69FD'
UI_PANELS_BYTES='2C1B0A6F4E3D504F9A1B2C3D4E5F6071'
UI_WEB_BYTES='215C3F8A4E6D974BA10C3E72D95846B3'
FORWARD_ENV='^(NAVIDROME_|MCP_|PUI_|JSP_|WINDOWLESS|ARCH|SKIN|SIBLING|COMPONENT|UI_TEST_|WINE_SCREEN)'

on_mac() { [ "$(uname -s)" = Darwin ]; }

dk() {
  if on_mac; then docker --context "colima-$COLIMA_PROFILE" "$@"; else docker "$@"; fi
}

running() { [ "$(dk inspect -f '{{.State.Running}}' "$CONTAINER" 2>/dev/null)" = true ]; }

need_up() { running || up >&2; }

box() {
  need_up
  local env=() v
  while IFS= read -r v; do env+=(-e "$v"); done < <(compgen -e | grep -E "$FORWARD_ENV" || true)
  local wd="$GUEST_HOME"
  case "$PWD" in "$WORKSPACE"|"$WORKSPACE"/*) wd="$PWD" ;; esac
  dk exec -i -u tester -w "$wd" -e WINEPREFIX="$GUEST_PREFIX" "${env[@]+"${env[@]}"}" "$CONTAINER" "$@"
}

box_bg() {
  need_up
  mkdir -p "$HOME_HOST/.cache"
  dk exec -d -u tester -w "$GUEST_HOME" -e WINEPREFIX="$GUEST_PREFIX" -e WINEDEBUG="${WINEDEBUG:--all}" \
    -e WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-mscoree=}" "$CONTAINER" \
    sh -c 'exec "$@" >>"$HOME/.cache/wine-linux-fb2k.log" 2>&1' sh "$@"
}

colima_up() {
  on_mac || return 0
  command -v colima >/dev/null || { echo "colima is needed (brew install colima docker)" >&2; exit 1; }
  colima status -p "$COLIMA_PROFILE" >/dev/null 2>&1 && return 0
  echo "==> colima profile $COLIMA_PROFILE (vz + Rosetta)"
  colima start -p "$COLIMA_PROFILE" --vm-type vz --vz-rosetta --arch aarch64 \
    --cpu "${WINE_LINUX_CPUS:-6}" --memory "${WINE_LINUX_MEMORY:-8}" --disk 60 >/dev/null 2>&1
  docker context use default >/dev/null 2>&1 || true
}

up() {
  colima_up
  dk image inspect "$IMAGE" >/dev/null 2>&1 || build
  mkdir -p "$HOME_HOST" "$CACHE"
  if running && [ "$(dk inspect -f '{{.Image}}' "$CONTAINER")" != "$(dk image inspect -f '{{.Id}}' "$IMAGE")" ]; then
    echo "==> $IMAGE image changed: recreating the container"
    dk rm -f "$CONTAINER" >/dev/null
  fi
  if ! running; then
    dk rm -f "$CONTAINER" >/dev/null 2>&1 || true
    dk run -d --name "$CONTAINER" --platform linux/amd64 --network host --shm-size 2g --ulimit core=0 \
      -e WINE_SCREEN="${WINE_SCREEN:-1600x1000x24}" -e WINE_VNC_PORT="$VNC_PORT" \
      -v "$HOME_HOST:$GUEST_HOME" -v "$CACHE:/cache" -v "$WORKSPACE:$WORKSPACE" "$IMAGE" >/dev/null
    for _ in $(seq 1 150); do box test -f /tmp/wine-linux-ready 2>/dev/null && break; sleep 0.2; done
  fi
  echo "Wine container up: $(box wine --version)"
}

build() {
  colima_up
  echo "==> building the $IMAGE image (archlinux, wine-staging, AUR foobar2000)"
  dk build --platform linux/amd64 --build-arg TESTER_UID="$(id -u)" -t "$IMAGE" "$ROOT/dev/wine-linux"
}

host_path() {
  local p="${1//\\//}"
  case "$p" in
    [Zz]:/*) p="${p:2}"; case "$p" in "$GUEST_HOME"/*|"$GUEST_HOME") echo "$HOME_HOST${p#"$GUEST_HOME"}" ;; *) echo "$p" ;; esac ;;
    [A-Ya-y]:/*) echo "$HOME_HOST/.local/share/wineprefixes/foobar2000/drive_$(printf '%s' "${p:0:1}" | tr '[:upper:]' '[:lower:]')${p:2}" ;;
    *) echo "$HOME_HOST/.local/share/wineprefixes/foobar2000/drive_c/users/tester/$p" ;;
  esac
}

PROFILE_HOST="$HOME_HOST/.foobar2000/profile"

fb2k_running() { box pgrep -x foobar2000.exe >/dev/null 2>&1; }

maximize() {
  local id
  for _ in $(seq 1 40); do
    id="$(box hyprctl clients -j 2>/dev/null | python3 -c "import json,sys
cs = [c for c in json.load(sys.stdin) if c['class'].lower() == 'foobar2000.exe' and c['size'][0] >= 400 and c['size'][1] >= 300]
print(max(cs, key=lambda c: c['size'][0] * c['size'][1])['address'] if cs else '')" 2>/dev/null || true)"
    [ -n "$id" ] && { sleep 2; box xdotool windowstate --add MAXIMIZED_VERT "$id" windowstate --add MAXIMIZED_HORZ "$id" >/dev/null 2>&1 || true; return 0; }
    sleep 0.5
  done
}

fb2k() {
  case "${1:-start}" in
    start)
      fb2k_running && return 0
      rm -f "$PROFILE_HOST/running"
      box_bg foobar2000
      for _ in $(seq 1 60); do fb2k_running && break; sleep 0.5; done
      maximize
      ;;
    stop)
      fb2k_running || return 0
      box_bg foobar2000 -exit
      for _ in $(seq 1 40); do fb2k_running || break; sleep 0.5; done
      box pkill -x foobar2000.exe >/dev/null 2>&1 || true
      for _ in $(seq 1 20); do fb2k_running || break; sleep 0.5; done
      ;;
    cmd)   shift; box_bg foobar2000 "-command:$*" ;;
    log)   tail -n "${2:-40}" "$PROFILE_HOST/${COMPONENT:-foo_navidrome}.log" 2>/dev/null | grep -aE "${3:-.}" || true ;;
    *) usage; exit 2 ;;
  esac
}

cfg() {
  fb2k stop
  [ -f "$PROFILE_HOST/config.sqlite" ] || { echo "no $PROFILE_HOST/config.sqlite (provision first)" >&2; exit 1; }
  sqlite3 "$PROFILE_HOST/config.sqlite" "$1"
}

sql_quote() { printf "'%s'" "$(printf '%s' "$1" | sed "s/'/''/g")"; }

seed() {
  local v k='cfg_var.A1B2C3D4-1111-2222-AABB-CCDDEEFF'
  for v in NAVIDROME_TEST_URL NAVIDROME_TEST_USERNAME NAVIDROME_TEST_PASSWORD; do
    [ -n "${!v:-}" ] || { echo "seed skipped: $v isn't set"; return 0; }
  done
  cfg "insert or replace into configStrings(name,value) values('${k}0101',$(sql_quote "$NAVIDROME_TEST_URL")),('${k}0102',$(sql_quote "$NAVIDROME_TEST_USERNAME")),('${k}0103',$(sql_quote "$NAVIDROME_TEST_PASSWORD")),('${k}0111','1');
       insert or replace into configInts(name,value) values('${k}0110',1);"
  echo "foo_navidrome points at $NAVIDROME_TEST_URL (library 1 only)"
}

navidrome_dll() {
  local d
  for d in build-wine build-win build-win-mac; do
    [ -f "$ROOT/$d/foo_navidrome.dll" ] && { echo "$ROOT/$d/foo_navidrome.dll"; return; }
  done
  echo "$ROOT/build-wine/foo_navidrome.dll"
}

install_dll() {
  local dll="${1:-$(navidrome_dll)}"
  [ -f "$dll" ] || { echo "no $dll" >&2; exit 1; }
  local name; name="$(basename "$dll" .dll)"
  fb2k stop
  mkdir -p "$PROFILE_HOST/user-components-x64/$name"
  cp -f "$dll" "$PROFILE_HOST/user-components-x64/$name/$name.dll"
  echo "installed $(basename "$dll") (x64)"
}

deploy() {
  install_dll "$@" >/dev/null
  fb2k start
  echo "deployed $(basename "${1:-foo_navidrome.dll}") (x64), foobar2000 started"
}

push() {
  local src="$1" dest; dest="$(host_path "$2")"
  mkdir -p "$dest"
  rm -rf "${dest:?}/$(basename "$src")"
  cp -R "$src" "$dest/"
}

shot() {
  local f="${1:-$ROOT/build/ui-test/wine-linux-$(date +%H%M%S).png}"
  mkdir -p "$(dirname "$f")"
  box import -window root "$GUEST_HOME/.cache/wine-linux-shot.png" && mv -f "$HOME_HOST/.cache/wine-linux-shot.png" "$f" && echo "$f"
}

cmdline() {
  mkdir -p "$HOME_HOST/.cache"
  printf '@echo off\r\n%s\r\n' "$*" > "$HOME_HOST/.cache/wine-linux-cmd.bat"
  box wine cmd /c 'Z:\home\tester\.cache\wine-linux-cmd.bat' 2>/dev/null
}

vk_key() {
  case "$1" in
    8) echo BackSpace ;; 9) echo Tab ;; 13) echo Return ;; 27) echo Escape ;; 32) echo space ;;
    33) echo Prior ;; 34) echo Next ;; 35) echo End ;; 36) echo Home ;; 37) echo Left ;; 38) echo Up ;;
    39) echo Right ;; 40) echo Down ;; 45) echo Insert ;; 46) echo Delete ;;
    4[8-9]|5[0-7]) printf "\\$(printf '%03o' "$1")" ;;
    6[5-9]|[7-8][0-9]|90) printf "\\$(printf '%03o' $(( $1 + 32 )))" ;;
    11[2-9]|12[0-3]) echo "F$(( $1 - 111 ))" ;;
    *) printf '0x%x' "$1" ;;
  esac
}

qemu_key() {
  local k="$1" mods="" base
  while :; do
    case "$k" in
      shift-*) mods+="shift+"; k="${k#shift-}" ;;
      ctrl-*) mods+="ctrl+"; k="${k#ctrl-}" ;;
      alt-*) mods+="alt+"; k="${k#alt-}" ;;
      *) break ;;
    esac
  done
  case "$k" in
    ret|kp_enter) base=Return ;; esc) base=Escape ;; spc) base=space ;; dot) base=period ;;
    comma) base=comma ;; minus) base=minus ;; equal) base=equal ;; semicolon) base=semicolon ;;
    slash) base=slash ;; backslash) base=backslash ;; apostrophe) base=apostrophe ;;
    tab) base=Tab ;; backspace) base=BackSpace ;; delete) base=Delete ;; insert) base=Insert ;;
    home) base=Home ;; end) base=End ;; pgup) base=Prior ;; pgdn) base=Next ;;
    up) base=Up ;; down) base=Down ;; left) base=Left ;; right) base=Right ;;
    f[0-9]|f1[0-2]) base="F${k#f}" ;;
    *) base="$k" ;;
  esac
  echo "$mods$base"
}

screen_size() { box xdpyinfo | awk '/dimensions:/{split($2, d, "x"); print d[1], d[2]; exit}'; }

tap() {
  local w h; read -r w h < <(screen_size)
  local args=() step f
  px() { case "$1" in *%) echo $(( ${1%\%} * $2 / 100 )) ;; *) echo "$1" ;; esac; }
  IFS=';' read -ra steps <<<"$1"
  for step in "${steps[@]}"; do
    IFS=',' read -ra f <<<"$step"
    case "${f[0]}" in
      wait) args+=(sleep "$(awk "BEGIN{print ${f[1]} / 1000}")") ;;
      key) args+=(key "$(vk_key "${f[1]}")") ;;
      hover) args+=(mousemove "$(px "${f[1]}" "$w")" "$(px "${f[2]}" "$h")") ;;
      drag)
        local x1 y1 x2 y2 i
        x1="$(px "${f[1]}" "$w")"; y1="$(px "${f[2]}" "$h")"; x2="$(px "${f[3]}" "$w")"; y2="$(px "${f[4]}" "$h")"
        args+=(mousemove "$x1" "$y1" sleep 0.2 mousedown 1)
        for i in 1 2 3 4 5 6 7 8 9 10; do args+=(sleep 0.05 mousemove $(( x1 + (x2 - x1) * i / 10 )) $(( y1 + (y2 - y1) * i / 10 ))); done
        args+=(sleep 0.2 mouseup 1)
        ;;
      wheel)
        local total=$(( ${f[3]} * ${f[4]:-1} )) n button=4
        [ "$total" -lt 0 ] && { button=5; total=$(( -total )); }
        n=$(( (total + 60) / 120 ))
        args+=(mousemove "$(px "${f[1]}" "$w")" "$(px "${f[2]}" "$h")")
        [ "$n" -gt 0 ] && args+=(click --repeat "$n" --delay 80 "$button")
        ;;
      *)
        args+=(mousemove "$(px "${f[0]}" "$w")" "$(px "${f[1]}" "$h")" sleep 0.1)
        case "${f[2]:-}" in
          right) args+=(click 3) ;;
          double) args+=(click --repeat 2 --delay 80 1) ;;
          *) args+=(click 1) ;;
        esac
        ;;
    esac
  done
  [ ${#args[@]} -gt 0 ] && box xdotool "${args[@]}"
}

webview2() {
  local cab="$CACHE/$WEBVIEW2_CAB"
  if [ ! -f "$cab" ]; then
    echo "==> downloading the WebView2 runtime $WEBVIEW2_VERSION (Fixed Version, x64)"
    curl -fL -o "$cab.part" "$WEBVIEW2_URL" && mv "$cab.part" "$cab"
  fi
  [ "$(shasum -a 256 "$cab" | awk '{print $1}')" = "$WEBVIEW2_SHA256" ] || { echo "$cab: SHA-256 mismatch" >&2; exit 1; }
  local app="$HOME_HOST/.local/share/wineprefixes/foobar2000/drive_c/Program Files (x86)/Microsoft/EdgeWebView/Application"
  if [ ! -f "$app/$WEBVIEW2_VERSION/msedgewebview2.exe" ]; then
    echo "==> WebView2 runtime into the prefix"
    rm -rf "$app/$WEBVIEW2_VERSION" "$CACHE/webview2"
    mkdir -p "$app"
    box cabextract -q -d /cache/webview2 "/cache/$WEBVIEW2_CAB" 2>/dev/null || true
    mv "$CACHE/webview2/Microsoft.WebView2.FixedVersionRuntime.$WEBVIEW2_VERSION.x64" "$app/$WEBVIEW2_VERSION"
    rm -rf "$CACHE/webview2"
  fi
  local key='HKLM\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate' dir='C:\Program Files (x86)\Microsoft\EdgeWebView\Application'
  box wine reg add "$key\\Clients\\$WEBVIEW2_CLIENT" /v pv /t REG_SZ /d "$WEBVIEW2_VERSION" /f >/dev/null 2>&1
  box wine reg add "$key\\Clients\\$WEBVIEW2_CLIENT" /v name /t REG_SZ /d "Microsoft Edge WebView2 Runtime" /f >/dev/null 2>&1
  box wine reg add "$key\\Clients\\$WEBVIEW2_CLIENT" /v location /t REG_SZ /d "$dir" /f >/dev/null 2>&1
  box wine reg add "$key\\ClientState\\$WEBVIEW2_CLIENT" /v pv /t REG_SZ /d "$WEBVIEW2_VERSION" /f >/dev/null 2>&1
  box wine reg add "$key\\ClientState\\$WEBVIEW2_CLIENT" /v EBWebView /t REG_SZ /d "$dir\\$WEBVIEW2_VERSION" /f >/dev/null 2>&1
  echo "WebView2 runtime $WEBVIEW2_VERSION registered"
}

silence_wav() {
  printf 'RIFF\x24\x3e\x00\x00WAVEfmt \x10\x00\x00\x00\x01\x00\x01\x00\x40\x1f\x00\x00\x80\x3e\x00\x00\x02\x00\x10\x00data\x00\x3e\x00\x00'
  head -c 15872 /dev/zero
}

provision() {
  up
  if [ ! -f "$PROFILE_HOST/config.sqlite" ]; then
    echo "==> first start: prefix and portable profile"
    mkdir -p "$HOME_HOST/.local/share/wineprefixes"
    box wineboot -i >/dev/null 2>&1 || true
    echo disable > "$HOME_HOST/.local/share/wineprefixes/foobar2000/.update-timestamp"
    fb2k start; sleep 10; fb2k stop
  fi
  webview2
  local sib dll
  for sib in foo_ui_panels:build foo_js_panel:build foo_navidrome:; do
    dll="$WORKSPACE/${sib%%:*}/${sib#*:}/${sib%%:*}.dll"
    [ "${sib%%:*}" = foo_navidrome ] && dll="$(navidrome_dll)"
    if [ -f "$dll" ]; then
      mkdir -p "$PROFILE_HOST/user-components-x64/${sib%%:*}"
      cp -f "$dll" "$PROFILE_HOST/user-components-x64/${sib%%:*}/"
      echo "installed $(basename "$dll")"
    fi
  done
  local known="03000000$(printf '%s\n' "$UI_DEFAULT_BYTES" "$UI_PANELS_BYTES" "$UI_WEB_BYTES" | LC_ALL=C sort | tr -d '\n')" module="$UI_DEFAULT_BYTES"
  [ -f "$PROFILE_HOST/user-components-x64/foo_ui_panels/foo_ui_panels.dll" ] && module="$UI_PANELS_BYTES"
  cfg "insert or replace into configBlobs(name,value) values('$UI_MODULE',X'$module'), ('$UI_KNOWN',X'$known');"
  if [ ! -f "$PROFILE_HOST/fbnd-test-tracks" ]; then
    mkdir -p "$HOME_HOST/Music/fb2k-test"
    silence_wav > "$HOME_HOST/Music/fb2k-test/silence-1.wav"
    silence_wav > "$HOME_HOST/Music/fb2k-test/silence-2.wav"
    fb2k start; sleep 8
    box foobar2000 -add "$GUEST_HOME/Music/fb2k-test/silence-1.wav" "$GUEST_HOME/Music/fb2k-test/silence-2.wav" >/dev/null 2>&1 || true
    for _ in $(seq 1 30); do ls "$PROFILE_HOST"/playlists-v2.0/*.fplite >/dev/null 2>&1 && break; sleep 1; done
    sleep 2; fb2k stop
    ls "$PROFILE_HOST"/playlists-v2.0/*.fplite >/dev/null 2>&1 || { echo "the test tracks didn't reach the default playlist" >&2; exit 1; }
    touch "$PROFILE_HOST/fbnd-test-tracks"
    echo "two silent tracks in the default playlist (~/Music/fb2k-test)"
  fi
  seed
  echo "provisioned: $(box wine --version), profile in $PROFILE_HOST"
}

status() {
  if on_mac; then colima status -p "$COLIMA_PROFILE" 2>&1 | tail -1 || true; fi
  if running; then
    echo "container: running ($(box wine --version))"
    if fb2k_running; then echo "foobar2000: running"; else echo "foobar2000: stopped"; fi
  else
    echo "container: stopped"
  fi
  [ -f "$PROFILE_HOST/config.sqlite" ] && echo "profile: $PROFILE_HOST" || echo "profile: none (provision)"
}

down() {
  running && { fb2k stop || true; dk stop -t 5 "$CONTAINER" >/dev/null; }
  dk rm -f "$CONTAINER" >/dev/null 2>&1 || true
  if on_mac; then colima stop -p "$COLIMA_PROFILE" >/dev/null 2>&1 || true; fi
  echo "Wine container stopped"
}

case "${1:-}" in
  up)        up ;;
  build)     build ;;
  provision) provision ;;
  seed)      seed ;;
  install)   shift; install_dll "$@" ;;
  deploy)    shift; deploy "$@" ;;
  fb2k)      shift; fb2k "$@" ;;
  cfg)       shift; cfg "${1:?usage: cfg SQL}" ;;
  push)      shift; push "${1:?usage: push SRC DEST}" "${2:?usage: push SRC DEST}" ;;
  ssh)       shift; cmdline "$@" ;;
  run)
    shift; exe="${1:?usage: run EXE [ARGS]}"; shift
    push "$exe" AppData/Local/Temp
    cmdline "cd /d %TEMP% && $(basename "$exe") $*"
    ;;
  shot)      shot "${2:-}" ;;
  key)
    shift; [ $# -gt 0 ] || { echo "usage: key KEY..." >&2; exit 2; }
    for k in "$@"; do box xdotool key "$(qemu_key "$k")"; sleep 0.4; done
    ;;
  click)
    shift
    if [ $# -ge 2 ]; then tap "$1,$2${3:+,$3}"
    else read -r px py < "$DIR/pointer" 2>/dev/null || { px=50; py=50; }; tap "$px%,$py%"
    fi
    ;;
  move)
    shift; px="${1:?usage: move X% Y%}"; py="${2:?usage: move X% Y%}"
    echo "$px $py" > "$DIR/pointer"
    tap "hover,$px%,$py%"
    ;;
  tap)       shift; tap "${1:?usage: tap STEPS}" ;;
  exec)      shift; box "$@" ;;
  open)      on_mac && open "vnc://:${WINE_VNC_PASSWORD:-fb2k}@127.0.0.1:$VNC_PORT" || echo "vnc://127.0.0.1:$VNC_PORT (password fb2k)" ;;
  status)    status ;;
  down)      down ;;
  reset)     down; rm -rf "$HOME_HOST" "$DIR/pointer"; echo "home folder deleted (prefix, profile)" ;;
  -h|--help|"") usage ;;
  *) usage; exit 2 ;;
esac
