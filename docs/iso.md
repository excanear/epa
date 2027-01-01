# The bootable ISO

`make build` produces `build/images/epa-x86_64.iso` and a `.sha256` next to it. CI publishes both as
the `epa-x86_64-iso` artifact of each build on `master`.

It boots on BIOS and UEFI machines, from:

- **USB drive:** write it with Rufus (choose *DD image* mode), balenaEtcher or `dd`. This **erases
  the whole drive**. Alternatively copy the file to a Ventoy drive.
- **Virtual machine or CD/DVD:** attach it as the optical drive.

Needs a 64-bit x86 machine with 512 MB of RAM.

## Good to know

- **Secure Boot must be off.** The ISO is not signed with a key that PCs trust.
- **Everything runs from memory.** No disk of the machine is mounted or written to, and the boot medium
  can be removed once `epa#` appears.
- **Reports are lost at power off.** `report json` has nowhere else to go yet; exporting to a USB drive
  is planned.
- Long output is shown one screen at a time: Space for the next page, Enter for the next line, `q` to
  stop.
- The boot menu also offers a start with kernel messages, for machines that do not get to the prompt,
  and one on the serial port.
