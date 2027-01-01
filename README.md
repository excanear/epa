<div align="center">

# Excanear Portable Appliance (EPA)

**A small, CLI-only Linux that boots from a USB drive or CD and tells you exactly what a machine is made of.**

[![CI](https://github.com/excanear/epa/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/excanear/epa/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/excanear/epa)](https://github.com/excanear/epa/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-x86__64-lightgrey.svg)](docs/iso.md)
[![Language](https://img.shields.io/badge/language-C-informational.svg)](core/)

[Download](#download) · [Commands](#commands) · [Reports](#reports) · [Build](#build-from-source) · [Roadmap](#status-and-roadmap)

</div>

---

EPA boots straight into its own shell: no login, no desktop, no systemd. It is for incident
responders, auditors and technicians who need a hardware, firmware and system inventory from a
minimal, disposable environment, without relying on the operating system installed on the machine.

![Output of hardware cpu on the EPA screen](docs/images/hardware-cpu.png)

- **Leaves the machine alone.** Runs from memory; no disk of the machine is mounted or written to.
- **Small.** A 22 MB ISO for both BIOS and UEFI.
- **Does not guess.** What cannot be read is shown as `not available`, with the reason.
- **Text or JSON.** Every module prints for people or, with `--json`, for programs.
- **Little inside.** EPA's own C program is PID 1 and the only shell. The one external tool is
  `smartctl`, for disk health.

## Download

Get `epa-x86_64.iso` and `epa-x86_64.iso.sha256` from the
[latest release](https://github.com/excanear/epa/releases/latest), then check the download:

```sh
sha256sum -c epa-x86_64.iso.sha256                  # Linux
Get-FileHash epa-x86_64.iso -Algorithm SHA256       # Windows PowerShell: compare with the .sha256 file
```

You need a 64-bit x86 machine with 512 MB of RAM and **Secure Boot turned off**, as the ISO is not
signed.

| To boot | Do this |
|---|---|
| A real machine | Write the ISO to a USB drive with [balenaEtcher](https://etcher.balena.io), `dd`, or [Rufus](https://rufus.ie) in *DD image* mode. **This erases the whole drive.** Then pick the drive in the machine's boot menu, often F12, F11, F8 or Esc. |
| A virtual machine | Create a 64-bit Linux VM and attach the ISO as its optical drive. EPA then shows the VM's virtual hardware. |

EPA starts 5 seconds after this menu appears:

![EPA boot menu](docs/images/boot-menu.png)

Type `help` at the `epa#` prompt, and `exit` to power off. If a machine does not reach the prompt,
choose *EPA, showing kernel messages* to see where it stops. More in [docs/iso.md](docs/iso.md).

## Commands

| Module | Shows |
|---|---|
| `hardware cpu` | model, topology, caches, features and known vulnerabilities |
| `hardware memory` | total and used RAM, slots and installed modules |
| `hardware pci` | PCI devices: class, IDs and driver in use |
| `hardware usb` | USB devices: IDs, names, speed, interfaces and drivers |
| `hardware disk` | disks: model, serial, size, type and SMART health |
| `firmware info` | BIOS/UEFI, board, Secure Boot, TPM and ACPI tables |
| `system info` | the running EPA: version, kernel, uptime, clock, mounts |

Add `--json` to any of them for JSON output.

| Command | Does |
|---|---|
| `report json` | runs every module and saves a JSON report |
| `config show` | shows the active configuration |
| `help [command]` | lists the commands, or explains one |
| `history`, `clear`, `version` | the usual |
| `reboot`, `poweroff`, `exit` | restarts or powers off the machine |

The shell has Tab completion, line editing and history with the arrow keys. Output longer than the
screen is shown a page at a time: Space for the next page, Enter for the next line, `q` to stop.

### Example

Part of `hardware disk` in QEMU:

```
epa# hardware disk
disks
  [0]
    device             : /dev/nvme0n1
    model              : QEMU NVMe Ctrl
    serial             : DEMO0001
    firmware           : 8.2.2
    type               : SSD
    bus                : NVMe
    size bytes         : 64.0 MiB (67108864 bytes)
    logical block size : 512
    removable          : no
    read only          : no
    smart
      health                  : passed
      temperature celsius     : 50
```

In JSON, a missing value keeps its reason. Part of `hardware memory --json`:

```json
{
  "slot": "DIMM 0",
  "bank": {"available": false, "reason": "not reported by the firmware"},
  "installed": true,
  "size_bytes": 536870912
}
```

## Reports

`report json` puts the output of every module in one file and prints its SHA-256:

```
epa# report json
Collecting, this can take a moment...
Report written to /var/reports/epa-report-2027-01-01T03-33-59Z.json
SHA-256: b20536c18e8d2fd0aed0353cc1d6f0d3963ef268dde8598d0d8fa37f3a7e8649
Note: EPA is running from memory. This file is lost at power off.
```

> [!IMPORTANT]
> Reports cannot be copied off the machine yet. Until export to a USB drive exists, photograph the
> screen, or choose the serial port entry in the boot menu and capture the output of the `--json`
> commands on another computer.

Output and reports contain serial numbers. Remove them before sharing in public.

## Build from source

Needs Linux, or WSL2 on Windows, in a path **without spaces**. On Ubuntu or Debian:

```sh
sudo apt install build-essential cmake git bc rsync cpio unzip wget libncurses-dev qemu-system-x86

git clone https://github.com/excanear/epa.git
cd epa
make setup   # once: fetches Buildroot and checks the tools
make build   # kernel, root filesystem and ISO, in build/images/
make run     # boots the result in QEMU, at the epa# prompt
```

The first build compiles everything, toolchain included, and takes from half an hour to a couple of
hours. Later builds only redo what changed. [docs/build.md](docs/build.md) covers WSL2 and
troubleshooting.

### Tests

| Command | Checks |
|---|---|
| `make test-unit` | the C code, with address and undefined behavior sanitizers; needs no build |
| `make test-smoke` | every command in QEMU, and that disks are not modified |
| `make test-uefi` | UEFI with a TPM 2.0, with Secure Boot off and on |
| `make test-iso` | the ISO as CD and USB drive, on BIOS and UEFI |
| `make test` | all of the above |

The QEMU tests also need `python3`, `ovmf` and `swtpm`. CI runs the unit tests on each pull request,
and the full build with all tests on `master`.

## How it works

```
GRUB ─> Linux kernel ─> epa-init (PID 1) ─> epa# shell ─> module ─> facts ─┬─> text
                                                                           └─> JSON
```

[Buildroot](https://buildroot.org) builds the system from source at a pinned version. Each module
collects *facts* from `/proc`, `/sys` and the firmware tables, and shared code renders them as text or
JSON, so the two always agree. See [docs/architecture.md](docs/architecture.md).

```
boot/         QEMU launcher
br2-external/ Buildroot configuration, EPA package and ISO assembly
cli/          the epa# shell
core/         epa-init, facts, text and JSON output, configuration
docs/         documentation
kernel/       Linux kernel options
modules/      hardware, firmware, system and report modules
scripts/      setup, build and run
tests/        unit and boot tests
third_party/  Buildroot, as a submodule
```

The other top-level folders hold only a README: either a pointer to the code or a note on a planned
area.

## Status and roadmap

**v0.1.0** is the first release. It is tested in QEMU, **not yet on real hardware, VirtualBox or
VMware**. If you try it on one, please
[open an issue](https://github.com/excanear/epa/issues) saying how it went.

| Version | Scope |
|---|---|
| **v0.1** (released) | shell, hardware, firmware and system modules, JSON report, bootable ISO |
| **v0.5** (planned) | network, storage, filesystem and logs modules, plugins |
| **v1.0** (planned) | complete reports, stable plugin system, groundwork for ARM64 and RISC-V |

Known limits: no Secure Boot, no report export, English only. Details in
[docs/roadmap.md](docs/roadmap.md).

## Documentation

- [The bootable ISO](docs/iso.md)
- [Building and testing](docs/build.md)
- [Configuration: `/etc/epa.conf`](docs/config.md)
- [Architecture](docs/architecture.md)
- [Writing a module](docs/module-authoring.md)

## Contributing

Bug reports and pull requests are welcome. Before adding a module, read
[docs/module-authoring.md](docs/module-authoring.md), and run `make test-unit` before opening a pull
request. Modules must only read from the machine, and must report what they cannot read instead of
guessing.

## Authorized use only

Use EPA only on systems you own or are explicitly authorized to inspect. It does not bypass
encryption, authentication or other protections, by design.

## License

EPA is [MIT](LICENSE) licensed. The ISO also contains third-party software under its own licenses,
including Linux, GRUB, glibc and smartmontools; the
[release notes](https://github.com/excanear/epa/releases/tag/v0.1.0) list it and say how to get the
sources.
