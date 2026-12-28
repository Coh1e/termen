#!/bin/sh
set -eu
HOME=$(mktemp -d /tmp/termole-wm-test.XXXXXXXX)
export HOME
export TERMOLE_WM_LOG="$HOME/probe.log"

export XDG_CONFIG_HOME="$HOME/.config"
wm=$1
term=$2
probe=$3
cfg=$4
"$wm" -no-slit -no-toolbar >"$HOME/wm.log" 2>&1 &
pid=$!
cleanup() {
    kill "$pid" 2>/dev/null || true
    wait "$pid" || true
    case "$HOME" in /tmp/termole-wm-test.????????) rm -rf -- "$HOME" ;; esac
}
trap cleanup EXIT
"$probe" ready || { cat "$HOME/wm.log"; exit 1; }
timeout 10 "$term" -c "$cfg" -e "$probe" fullscreen || { cat "$TERMOLE_WM_LOG"; tail "$HOME/wm.log"; exit 1; }
timeout 10 "$term" -c "$cfg" -m -e "$probe" keyboard || { cat "$TERMOLE_WM_LOG"; tail "$HOME/wm.log"; exit 1; }
timeout 10 "$term" -c "$cfg" -m -e "$probe" maximized || { cat "$TERMOLE_WM_LOG"; tail "$HOME/wm.log"; exit 1; }
timeout 10 "$term" -c "$cfg" -m -o csd.hide-when-maximized=true -e "$probe" hidden || { cat "$TERMOLE_WM_LOG"; tail "$HOME/wm.log"; exit 1; }
timeout 10 "$term" -c "$cfg" -m -o csd.preferred=none -e "$probe" undecorated || { cat "$TERMOLE_WM_LOG"; tail "$HOME/wm.log"; exit 1; }
cat "$TERMOLE_WM_LOG"
