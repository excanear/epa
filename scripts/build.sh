#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# Both can live outside the repo (e.g. on WSL's ext4 when the repo is on /mnt/*).
BUILDROOT_DIR="${EPA_BUILDROOT_DIR:-$REPO_ROOT/third_party/buildroot}"
BUILD_OUT="${EPA_BUILD_DIR:-$REPO_ROOT/build}"
BR2_EXTERNAL_EPA_PATH="$REPO_ROOT/br2-external"

# Buildroot refuses to run if PATH contains spaces. On WSL, PATH usually
# includes interop entries from Windows (e.g. "C:\Program Files\...") which
# break this. Strip any PATH entry containing a space.
CLEAN_PATH="$(printf '%s' "$PATH" | tr ':' '\n' | grep -v ' ' | paste -sd: -)"
export PATH="$CLEAN_PATH"

cd "$BUILDROOT_DIR"

if [ ! -f "$BUILD_OUT/.config" ]; then
    echo "==> Configuring Buildroot (epa_qemu_x86_64_defconfig)..."
    make O="$BUILD_OUT" BR2_EXTERNAL="$BR2_EXTERNAL_EPA_PATH" epa_qemu_x86_64_defconfig
fi

# Buildroot does not track changes in local packages: once epa has been built,
# it has to be told explicitly to re-sync and rebuild it.
if compgen -G "$BUILD_OUT/build/epa-*/.stamp_rsynced" >/dev/null; then
    echo "==> Rebuilding epa from current sources..."
    make O="$BUILD_OUT" BR2_EXTERNAL="$BR2_EXTERNAL_EPA_PATH" epa-rebuild
fi

echo "==> Building (this can take a while the first time)..."
make O="$BUILD_OUT" BR2_EXTERNAL="$BR2_EXTERNAL_EPA_PATH"

echo "==> Build complete. Images in $BUILD_OUT/images/"
