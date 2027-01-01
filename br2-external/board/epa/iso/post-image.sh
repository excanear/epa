#!/usr/bin/env bash
# Called by Buildroot once all images exist. Puts kernel and initramfs into
# epa-x86_64.iso, which boots from CD/DVD and, written as is, from a USB drive,
# on both BIOS and UEFI machines.
set -euo pipefail

IMAGES="$1"
BOARD="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export PATH="$HOST_DIR/bin:$HOST_DIR/sbin:$PATH"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
ISO="$WORK/iso"
mkdir -p "$ISO/epa" "$ISO/boot/grub"
cp "$IMAGES/bzImage" "$IMAGES/rootfs.cpio.gz" "$ISO/epa/"
echo "EPA live medium" >"$ISO/epa/epa-live.id"
cp "$BOARD/grub.cfg" "$ISO/boot/grub/grub.cfg"
cp "$IMAGES/grub-eltorito.img" "$ISO/boot/grub/eltorito.img"

# EFI system partition with GRUB, appended after the ISO filesystem.
mkfs.vfat -C -n EPA-EFI "$WORK/efi.img" 4096 >/dev/null
mmd -i "$WORK/efi.img" ::/EFI ::/EFI/BOOT
mcopy -i "$WORK/efi.img" "$IMAGES/efi-part/EFI/BOOT/bootx64.efi" ::/EFI/BOOT/BOOTX64.EFI

HYBRID_MBR="$(echo "$BUILD_DIR"/grub2-*/build-i386-pc/grub-core/boot_hybrid.img)"
OUT="$IMAGES/epa-x86_64.iso"
rm -f "$OUT" "$OUT.sha256"
xorriso -as mkisofs -quiet -r -V EPA -o "$OUT" \
    --grub2-mbr "$HYBRID_MBR" -partition_offset 16 --mbr-force-bootable \
    -append_partition 2 C12A7328-F81F-11D2-BA4B-00A0C93EC93B "$WORK/efi.img" \
    -appended_part_as_gpt -iso_mbr_part_type EBD0A0A2-B9E5-4433-87C0-68B6B72699C7 \
    -c /boot/boot.cat \
    -b /boot/grub/eltorito.img -no-emul-boot -boot-load-size 4 -boot-info-table \
    --grub2-boot-info \
    -eltorito-alt-boot -e --interval:appended_partition_2:all:: -no-emul-boot \
    "$ISO"
(cd "$IMAGES" && sha256sum epa-x86_64.iso >epa-x86_64.iso.sha256)
echo "==> $OUT"
