#!/usr/bin/env bash
# Boots epa-x86_64.iso like a real machine would: as a CD and as a USB drive, on
# BIOS and on UEFI. Arguments select some of bios-cd bios-usb uefi-cd uefi-usb.
set -euo pipefail

# shellcheck source=tests/smoke/lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

ISO="$IMAGES/epa-x86_64.iso"
OVMF=/usr/share/OVMF
[ -f "$ISO" ] || { echo "$ISO not found - run scripts/build.sh first." >&2; exit 1; }
(cd "$IMAGES" && sha256sum --quiet -c epa-x86_64.iso.sha256) || fail "ISO checksum mismatch"

# Press "s" in the GRUB menu (serial console) until the kernel shows up there.
pick_serial() {
    python3 - "$1" 2>/dev/null <<'PY' || true
import socket, sys
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.sendall(b"sendkey s\n")
s.settimeout(0.5)
s.recv(4096)
PY
    console_has "Linux version"
}

check() {
    local name="$1" args=(-m 512M -display none -vga std -serial stdio -no-reboot)
    case "$name" in
        uefi-*)
            cp "$OVMF/OVMF_VARS_4M.fd" "$WORK/$name.fd"
            args+=(-machine q35
                -drive "if=pflash,format=raw,unit=0,readonly=on,file=$OVMF/OVMF_CODE_4M.fd"
                -drive "if=pflash,format=raw,unit=1,file=$WORK/$name.fd") ;;
    esac
    case "$name" in
        *-cd) args+=(-cdrom "$ISO") ;;
        *-usb) args+=(-device qemu-xhci -drive "file=$ISO,if=none,id=stick,format=raw,snapshot=on"
            -device usb-storage,drive=stick,removable=on,bootindex=0) ;;
    esac

    # The machine's own disk, which must stay as it is.
    head -c 16M /dev/urandom >"$WORK/$name.img"
    (cd "$WORK" && sha256sum "$name.img" >"$name.sha256")
    args+=(-drive "file=$WORK/$name.img,if=none,id=own,format=raw,snapshot=off"
        -device nvme,drive=own,serial=OWNDISK)

    SECONDS=0
    launch "$name" qemu-system-x86_64 "${args[@]}" -monitor "unix:$WORK/$name.mon,server,nowait"
    wait_for "the kernel" pick_serial "$WORK/$name.mon"
    wait_for "the epa# prompt" console_has "epa# "
    run_json "system info" "$WORK/$name-system.json"
    run_json "firmware info" "$WORK/$name-firmware.json"
    run_json "hardware disk" "$WORK/$name-disk.json"
    python3 - "$WORK/$name" "$name" <<'PY' || fail "unexpected facts, see above"
import json, sys
system, firmware, disk = (json.load(open(f"{sys.argv[1]}-{m}.json"))
                          for m in ("system", "firmware", "disk"))
kinds = {m["type"] for m in system["mounts"]}
ok = (kinds <= {"rootfs", "tmpfs", "ramfs", "proc", "sysfs", "devtmpfs", "efivarfs"}
      and (firmware["boot_mode"] == "UEFI") == sys.argv[2].startswith("uefi")
      and any(d["serial"] == "OWNDISK" for d in disk["disks"]))
if not ok:
    sys.exit(json.dumps([system, firmware, disk], indent=2))
PY
    send "report json"
    wait_for "the report" console_has "lost at power off"
    finish "exit" "shell exited, powering off"
    (cd "$WORK" && sha256sum --quiet -c "$name.sha256") || fail "the machine's disk was modified"
    echo "ok: $name (${SECONDS}s)"
}

[ $# -gt 0 ] || set -- bios-cd bios-usb uefi-cd uefi-usb
for name in "$@"; do check "$name"; done
echo "PASS"
