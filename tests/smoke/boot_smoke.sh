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

# boot <name> [extra QEMU arguments]
boot() {
    LOG="$WORK/$1.log"
    mkfifo "$WORK/$1.in"
    exec 3<>"$WORK/$1.in"
    bash "$REPO_ROOT/boot/qemu-run.sh" "${@:2}" <"$WORK/$1.in" >"$LOG" 2>&1 &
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

# Disks standing in for the machine under audit. snapshot=off: writes would
# reach the files, so that the checksum proves there were none.
for d in sata nvme; do head -c 16M /dev/urandom >"$WORK/$d.img"; done
sha256sum "$WORK"/*.img >"$WORK/disks.sha256"
drive() { echo "file=$WORK/$1.img,if=none,id=$1,format=raw,snapshot=off"; }

# The report has to be read back afterwards: boot a copy of the image.
cp --sparse=always "${EPA_BUILD_DIR:-$REPO_ROOT/build}/images/rootfs.ext2" "$WORK/rootfs.ext2"
export EPA_ROOTFS="$WORK/rootfs.ext2"

boot first \
    -device ahci,id=ahci -drive "$(drive sata)" -device ide-hd,bus=ahci.0,drive=sata,serial=EPASATA1 \
    -drive "$(drive nvme)" -device nvme,drive=nvme,serial=EPANVME1 \
    -device qemu-xhci -device usb-tablet
send "help"
wait_for "help output" console_has "available commands:"
echo "ok: help"

send "hardware cpu"
wait_for "CPU facts" console_has "logical cpus online"
wait_for "CPU vulnerabilities" console_has "spectre v2"
echo "ok: hardware cpu"

# Runs each module with --json and saves the object it prints.
modules=("hardware cpu" "hardware memory" "hardware pci" "hardware usb" "hardware disk"
         "firmware info" "system info")
for module in "${modules[@]}"; do
    offset=$(stat -c %s "$LOG")
    json_done() { tail -c "+$((offset + 1))" "$LOG" | tr -d '\r' | grep -qx '}'; }
    send "$module --json"
    wait_for "JSON from $module" json_done
    tail -c "+$((offset + 1))" "$LOG" | tr -d '\r' | sed -n '/^{$/,/^}$/p' >"$WORK/${module/ /-}.json"
done
python3 - "$WORK" <<'PY' || fail "unexpected facts, see above"
import json, sys
cpu, memory, pci, usb, disk, firmware, system = (
    json.load(open(f"{sys.argv[1]}/{m}.json")) for m in (
        "hardware-cpu", "hardware-memory", "hardware-pci", "hardware-usb", "hardware-disk",
        "firmware-info", "system-info"))

def check(ok, what, data):
    if not ok:
        sys.exit(f"{what}:\n{json.dumps(data, indent=2)}")

check(cpu["logical_cpus_online"] >= 1 and cpu["running_in_vm"] is True, "cpu", cpu)
check(memory["installed_bytes"] == 512 << 20, "installed memory", memory)
check(0 < memory["usable_bytes"] < memory["installed_bytes"], "usable memory", memory)
drivers = {d["class"]: d["driver"] for d in pci["devices"]}
check(drivers.get("SATA controller") == "ahci" and drivers.get("NVMe controller") == "nvme",
      "pci drivers", pci)
check(any("Tablet" in str(d["product"]) and d["interfaces"][0]["driver"] == "usbhid"
          for d in usb["devices"]), "usb tablet", usb)
disks = {d["serial"]: d for d in disk["disks"] if isinstance(d["serial"], str)}
for serial, bus in (("EPASATA1", "ATA"), ("EPANVME1", "NVMe")):
    d = disks.get(serial, {})
    check(d.get("bus") == bus and d["size_bytes"] == 16 << 20, serial, disk)
    check(d["smart"].get("health") == "passed", f"{serial} SMART", d)
check(firmware["boot_mode"] == "Legacy BIOS" and firmware["bios"]["vendor"] == "SeaBIOS"
      and "FACP" in firmware["acpi_tables"], "firmware", firmware)
check(system["hostname"] == "epa-node" and any(m["target"] == "/" for m in system["mounts"]),
      "system", system)
PY
echo "ok: all modules (--json)"

send "config show"
wait_for "configuration" console_has "output dir"
echo "ok: config show"
send "report json"
wait_for "report" console_has "SHA-256: "
finish "exit" "shell exited, powering off"
sha256sum --quiet -c "$WORK/disks.sha256" || fail "a target disk was modified"
echo "ok: target disks untouched"

debugfs="${EPA_BUILD_DIR:-$REPO_ROOT/build}/host/sbin/debugfs"
"$debugfs" -R "rdump /var/reports $WORK" "$EPA_ROOTFS" 2>/dev/null
(cd "$WORK/reports" && sha256sum --quiet -c ./*.sha256) || fail "report checksum mismatch"
python3 - "$WORK"/reports/*.json <<'PY' || fail "unexpected report"
import json, sys
report = json.load(open(sys.argv[1]))
assert list(report) == ["report", "hardware", "firmware", "system"], list(report)
assert list(report["hardware"]) == ["cpu", "memory", "pci", "usb", "disk"], list(report["hardware"])
assert any(d["serial"] == "EPASATA1" for d in report["hardware"]["disk"]["disks"])
PY
echo "ok: report json, checksum verified"

boot second -snapshot
finish "reboot" "shell exited, rebooting" # QEMU runs with -no-reboot
echo "PASS (${SECONDS}s)"
