# Shared by the smoke tests: boots the image in QEMU and drives its serial console.
# shellcheck shell=bash
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
IMAGES="${EPA_BUILD_DIR:-$REPO_ROOT/build}/images"
TIMEOUT="${EPA_SMOKE_TIMEOUT:-60}"
WORK="$(mktemp -d)"
LOG="$WORK/console.log"
QEMU_PID=""

cleanup() {
    if [ -n "$QEMU_PID" ]; then kill "$QEMU_PID" 2>/dev/null || true; fi
    rm -rf "$WORK"
}
trap cleanup EXIT

fail() {
    echo "FAIL: $1" >&2
    echo "--- last console output ---" >&2
    tail -n 40 "$LOG" >&2 || true
    exit 1
}

# wait_for <description> <command...>: poll until the command succeeds.
wait_for() {
    local what="$1"; shift
    until "$@"; do
        [ "$SECONDS" -lt "$TIMEOUT" ] || fail "timed out waiting for $what"
        if ! kill -0 "$QEMU_PID" 2>/dev/null; then
            "$@" && return 0
            fail "QEMU exited while waiting for $what"
        fi
        sleep 0.2
    done
}
console_has() { grep -aqF -- "$1" "$LOG"; }
qemu_gone() { ! kill -0 "$QEMU_PID" 2>/dev/null; }

send() { printf '%s\n' "$1" >&3; }

# launch <name> <command...>: starts a QEMU with its serial port on stdin/stdout.
launch() {
    LOG="$WORK/$1.log"
    mkfifo "$WORK/$1.in"
    exec 3<>"$WORK/$1.in"
    "${@:2}" <"$WORK/$1.in" >"$LOG" 2>&1 &
    QEMU_PID=$!
}

# boot <name> [extra QEMU arguments]: boots kernel and root filesystem directly.
boot() {
    launch "$1" bash "$REPO_ROOT/boot/qemu-run.sh" "${@:2}"
    wait_for "the epa# prompt" console_has "epa# "
    echo "ok: booted to epa# (${SECONDS}s)"
}

# finish <command> <expected log message>
finish() {
    send "$1"
    wait_for "shutdown message" console_has "$2"
    wait_for "QEMU to stop" qemu_gone
    wait "$QEMU_PID" || fail "QEMU exited with an error"
    QEMU_PID=""
    if console_has "Kernel panic"; then fail "kernel panic"; fi
    if console_has "shell crashed"; then fail "the shell crashed"; fi
    echo "ok: $1"
}

# run_json <area module> <file>: runs a module with --json, saves what it prints.
run_json() {
    local offset
    offset=$(stat -c %s "$LOG")
    json_done() { tail -c "+$((offset + 1))" "$LOG" | tr -d '\r' | grep -qx '}'; }
    send "$1 --json"
    wait_for "JSON from $1" json_done
    tail -c "+$((offset + 1))" "$LOG" | tr -d '\r' | sed -n '/^{$/,/^}$/p' >"$2"
}
