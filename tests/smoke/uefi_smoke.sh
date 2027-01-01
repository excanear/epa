#!/usr/bin/env bash
# Boots the built image on UEFI firmware (OVMF) with an emulated TPM 2.0
# (swtpm), with Secure Boot off and on, and checks `firmware info`.
set -euo pipefail

# shellcheck source=tests/smoke/lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

OVMF=/usr/share/OVMF
for need in "$OVMF/OVMF_CODE_4M.secboot.fd" "$OVMF/OVMF_VARS_4M.ms.fd" "$(command -v swtpm || echo swtpm)"; do
    [ -e "$need" ] || { echo "$need not found - install ovmf and swtpm." >&2; exit 1; }
done

# check <name> <variable store> <TPM interface> <expected secure_boot>
check() {
    cp "$OVMF/$2" "$WORK/$1.fd"
    mkdir "$WORK/$1-tpm"
    swtpm socket --tpm2 --tpmstate dir="$WORK/$1-tpm" --ctrl type=unixio,path="$WORK/$1.sock" \
        --daemon --terminate
    boot "$1" -snapshot -machine q35,smm=on \
        -global driver=cfi.pflash01,property=secure,value=on \
        -drive "if=pflash,format=raw,unit=0,readonly=on,file=$OVMF/OVMF_CODE_4M.secboot.fd" \
        -drive "if=pflash,format=raw,unit=1,file=$WORK/$1.fd" \
        -chardev "socket,id=tpm,path=$WORK/$1.sock" -tpmdev emulator,id=tpm0,chardev=tpm \
        -device "$3,tpmdev=tpm0"
    run_json "firmware info" "$WORK/$1.json"
    run_json "system info" "$WORK/$1-system.json"
    python3 - "$WORK/$1.json" "$WORK/$1-system.json" "$4" <<'PY' || fail "unexpected facts, see above"
import json, sys
firmware, system = (json.load(open(p)) for p in sys.argv[1:3])
secure = sys.argv[3] == "on"
efivars = [m for m in system["mounts"] if m["type"] == "efivarfs"]
ok = (firmware["boot_mode"] == "UEFI" and firmware["secure_boot"] is secure
      and firmware["secure_boot_setup_mode"] is (not secure)
      and firmware["tpm"] == {"present": True, "version": "2.0"}
      and len(efivars) == 1 and efivars[0]["read_only"])
if not ok:
    sys.exit(json.dumps([firmware, system], indent=2))
PY
    finish "exit" "shell exited, powering off"
    echo "ok: UEFI, $3, Secure Boot $4"
}

check plain OVMF_VARS_4M.fd tpm-crb off
check secure OVMF_VARS_4M.ms.fd tpm-tis on
echo "PASS (${SECONDS}s)"
