#!/bin/sh
set -eu
app=$1
dir=$(mktemp -d)
file="$dir/托管 ready.pid"
owner=
cleanup() {
    if [ -n "$owner" ]; then kill "$owner" 2>/dev/null || true; wait "$owner" || true; fi
    rm -f "$file" "$dir/owned" "$dir/stream"
    rmdir "$dir"
}
trap cleanup EXIT
for mode in file stdout stderr replacement; do
    case $mode in
        file|replacement) "$app" -p "$file" -s & ;;
        stdout) "$app" --server -S --print-pid=1 >"$dir/stream" & ;;
        stderr) "$app" --server --print-pid 2 2>"$dir/stream" & ;;
    esac
    owner=$!
    ready=$file
    case $mode in stdout|stderr) ready="$dir/stream" ;; esac
    i=0
    while [ ! -s "$ready" ]; do
        kill -0 "$owner"
        i=$((i+1))
        [ "$i" -lt 200 ]
        sleep 0.01
    done
    printf '%s\n' "$owner" | cmp - "$ready"
    if [ "$(uname -s)" = Linux ] && [ "$ready" = "$dir/stream" ]; then
        # The write can become visible just before dup2 releases the file.
        # Inspect all descriptors so a retained duplicate also fails the test.
        while :; do
            kill -0 "$owner"
            [ -r "/proc/$owner/fd" ]
            held=0
            for fd in /proc/"$owner"/fd/*; do
                if [ "$fd" -ef "$ready" ]; then held=1; break; fi
            done
            [ "$held" = 1 ] || break
            i=$((i+1))
            [ "$i" -lt 200 ] || exit 1
            sleep 0.01
        done
    fi
    for n in 1 2 3; do [ "$("$app" cli list --server "$owner")" = '[]' ]; done
    if [ "$mode" = file ]; then
        rc=0
        "$app" --server --print-pid "$file" || rc=$?
        [ "$rc" = 1 ] && [ "$(cat "$file")" = "$owner" ] || exit 1
    elif [ "$mode" = replacement ]; then
        mv "$file" "$dir/owned"
        echo unrelated >"$file"
    fi
    kill "$owner"
    wait "$owner"
    old=$owner
    owner=
    if [ "$mode" = replacement ]; then
        [ "$(cat "$file")" = unrelated ]
    else
        [ ! -e "$file" ]
    fi
    if "$app" cli list --server "$old"; then exit 1; fi
    rm -f "$dir/stream"
done
