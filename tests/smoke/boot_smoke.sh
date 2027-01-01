#!/usr/bin/env bash
# Boots the built image in QEMU and drives the serial console:
# runs commands at epa#, then expects exit and reboot to stop the VM cleanly.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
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

boot() {
    LOG="$WORK/$1.log"
    mkfifo "$WORK/$1.in"
    exec 3<>"$WORK/$1.in"
    # -snapshot: never modify the built rootfs image.
    bash "$REPO_ROOT/boot/qemu-run.sh" -snapshot <"$WORK/$1.in" >"$LOG" 2>&1 &
    QEMU_PID=$!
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

boot first
send "help"
wait_for "help output" console_has "available commands:"
echo "ok: help"

send "hardware cpu"
wait_for "CPU facts" console_has "logical cpus online"
wait_for "CPU vulnerabilities" console_has "spectre v2"
echo "ok: hardware cpu"

send "hardware cpu --json"
json_done() { tr -d '\r' <"$LOG" | grep -qx '}'; }
wait_for "JSON output" json_done
tr -d '\r' <"$LOG" | sed -n '/^{$/,/^}$/p' >"$WORK/cpu.json"
python3 - "$WORK/cpu.json" <<'PY' || fail "invalid JSON from hardware cpu --json"
import json, sys
cpu = json.load(open(sys.argv[1]))
assert cpu["logical_cpus_online"] >= 1 and cpu["running_in_vm"] is True, cpu
PY
echo "ok: hardware cpu --json"
finish "exit" "shell exited, powering off"

boot second
finish "reboot" "shell exited, rebooting" # QEMU runs with -no-reboot
echo "PASS (${SECONDS}s)"
