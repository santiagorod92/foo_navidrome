#!/usr/bin/env bash
usage() {
  cat <<'USAGE'
Usage: scripts/dev-setup.sh [--siblings "NAME ..."] [--wtl] [--xcode]   (run by mise run setup / make setup)
Sets up a development machine once, on macOS or Linux; every step already done is skipped:
  mise tools  cmake, ninja, python (and xwin on Linux) pinned in mise.toml
  LLVM        clang-cl, lld-link, llvm-rc, llvm-mt: Homebrew llvm + lld, pacman, dnf, or on
              Debian/Ubuntu apt.llvm.org (LLVM 23), as CI, linked into /usr/local/bin
  macOS       Xcode command line tools, Homebrew bash and xwin
  xwin        Windows SDK + CRT + ATL for x86, x86_64 and aarch64 in ~/.local/share/xwin/sdk
  SDK         the foobar2000 SDK at the tag CI pins (reupen/foobar2000-sdk-unmodified):
              macOS ~/.local/share/foo_navidrome-sdk, Linux ../foobar2000 + ../pfc + ../libPPUI
  --siblings  clone these sister repos next to this checkout (github.com/santiagorod92/NAME)
  --wtl       WTL 10 headers in ~/.local/share/wtl
  --xcode     check that full Xcode (xcodebuild) is installed, not only the command line tools
USAGE
}

set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PARENT="$(cd "$ROOT/.." && pwd)"
XWIN_DIR="$HOME/.local/share/xwin/sdk"
WTL_DIR="$HOME/.local/share/wtl"
WTL_URL="https://downloads.sourceforge.net/project/wtl/WTL%2010/WTL%2010.0.10320%20Release/WTL10_10320_Release.zip"
SDK_REPO="https://github.com/reupen/foobar2000-sdk-unmodified.git"
OWNER_URL="https://github.com/santiagorod92"
LLVM=23

SIBLINGS=""; WTL=0; XCODE=0
while [ $# -gt 0 ]; do
  case "$1" in
    --siblings) SIBLINGS="${2:-}"; shift 2 ;;
    --wtl) WTL=1; shift ;;
    --xcode) XCODE=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) usage >&2; exit 1 ;;
  esac
done

say() { echo "==> $*"; }
warn() { echo "WARNING: $*" >&2; WARNINGS=$((WARNINGS + 1)); }
fail() { echo "ERROR: $*" >&2; exit 1; }
WARNINGS=0
OS="$(uname -s)"
case "$OS" in
  Darwin|Linux) ;;
  *) fail "$OS isn't supported here: on Windows follow the Windows build section of docs/development.md" ;;
esac

if command -v mise >/dev/null; then
  say "mise tools (mise.toml)"
  (cd "$ROOT" && mise trust --quiet && mise install)
  eval "$(cd "$ROOT" && mise env -s bash)"
else
  warn "mise not found (https://mise.jdx.dev): using cmake, ninja, python3 and xwin from PATH"
fi

if [ "$OS" = Darwin ]; then
  xcode-select -p >/dev/null 2>&1 || { xcode-select --install || true; fail "install the Xcode command line tools (a dialog opened), then run this again"; }
  if [ "$XCODE" = 1 ] && ! xcodebuild -version >/dev/null 2>&1; then
    warn "full Xcode is needed for xcodebuild: install it from the App Store, then sudo xcode-select -s /Applications/Xcode.app"
  fi
  command -v brew >/dev/null || fail "Homebrew is required: https://brew.sh"
  missing=""
  for f in llvm lld bash xwin; do brew list --formula "$f" >/dev/null 2>&1 || missing="$missing $f"; done
  if [ -n "$missing" ]; then say "Homebrew:$missing"; brew install --quiet $missing; fi
  for f in llvm lld; do PATH="$(brew --prefix "$f")/bin:$PATH"; done
else
  if ! command -v clang-cl >/dev/null || ! command -v lld-link >/dev/null; then
    say "LLVM (clang, lld, llvm)"
    if command -v pacman >/dev/null; then sudo pacman -S --needed --noconfirm clang lld llvm
    elif command -v apt-get >/dev/null; then
      codename="$(. /etc/os-release && echo "${VERSION_CODENAME:-}")"
      curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key | sudo tee /etc/apt/trusted.gpg.d/apt.llvm.org.asc >/dev/null
      echo "deb http://apt.llvm.org/$codename/ llvm-toolchain-$codename-$LLVM main" | sudo tee /etc/apt/sources.list.d/llvm.list >/dev/null
      sudo apt-get update -qq && sudo apt-get install -y -qq "clang-$LLVM" "lld-$LLVM" "llvm-$LLVM"
      for t in clang-cl lld-link llvm-rc llvm-mt llvm-lib; do
        if [ -x "/usr/lib/llvm-$LLVM/bin/$t" ]; then sudo ln -sf "/usr/lib/llvm-$LLVM/bin/$t" "/usr/local/bin/$t"; fi
      done
    elif command -v dnf >/dev/null; then sudo dnf install -y clang lld llvm
    else fail "no pacman, apt-get or dnf: install LLVM (clang-cl, lld-link) by hand"; fi
  fi
