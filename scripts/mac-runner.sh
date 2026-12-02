#!/usr/bin/env bash
set -euo pipefail

OWNER=${MAC_RUNNER_OWNER:-santiagorod92}
REPOS=(${MAC_RUNNER_REPOS:-foo_js_panel foo_ui_panels foo_navidrome})
RUNNER_USER=${MAC_RUNNER_USER:-ghrunner}
LABEL=mac-local
RUNNER_HOME=/Users/$RUNNER_USER
BASE=$RUNNER_HOME/actions-runner
PLIST_PREFIX=com.github.actions-runner
RUNNER_PATH=/opt/homebrew/bin:/opt/homebrew/sbin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin

usage() {
    cat <<EOF
usage: $(basename "$0") <command>

  install   create the '$RUNNER_USER' macOS user (hidden, no admin), install one GitHub
            Actions runner per repo (${REPOS[*]}) under $BASE with the labels
            self-hosted, macOS, ARM64, $LABEL, start each as a LaunchDaemon running as
            '$RUNNER_USER', and require approval for every fork PR workflow
  status    the LaunchDaemons and what GitHub says about each runner
  remove    unregister the runners and remove their LaunchDaemons (the user stays;
            'remove --user' deletes it and its home too)

needs: sudo, gh (logged in with admin on the repos), Xcode, Homebrew cmake + ninja
EOF
}

as_runner() { sudo -u "$RUNNER_USER" -H env PATH="$RUNNER_PATH" "$@"; }
plist_path() { echo "/Library/LaunchDaemons/$PLIST_PREFIX.$1.plist"; }

create_user() {
    if id -u "$RUNNER_USER" >/dev/null 2>&1; then
        echo "user $RUNNER_USER exists"
        return
    fi
    sudo sysadminctl -addUser "$RUNNER_USER" -fullName "GitHub Actions runner" -shell /bin/zsh \
        -home "$RUNNER_HOME" -password "$(openssl rand -base64 24)"
    sudo createhomedir -c -u "$RUNNER_USER" >/dev/null
    sudo dscl . -create "/Users/$RUNNER_USER" IsHidden 1
    sudo chmod 700 "$RUNNER_HOME"
    echo "user $RUNNER_USER created"
}

fetch_runner() {
    local release version sha tarball
    release=$(gh api repos/actions/runner/releases/latest)
    version=$(jq -r .tag_name <<<"$release" | sed 's/^v//')
    sha=$(jq -r .body <<<"$release" | sed -n 's/.*BEGIN SHA osx-arm64 -->\([0-9a-f]*\)<.*/\1/p' | head -1)
    [ -n "$sha" ] || { echo "no osx-arm64 checksum in the runner v$version release notes" >&2; exit 1; }
    tarball=$BASE/actions-runner-osx-arm64-$version.tar.gz
    as_runner mkdir -p "$BASE"
    if ! sudo test -f "$tarball"; then
        as_runner curl -fsSL -o "$tarball" \
            "https://github.com/actions/runner/releases/download/v$version/actions-runner-osx-arm64-$version.tar.gz"
    fi
    if [ "$(sudo shasum -a 256 "$tarball" | cut -d' ' -f1)" != "$sha" ]; then
        sudo rm -f "$tarball"
        echo "checksum mismatch for runner v$version" >&2
        exit 1
    fi
    echo "$tarball"
}

write_plist() {
    local repo=$1 dir=$BASE/$1 tmp
    tmp=$(mktemp)
    cat >"$tmp" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>Label</key><string>$PLIST_PREFIX.$repo</string>
  <key>UserName</key><string>$RUNNER_USER</string>
  <key>ProgramArguments</key><array><string>$dir/run.sh</string></array>
  <key>WorkingDirectory</key><string>$dir</string>
  <key>RunAtLoad</key><true/>
  <key>KeepAlive</key><true/>
  <key>ProcessType</key><string>Interactive</string>
  <key>EnvironmentVariables</key>
  <dict>
    <key>HOME</key><string>$RUNNER_HOME</string>
    <key>PATH</key><string>$RUNNER_PATH</string>
  </dict>
  <key>StandardOutPath</key><string>$dir/launchd.log</string>
  <key>StandardErrorPath</key><string>$dir/launchd.log</string>
</dict>
</plist>
EOF
    sudo install -m 644 -o root -g wheel "$tmp" "$(plist_path "$repo")"
    rm -f "$tmp"
}

install_repo() {
    local repo=$1 tarball=$2 dir=$BASE/$1 token
    sudo launchctl bootout "system/$PLIST_PREFIX.$repo" 2>/dev/null || true
    if ! sudo test -f "$dir/.runner"; then
        as_runner mkdir -p "$dir"
        as_runner tar -xzf "$tarball" -C "$dir"
        token=$(gh api -X POST "repos/$OWNER/$repo/actions/runners/registration-token" --jq .token)
        as_runner bash -c "cd '$dir' && ./config.sh --unattended --replace --url 'https://github.com/$OWNER/$repo' \
            --token '$token' --name '$(scutil --get LocalHostName)-$repo' --labels '$LABEL' --work _work" >/dev/null
    fi
    as_runner bash -c "printf '%s\n' '$RUNNER_PATH' > '$dir/.path'"
    write_plist "$repo"
    sudo launchctl bootstrap system "$(plist_path "$repo")"
    echo "runner for $repo installed and started"
}

require_fork_approval() {
    gh api -X PUT "repos/$OWNER/$1/actions/permissions/fork-pr-contributor-approval" \
        -f approval_policy=all_external_contributors >/dev/null
    echo "$1: fork PR workflows need approval for every external contributor"
}

cmd_install() {
    sudo -v
    create_user
    local tarball
    tarball=$(fetch_runner)
    for repo in "${REPOS[@]}"; do
        install_repo "$repo" "$tarball"
        require_fork_approval "$repo"
    done
    cmd_status
}

cmd_status() {
    for repo in "${REPOS[@]}"; do
        local state
        state=$(sudo launchctl print "system/$PLIST_PREFIX.$repo" 2>/dev/null | awk '/^\tstate =/{print $3; exit}')
        printf '%-14s launchd: %-8s github: ' "$repo" "${state:-absent}"
        gh api "repos/$OWNER/$repo/actions/runners" \
            --jq "[.runners[] | select(.labels[].name == \"$LABEL\") | \"\(.name) \(.status)\(if .busy then \" busy\" else \"\" end)\"] | unique | join(\", \") | if . == \"\" then \"not registered\" else . end"
    done
}

cmd_remove() {
    sudo -v
    for repo in "${REPOS[@]}"; do
        local dir=$BASE/$repo token
        sudo launchctl bootout "system/$PLIST_PREFIX.$repo" 2>/dev/null || true
        sudo rm -f "$(plist_path "$repo")"
        if sudo test -x "$dir/config.sh"; then
            token=$(gh api -X POST "repos/$OWNER/$repo/actions/runners/remove-token" --jq .token)
            as_runner bash -c "cd '$dir' && ./config.sh remove --token '$token'" >/dev/null || true
        fi
        sudo rm -rf "$dir"
        echo "runner for $repo removed"
    done
    if [ "${1:-}" = "--user" ] && id -u "$RUNNER_USER" >/dev/null 2>&1; then
        sudo sysadminctl -deleteUser "$RUNNER_USER"
        echo "user $RUNNER_USER deleted"
    fi
}

case "${1:-}" in
    install) cmd_install ;;
    status) cmd_status ;;
    remove) shift; cmd_remove "$@" ;;
    *) usage; exit 1 ;;
esac
