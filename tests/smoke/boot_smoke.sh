#!/usr/bin/env bash
# Boots the built image in QEMU and drives the serial console:
# wait for epa#, run help, run exit, expect the VM to power itself off.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TIMEOUT="${EPA_SMOKE_TIMEOUT:-120}"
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

mkfifo "$WORK/in"
exec 3<>"$WORK/in"
# -snapshot: never modify the built rootfs image.
bash "$REPO_ROOT/boot/qemu-run.sh" -snapshot <"$WORK/in" >"$LOG" 2>&1 &
QEMU_PID=$!

wait_for "the epa# prompt" console_has "epa# "
echo "ok: booted to epa# (${SECONDS}s)"
printf 'help\n' >&3
wait_for "help output" console_has "available commands:"
echo "ok: help"
printf 'exit\n' >&3
wait_for "shutdown message" console_has "shell exited, powering off"
wait_for "power off" qemu_gone
wait "$QEMU_PID" || fail "QEMU exited with an error"
QEMU_PID=""
if console_has "Kernel panic"; then fail "kernel panic"; fi
echo "ok: powered off"
echo "PASS (${SECONDS}s)"