fi

for t in clang-cl lld-link llvm-rc llvm-mt; do
  command -v "$t" >/dev/null || warn "$t not on PATH"
done
if command -v clang-cl >/dev/null; then
  major="$(clang-cl --version | sed -n 's/.*version \([0-9][0-9]*\).*/\1/p' | head -1)"
  [ "${major:-0}" -ge 22 ] || warn "clang-cl is LLVM ${major:-?}: x64 needs 19+, ARM64EC 22+ (CI uses $LLVM)"
fi
for t in cmake ninja python3 git curl unzip; do command -v "$t" >/dev/null || warn "$t not on PATH"; done

if [ ! -f "$XWIN_DIR/crt/include/atlbase.h" ] || [ ! -d "$XWIN_DIR/crt/lib/x86" ] \
   || [ ! -d "$XWIN_DIR/crt/lib/x86_64" ] || [ ! -d "$XWIN_DIR/crt/lib/aarch64" ]; then
  command -v xwin >/dev/null || fail "xwin not on PATH (Linux: install mise, which pins it in mise.toml)"
  say "xwin splat: Windows SDK + CRT + ATL, x86 + x86_64 + aarch64 (about 1.5 GB) into $XWIN_DIR"
  xwin --accept-license --include-atl --arch x86,x86_64,aarch64 --cache-dir "$HOME/.cache/xwin" splat --output "$XWIN_DIR"
fi

SDK_TAG="$(grep -rh -A1 'repository: reupen/foobar2000-sdk-unmodified' "$ROOT/.github" 2>/dev/null | sed -n 's/^ *ref: *//p' | head -1)"
if [ "$OS" = Darwin ]; then SDK_DIR="$HOME/.local/share/foo_navidrome-sdk"; else SDK_DIR="$PARENT"; fi
if [ ! -d "$SDK_DIR/foobar2000/SDK" ] || [ ! -d "$SDK_DIR/pfc" ]; then
  say "foobar2000 SDK ${SDK_TAG:-(latest)} into $SDK_DIR"
  staging="$(mktemp -d)"
  trap 'rm -rf "$staging"' EXIT
  git -c advice.detachedHead=false clone --quiet --depth 1 ${SDK_TAG:+--branch "$SDK_TAG"} "$SDK_REPO" "$staging/sdk"
  mkdir -p "$SDK_DIR/foobar2000"
  for d in "$staging"/sdk/foobar2000/*/; do
    n="$(basename "$d")"
    [ -e "$SDK_DIR/foobar2000/$n" ] || mv "$d" "$SDK_DIR/foobar2000/$n"
  done
  for n in pfc libPPUI; do
    [ -e "$SDK_DIR/$n" ] || [ ! -d "$staging/sdk/$n" ] || mv "$staging/sdk/$n" "$SDK_DIR/$n"
  done
fi

for s in $SIBLINGS; do
  if [ ! -d "$PARENT/$s" ]; then
    say "sister repo $s into $PARENT/$s"
    git clone --quiet "$OWNER_URL/$s.git" "$PARENT/$s"
  fi
done

if [ "$WTL" = 1 ] && [ ! -f "$WTL_DIR/Include/atlapp.h" ]; then
  say "WTL 10 headers into $WTL_DIR"
  tmp="$(mktemp -d)"
  curl -fsSL -o "$tmp/wtl.zip" "$WTL_URL"
  unzip -oq "$tmp/wtl.zip" -d "$tmp/wtl"
  mkdir -p "$WTL_DIR"
  cp -R "$tmp/wtl/Include" "$WTL_DIR/"
  rm -rf "$tmp"
fi

say "ready: clang-cl $(command -v clang-cl || echo missing), cmake $(cmake --version 2>/dev/null | sed -n 's/cmake version //p'), xwin $XWIN_DIR, SDK $SDK_DIR"
[ "$WARNINGS" = 0 ] || echo "$WARNINGS warning(s) above" >&2
echo "Next: make help lists the targets (make test needs only the host compiler)"
