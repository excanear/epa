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

# Reconfigure whenever the defconfig changed since it was last applied.
DEFCONFIG="$BR2_EXTERNAL_EPA_PATH/configs/epa_qemu_x86_64_defconfig"
APPLIED="$BUILD_OUT/.epa-applied-defconfig"
if [ ! -f "$BUILD_OUT/.config" ] || ! cmp -s "$DEFCONFIG" "$APPLIED"; then
    echo "==> Configuring Buildroot (epa_qemu_x86_64_defconfig)..."
    make O="$BUILD_OUT" BR2_EXTERNAL="$BR2_EXTERNAL_EPA_PATH" epa_qemu_x86_64_defconfig
    # Buildroot never removes files from target/. Have it reassembled from the
    # packages already built, so that it matches the new configuration.
    if [ -d "$BUILD_OUT/target" ]; then
        rm -rf "${BUILD_OUT:?}/target"
        find "$BUILD_OUT/build" -maxdepth 2 -name .stamp_target_installed -delete
        rm -f "$BUILD_OUT"/build/host-gcc-final-*/.stamp_host_installed
    fi
    cp "$DEFCONFIG" "$APPLIED"
fi

# The same goes for the kernel config fragment, once a kernel has been built.
FRAGMENT="$REPO_ROOT/kernel/epa_qemu_defconfig"
APPLIED="$BUILD_OUT/.epa-applied-kernel-fragment"
if ! cmp -s "$FRAGMENT" "$APPLIED"; then
    if compgen -G "$BUILD_OUT/build/linux-[0-9]*/.stamp_built" >/dev/null; then
        echo "==> Kernel config changed, rebuilding the kernel..."
        make O="$BUILD_OUT" BR2_EXTERNAL="$BR2_EXTERNAL_EPA_PATH" linux-reconfigure
    fi
    cp "$FRAGMENT" "$APPLIED"
fi

# Buildroot does not track changes in local packages: drop the epa build dir so
# the package is always rebuilt from the current sources (takes seconds).
if compgen -G "$BUILD_OUT/build/epa-*" >/dev/null; then
    make O="$BUILD_OUT" BR2_EXTERNAL="$BR2_EXTERNAL_EPA_PATH" epa-dirclean
fi

echo "==> Building (this can take a while the first time)..."
make O="$BUILD_OUT" BR2_EXTERNAL="$BR2_EXTERNAL_EPA_PATH"

echo "==> Build complete. Images in $BUILD_OUT/images/"
