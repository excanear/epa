# Building EPA

## Prerequisites

EPA is built with [Buildroot](https://buildroot.org/), which requires a Linux host. On Windows,
use WSL2 (Ubuntu recommended).

Host packages needed (Ubuntu/Debian): `build-essential cmake git bc rsync cpio unzip wget
libncurses-dev qemu-system-x86`.

The project directory path **must not contain spaces** - this is a hard Buildroot requirement
(its kconfig/make tooling breaks on space-containing paths).

## Build

```
make setup   # one-time: init the Buildroot submodule, check host tools
make build   # configure (first run only) + build kernel, toolchain, rootfs
make run     # boot the result in QEMU, drops into epa#
```

`make run` builds first if no image exists yet, so `make build` is optional - `make run` alone is
enough for day-to-day use.

Build output goes to `build/` (gitignored). Images end up at `build/images/bzImage` and
`build/images/rootfs.ext2`, for QEMU, and the bootable ISO at `build/images/epa-x86_64.iso`: see
[iso.md](iso.md).

### Repo on a Windows drive (WSL2)

Building under `/mnt/*` is slow and case-insensitive. Keep the repo there if you like, but put
Buildroot and the build output on the WSL filesystem:

```
export EPA_BUILDROOT_DIR=~/epa-buildroot   # checkout of the pinned third_party/buildroot commit
export EPA_BUILD_DIR=~/epa-build
```

All scripts honour both variables. `make clean` only removes the in-repo `build/`.

## Tests

`make test` runs all suites (`make -j3 test` in parallel):

- `make test-unit` builds the C code for the host with ASan/UBSan and runs `tests/unit/`. It needs
  neither Buildroot nor QEMU.
- `make test-smoke` boots the built image in QEMU, runs commands at `epa#` and checks `exit` and
  `reboot`. Run `make build` first: it tests the image as last built. Needs `python3`.
- `make test-iso` boots the ISO as a CD and as a USB drive, on BIOS and UEFI. Needs `ovmf`.
- `make test-uefi` boots the same image on UEFI firmware with a TPM 2.0, with Secure Boot off and
  on. Needs the `ovmf` and `swtpm` packages.

 `EPA_SMOKE_TIMEOUT` (seconds, default 60) bounds the whole run.

## Rebuilding after C source changes

Editing files under `core/`, `cli/`, or `modules/` and re-running `make build` triggers an
incremental rebuild of just the `epa` package (`scripts/build.sh` calls `epa-dirclean`, since
Buildroot does not track changes in local packages by itself) - no full kernel/toolchain rebuild needed.

## Rebuilding after configuration changes

`make build` re-applies the defconfig and the kernel config fragment when they change, and new packages are built automatically.
A changed defconfig also reassembles the root filesystem, so removed packages do disappear. Changes
to the toolchain options (`BR2_TOOLCHAIN_*`) need a full rebuild: delete the build directory first.

## Troubleshooting

- **"No rule to make target ..._defconfig"**: the project path contains a space, or `BR2_EXTERNAL`
  wasn't passed through. Verify `pwd` has no spaces.
- **QEMU exits immediately**: check `build/images/bzImage` and `build/images/rootfs.ext2` exist;
  re-run `make build`.
